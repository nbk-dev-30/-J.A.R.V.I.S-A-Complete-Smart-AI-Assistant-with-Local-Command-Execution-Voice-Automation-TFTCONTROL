#!/usr/bin/env python3
"""Laptop side of the JARVIS link (protocol v1 plus state events, weather and news).

"""
import asyncio, hashlib, hmac, json, logging, os, time, unicodedata, urllib.parse, urllib.request, uuid

import websockets

log = logging.getLogger("jarvis.esp")
# websockets 15+ sends connections through the Windows/system proxy unless told not to.
# The ESP32 is on your own network, so always connect directly.
DIRECT = {"proxy": None} if int(websockets.__version__.split(".")[0]) >= 15 else {}


def _explain(error):
    """Turn a connection error into something you can act on."""
    code = getattr(error, "winerror", None) or getattr(error, "errno", None)
    text = f"{type(error).__name__}: {error}".rstrip(": ")
    if isinstance(error, PermissionError) or code in (5, 10013):
        hint = "Windows or security software blocked Python. Run python check_esp.py"
    elif isinstance(error, asyncio.TimeoutError):
        hint = "no answer. Check the IP, the Wi-Fi network and DEVICE_SECRET"
    else:
        hint = "run python check_esp.py"
    return f"{text} ({hint})"


def _ascii(text, limit):
    return unicodedata.normalize("NFKD", str(text)).encode("ascii", "ignore").decode()[:limit]


def _get_json(url, params):
    with urllib.request.urlopen(url + "?" + urllib.parse.urlencode(params), timeout=10) as r:
        return json.load(r)


def fetch_weather():
    key = os.getenv("OPENWEATHER_API_KEY")
    if not key:
        return None
    d = _get_json("https://api.openweathermap.org/data/2.5/weather",
                  {"q": os.getenv("JARVIS_CITY", "Kozhikode"), "units": "metric", "appid": key})
    return {"temperature": d["main"]["temp"], "humidity": d["main"]["humidity"],
            "condition": _ascii(d["weather"][0]["description"].upper(), 31)}


def fetch_news():
    key = os.getenv("GNEWS_API_KEY")
    if not key:
        return None
    d = _get_json("https://gnews.io/api/v4/top-headlines",
                  {"category": "technology", "lang": "en", "max": 5, "apikey": key})
    titles = [_ascii(a["title"], 44) for a in d.get("articles", [])]
    return {"headlines": titles} if titles else None


class JarvisBridge:
    def __init__(self, url, secret, device_id="jarvis_esp32_01", weather=fetch_weather, news=fetch_news,
                 on_state=lambda state: None):
        self.url, self.secret, self.device_id = url, secret.encode(), device_id
        self.weather, self.news, self.on_state = weather, news, on_state
        self.ws = None
        self._sequence = 0
        self._pending = {}
        self._tasks = set()
        self._cache = {}
        self._sent = {}

    async def push(self, name, data):
        """Send weather or news at most once every 15 minutes per connection."""
        if time.time() - self._sent.get(name, 0) < 890:
            return None
        self._sent[name] = time.time()
        status = (await self.command("set_" + name, data))["status"]
        log.info("TFT %s update: %s", name, status)
        return status

    def _sign(self, body):
        return hmac.new(self.secret, body.encode(), hashlib.sha256).hexdigest()

    async def command(self, action, payload=None, timeout=5):
        """Send one signed command and return the acknowledgement."""
        self._sequence = max(self._sequence + 1, int(time.time() * 1000))
        command_id = uuid.uuid4().hex[:12]
        body = json.dumps({"device_id": self.device_id, "command_id": command_id, "action": action,
                           "payload": payload or {}, "timestamp": int(time.time()),
                           "sequence": self._sequence}, separators=(",", ":"))
        frame = json.dumps({"v": 1, "body": body, "sig": self._sign(body)}, separators=(",", ":"))
        future = self._pending[command_id] = asyncio.get_running_loop().create_future()
        try:
            await self.ws.send(frame)
            return await asyncio.wait_for(future, timeout)
        finally:
            self._pending.pop(command_id, None)

    async def hello(self):
        ack = await self.command("hello")
        if ack["status"] == "CHALLENGE":        # ESP32 has no clock: prove we are live
            ack = await self.command("hello", {"nonce": ack["nonce"]})
        if ack["status"] != "SUCCESS":
            raise ConnectionError(f"hello failed: {ack['status']} (check the secret and device id)")

    async def _push(self, name, fetch):
        stamp, data = self._cache.get(name, (0, None))
        if time.time() - stamp > 600:
            try:
                data = await asyncio.to_thread(fetch) or data
                self._cache[name] = (time.time(), data)
            except Exception as error:          # keep the last good data
                print(f"{name} fetch failed: {type(error).__name__}")
        if data:
            await self.push(name, data)

    async def _refresh(self):
        await self._push("weather", self.weather)
        await self._push("news", self.news)

    def _spawn(self, coro):
        task = asyncio.create_task(coro)
        self._tasks.add(task)
        task.add_done_callback(self._done)

    def _done(self, task):
        self._tasks.discard(task)
        if not task.cancelled() and task.exception():
            print(f"task failed: {task.exception()!r}")

    async def _reader(self):
        async for message in self.ws:
            try:
                frame = json.loads(message)
                body = frame["body"]
                if not hmac.compare_digest(self._sign(body), frame["sig"]):
                    for future in self._pending.values():     # fail now, with the real reason
                        if not future.done():
                            future.set_exception(ConnectionError(
                                "wrong signature: JARVIS_DEVICE_SECRET differs from DEVICE_SECRET in secrets.h"))
                    continue
                data = json.loads(body)
            except (ValueError, KeyError, TypeError):
                continue
            if data.get("type") == "acknowledgement":
                future = self._pending.get(data.get("command_id"))
                if future and not future.done():
                    future.set_result(data)
            elif data.get("type") == "event":
                event = data.get("event")
                if event == "request_info":
                    self._spawn(self._refresh())
                elif event == "state":
                    self.on_state({k: v for k, v in data.items() if k not in ("type", "event", "device_id")})

    async def session(self):
        async with websockets.connect(self.url, compression=None, **DIRECT) as ws:
            self.ws = ws
            self._sent.clear()             # a restarted ESP32 needs the data straight away
            reader = asyncio.create_task(self._reader())
            try:
                await self.hello()
                log.info("ESP32 connected")
                await reader
            finally:
                reader.cancel()
                self.ws = None
                self.on_state(None)

    async def run_forever(self):
        while True:
            try:
                await self.session()
            except (OSError, asyncio.TimeoutError, websockets.WebSocketException) as error:
                log.warning("Link lost: %s. Retrying in 3 s", _explain(error))
            await asyncio.sleep(3)

