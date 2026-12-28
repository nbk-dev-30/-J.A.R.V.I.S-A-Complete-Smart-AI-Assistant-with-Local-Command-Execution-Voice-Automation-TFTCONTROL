"""Keeps the ESP32, the web panel and Nemotron in step: device state, weather and news.
The ESP32 microphone is never streamed here; talking to JARVIS happens in the web frontend."""
import asyncio
import logging
import os
import re
import xml.etree.ElementTree as ET

import httpx

from .bridge import JarvisBridge, _ascii

log = logging.getLogger("jarvis.esp")
_bridge: JarvisBridge | None = None
state: dict = {"online": False, "devices": None, "weather": None, "news": None}
_listeners: set[asyncio.Queue] = set()


def subscribe() -> asyncio.Queue:
    queue: asyncio.Queue = asyncio.Queue(maxsize=1)
    queue.put_nowait(dict(state))
    _listeners.add(queue)
    return queue


def unsubscribe(queue: asyncio.Queue) -> None:
    _listeners.discard(queue)


def _publish() -> None:
    for queue in _listeners:
        if queue.full():
            queue.get_nowait()          # only the newest snapshot matters
        queue.put_nowait(dict(state))


def _on_state(devices: dict | None) -> None:
    state["devices"], state["online"] = devices, devices is not None
    _publish()


def _get(url: str, params: dict) -> dict:
    response = httpx.get(url, params=params, timeout=10)
    response.raise_for_status()
    return response.json()


def _weather() -> dict | None:
    key, place = os.getenv("WEATHER_API_KEY"), os.getenv("WEATHER_LOCATION")
    if not (key and place):
        return None
    data = _get("https://api.openweathermap.org/data/2.5/weather", {"q": place, "units": "metric", "appid": key})
    return {"temperature": data["main"]["temp"], "humidity": data["main"]["humidity"],
            "condition": _ascii(data["weather"][0]["description"].upper(), 31)}


headlines: list[str] = []      # full titles, for speaking


def _from_api() -> list[str]:
    key = os.getenv("NEWS_API_KEY")
    if not key:
        return []
    if (os.getenv("NEWS_PROVIDER") or "gnews").lower() == "newsapi":
        data = _get("https://newsapi.org/v2/top-headlines",
                    {"category": "technology", "language": "en", "pageSize": 5, "apiKey": key})
    else:
        data = _get("https://gnews.io/api/v4/top-headlines",
                    {"category": "technology", "lang": "en", "max": 5, "apikey": key})
    return [a["title"] for a in data.get("articles", [])]


def _from_rss() -> list[str]:
    """Google News needs no key; it fills the list when the API gives too few."""
    response = httpx.get("https://news.google.com/rss", params={"hl": "en-IN", "gl": "IN", "ceid": "IN:en"},
                         timeout=10, follow_redirects=True)
    response.raise_for_status()
    return [re.sub(r" - [^-]+$", "", i.findtext("title", "")) for i in ET.fromstring(response.content).iter("item")]


def _news() -> dict | None:
    titles: list[str] = []
    for source in (_from_api, _from_rss):
        try:
            titles += [t for t in source() if t and t not in titles]
        except Exception as error:      # never log request URLs: they contain the key
            log.error("News source %s failed: %s", source.__name__, type(error).__name__)
        if len(titles) >= 5:
            break
    if not titles:
        return None
    headlines[:] = titles[:5]
    log.info("Fetched %d headlines", len(headlines))
    return {"headlines": [_ascii(t, 44) for t in headlines]}


async def refresh(name: str) -> dict | None:
    """Fetch weather or news, remember it for the web panel; keep the old value on failure."""
    try:
        data = await asyncio.to_thread(_weather if name == "weather" else _news)
    except Exception as error:          # never log request URLs: they contain the key
        log.error("%s fetch failed: %s", name, type(error).__name__)
        data = None
    if data:
        state[name] = data
        _publish()
        if _bridge and _bridge.ws:          # send it to the TFT now, and say what happened
            try:
                await _bridge.push(name, data)
            except Exception as error:
                log.error("TFT %s update failed: %s", name, type(error).__name__)
    return state[name]


async def device(action: str, payload: dict) -> str:
    """Send one approved command and report what the ESP32 actually said."""
    if not _bridge or not _bridge.ws:
        return "FAILED: the ESP32 is not connected"
    # The ESP32 would otherwise reset brightness when only a colour is sent.
    if action == "set_rgb" and payload.get("state") == "ON" and "brightness" not in payload and state["devices"]:
        payload = {**payload, "brightness": round(state["devices"]["brightness"] * 255 / 100)}
    try:
        return (await _bridge.command(action, payload))["status"]
    except Exception as error:
        return f"FAILED: no answer from the ESP32 ({type(error).__name__})"


_flickering = False


async def flicker() -> None:
    """Flash the RGB strip when JARVIS wakes, then put it back as it was."""
    global _flickering
    before = dict(state["devices"] or {})
    if _flickering or not before or not _bridge or not _bridge.ws:
        return
    _flickering = True
    cyan = {"r": 0, "g": 180, "b": 255}
    try:
        for level in (255, 15, 255, 15, 255):
            await device("set_rgb", {"state": "ON", "color": cyan, "brightness": level})
            await asyncio.sleep(0.12)
    finally:
        level = round(before.get("brightness", 70) * 255 / 100)
        if before.get("effect"):
            await device("set_brightness", {"brightness": level})
            await device("set_effect", {"effect": before["effect"]})
        elif before.get("rgb_on"):
            colour = {k: before.get(k, 0) for k in "rgb"}
            await device("set_rgb", {"state": "ON", "color": colour, "brightness": level})
        else:
            await device("set_rgb", {"state": "OFF"})
        _flickering = False


async def _periodic() -> None:
    while True:                         # the web panel gets data even with the ESP32 off
        await refresh("weather")
        await refresh("news")
        await asyncio.sleep(900)


async def _run() -> None:
    global _bridge
    jobs = [_periodic()]
    host, secret = os.getenv("JARVIS_DEVICE_HOST"), os.getenv("JARVIS_DEVICE_SECRET")
    if host:                              # accept "ws://1.2.3.4/" or stray spaces
        host = host.strip().split("//")[-1].strip("/")
    if host and secret:
        url = f"ws://{host}:{os.getenv('JARVIS_DEVICE_PORT') or 81}"
        _bridge = JarvisBridge(url, secret, os.getenv("JARVIS_DEVICE_ID") or "jarvis_esp32_01",
                               weather=lambda: state["weather"] or _weather(),
                               news=lambda: state["news"] or _news(), on_state=_on_state)
        log.info("ESP32 link: connecting to %s", url)
        jobs.append(_bridge.run_forever())
    else:
        log.info("ESP32 link off: set JARVIS_DEVICE_HOST and JARVIS_DEVICE_SECRET in .env")
    await asyncio.gather(*jobs)


def start() -> asyncio.Task:
    return asyncio.create_task(_run())
