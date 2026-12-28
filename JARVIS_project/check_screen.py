"""Test screen reading on its own: python check_screen.py"""
import asyncio
import base64
import time

from backend import config  # noqa: F401  (loads .env)
from backend.ai import actions


async def main():
    try:
        picture = actions._screenshot(limit=3_500_000)
    except Exception as error:
        raise SystemExit(f"CAPTURE FAILED: {type(error).__name__}: {error}")
    with open("screen_test.jpg", "wb") as out:
        out.write(base64.b64decode(picture.split(",", 1)[1]))
    print("Capture OK. Open screen_test.jpg to see what JARVIS sees.")
    for provider in actions.providers():
        started = time.monotonic()
        try:
            small = actions._screenshot(limit=provider[4])
            answer = await actions.ask(provider, "Name the main window and two things written in it.", small)
            print(f"\n{provider[0]} OK in {time.monotonic() - started:.1f} s ({provider[3]})\n{answer}")
        except Exception as error:
            print(f"\n{provider[0]} FAILED in {time.monotonic() - started:.1f} s ({provider[3]}): "
                  f"{type(error).__name__}: {error}")


asyncio.run(main())
