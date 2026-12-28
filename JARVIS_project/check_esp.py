"""Find where the laptop-to-ESP32 link fails. Stop the backend, then run: python check_esp.py"""
import asyncio
import os
import socket
import sys
import traceback

from backend import config  # noqa: F401  (loads .env)
from backend.esp.bridge import DIRECT, JarvisBridge


def fail(step, error, advice):
    traceback.print_exc()
    print(f"\nFAILED at step {step}: {type(error).__name__}: {error}\n{advice}")
    sys.exit(1)


async def main():
    host = (os.getenv("JARVIS_DEVICE_HOST") or "").strip().split("//")[-1].strip("/")
    port = int(os.getenv("JARVIS_DEVICE_PORT") or 81)
    secret = os.getenv("JARVIS_DEVICE_SECRET") or ""
    print(f"Python: {sys.executable}\nTarget: {host}:{port}, secret length {len(secret)}")
    if not host or len(secret) < 16:
        sys.exit("Fill JARVIS_DEVICE_HOST and JARVIS_DEVICE_SECRET (16+ characters) in .env")

    print("\n1. Plain TCP connection ...")
    try:
        with socket.create_connection((host, port), timeout=5) as s:
            print(f"   OK, laptop address is {s.getsockname()[0]}")
    except OSError as error:
        fail(1, error, "Timed out / unreachable: wrong IP or different network.\n"
             "Refused: right device, but nothing listening on this port.\n"
             "Access denied / forbidden: allow the Python shown above in your firewall or antivirus, turn off VPN.")

    print("2. WebSocket and signed hello ...")
    import websockets
    bridge = JarvisBridge(f"ws://{host}:{port}", secret, os.getenv("JARVIS_DEVICE_ID") or "jarvis_esp32_01")
    try:
        async with websockets.connect(bridge.url, compression=None, **DIRECT) as ws:
            bridge.ws = ws
            reader = asyncio.create_task(bridge._reader())
            try:
                await bridge.hello()
            finally:
                reader.cancel()
    except Exception as error:
        fail(2, error, "Signature or UNAUTHORIZED: make the secret and device id match secrets.h.")
    print("   OK\n\nThe link works. Start the backend: python -m backend.main")


asyncio.run(main())
