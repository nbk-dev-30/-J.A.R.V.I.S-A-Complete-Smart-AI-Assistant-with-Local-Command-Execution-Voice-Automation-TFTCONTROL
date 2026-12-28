"""HTTP and WebSocket server. Serves the dashboard on the same origin."""
import asyncio
import contextlib
import json
import logging
import time
import httpx
from fastapi import FastAPI, Request, Response, WebSocket, WebSocketDisconnect
from fastapi.responses import JSONResponse
from fastapi.responses import StreamingResponse
from starlette.background import BackgroundTask
from .voice import speech
from fastapi.staticfiles import StaticFiles
from starlette.middleware.trustedhost import TrustedHostMiddleware
from . import config, media
from .ai import personality, tool_manager
from .ai.conversation import Conversation
from .esp import service as esp

log = logging.getLogger("jarvis")
STARTED = time.monotonic()
ALLOWED_ORIGINS = {f"http://{h}:{config.PORT}" for h in ("127.0.0.1", "localhost")}

@contextlib.asynccontextmanager
async def lifespan(_app: FastAPI):
    link = esp.start()          # ESP32 sync runs alongside the dashboard
    warm = asyncio.create_task(speech.warm_up())
    yield
    warm.cancel()
    link.cancel()

app = FastAPI(title="JARVIS V2", docs_url=None, redoc_url=None, lifespan=lifespan)
# Blocks DNS-rebinding requests from other websites.
app.add_middleware(TrustedHostMiddleware, allowed_hosts=["127.0.0.1", "localhost"])

@app.middleware("http")
async def always_fresh(request: Request, call_next):
    """Stop the browser from running an old copy of the dashboard after an update."""
    response = await call_next(request)
    response.headers["Cache-Control"] = "no-cache"
    return response

def status() -> dict:
    return {"type": "status", "state": "STANDBY",
            "uptime": int(time.monotonic() - STARTED),
            "configured": config.configured()}

async def answer(chat: Conversation, text: str, send, waiting: dict) -> None:
    async def confirm(question: str) -> bool:
        key = str(time.monotonic_ns())
        future = waiting[key] = asyncio.get_running_loop().create_future()
        try:
            await send({"type": "confirm", "id": key, "text": question})
            return await asyncio.wait_for(future, 45)
        except asyncio.TimeoutError:
            await send({"type": "confirm_end"})
            return False
        finally:
            waiting.pop(key, None)

    try:
        await chat.reply(text, send, confirm=confirm)
        await send({"type": "done"})
    except httpx.HTTPStatusError as error:
        log.error("AI request failed: HTTP %s", error.response.status_code)
        await send({"type": "error", "text": f"The AI service returned HTTP {error.response.status_code}."})
    except Exception as error:  # keep the dashboard alive; no message contents in logs
        log.error("AI request failed: %s", type(error).__name__)
        await send({"type": "error", "text": "The AI request failed. Check your .env settings and connection."})

def profiles() -> dict:
    data = personality.load()
    return {"type": "personalities", "active": data["active"], "all": data["all"]}

async def voice_call(request: Request, run) -> Response:
    if request.headers.get("origin") not in ALLOWED_ORIGINS:
        return JSONResponse({"error": "Forbidden"}, 403)
    body = bytearray()
    async for chunk in request.stream():
        body += chunk
        if len(body) > 5_000_000:
            return JSONResponse({"error": "Request too large"}, 413)
    try:
        return await run(bytes(body))
    except httpx.HTTPStatusError as error:
        log.error("Voice service returned HTTP %s", error.response.status_code)
        return JSONResponse({"error": f"Service returned HTTP {error.response.status_code}"}, 502)
    except Exception as error:
        log.error("Voice request failed: %s", type(error).__name__)
        return JSONResponse({"error": "Voice request failed"}, 502)

@app.post("/stt")
async def stt(request: Request) -> Response:
    async def run(body):
        return JSONResponse({"text": await speech.transcribe(body)})
    return await voice_call(request, run)

@app.post("/tts")
async def tts(request: Request) -> Response:
    async def run(body):
        text = str(json.loads(body)["text"])[:1000]
        audio = await speech.synthesize(text)
        return StreamingResponse(audio.aiter_bytes(), media_type="audio/mpeg", background=BackgroundTask(audio.aclose))
    return await voice_call(request, run)

_flashes: set = set()

@app.websocket("/wake")
async def wake(socket: WebSocket) -> None:
    if socket.headers.get("origin") not in ALLOWED_ORIGINS:
        await socket.close(code=1008)
        return
    await socket.accept()
    try:
        from .voice.wake_word import WakeDetector
        detector = await asyncio.to_thread(WakeDetector)
        while True:
            if await asyncio.to_thread(detector.heard, await socket.receive_bytes()):
                await socket.send_text("wake")
                flash = asyncio.create_task(esp.flicker())
                _flashes.add(flash)
                flash.add_done_callback(_flashes.discard)
    except WebSocketDisconnect:
        pass
    except Exception as error:
        log.error("Wake word failed: %s: %s", type(error).__name__, error)
        await socket.close(code=1011)

@app.websocket("/ws")
async def ws(socket: WebSocket) -> None:
    if socket.headers.get("origin") not in ALLOWED_ORIGINS:
        log.warning("Rejected WebSocket from a foreign origin")
        await socket.close(code=1008)
        return
    await socket.accept()
    chat, task = Conversation(), None
    waiting: dict[str, asyncio.Future] = {}
    watcher = asyncio.create_task(media.watch(socket.send_json))
    try:
        while True:
            message = await socket.receive_text()
            if message == "ping":
                await socket.send_json(status())
                continue
            try:
                data = json.loads(message)
                kind = data["type"]
                if kind == "chat":
                    if not task or task.done():
                        task = asyncio.create_task(answer(chat, str(data["text"])[:4000], socket.send_json, waiting))
                elif kind == "permission":
                    future = waiting.get(str(data["id"]))
                    if future and not future.done():
                        future.set_result(data["ok"] is True)
                elif kind == "stop" and task:
                    task.cancel()
                elif kind in ("personalities", "select", "save"):
                    if kind != "personalities":
                        personality.save(str(data["name"]), data["profile"] if kind == "save" else None)
                    await socket.send_json(profiles())
            except (ValueError, KeyError, TypeError, AttributeError, OSError) as error:
                await socket.send_json({"type": "notice", "text": f"Request rejected: {error}"})
    except WebSocketDisconnect:
        log.info("Dashboard disconnected")
    finally:
        watcher.cancel()
        if task:
            task.cancel()

@app.websocket("/devices")
async def devices(socket: WebSocket) -> None:
    """Live device state, weather and news out; approved device commands in."""
    if socket.headers.get("origin") not in ALLOWED_ORIGINS:
        await socket.close(code=1008)
        return
    await socket.accept()
    queue = esp.subscribe()
    lock = asyncio.Lock()

    async def send(message: dict) -> None:
        async with lock:
            await socket.send_json(message)

    async def push() -> None:
        while True:
            await send(await queue.get())

    sender = asyncio.create_task(push())
    try:
        while True:
            try:
                name = json.loads(await socket.receive_text())["tool"]
            except (ValueError, KeyError, TypeError):
                continue
            if name in tool_manager.DEVICE_TOOLS:
                await send({"tool": name, "result": await tool_manager.run_async(name)})
    except WebSocketDisconnect:
        pass
    finally:
        sender.cancel()
        esp.unsubscribe(queue)

app.mount("/", StaticFiles(directory=config.ROOT / "frontend" / "src", html=True))
