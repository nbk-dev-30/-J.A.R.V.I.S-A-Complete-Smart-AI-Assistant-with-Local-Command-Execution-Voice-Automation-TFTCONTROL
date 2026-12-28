"""Tell the dashboard when anything on this laptop starts or stops playing (Windows)."""
import asyncio
import logging

log = logging.getLogger("jarvis.media")


async def watch(send) -> None:
    try:
        from winrt.windows.media.control import GlobalSystemMediaTransportControlsSessionManager as Manager
        import winrt.windows.foundation.collections  # noqa: F401  (needed to list sessions)
        manager = await Manager.request_async()
        last, quiet = False, 0        # say nothing until something plays
        while True:
            playing = any(int(s.get_playback_info().playback_status) == 4 for s in manager.get_sessions())
            quiet = 0 if playing else quiet + 1
            now = playing or (bool(last) and quiet < 3)     # ignore short gaps between tracks
            if now != last:
                await send({"type": "media", "playing": now})
                log.info("Media %s", "playing" if now else "stopped")
                last = now
            await asyncio.sleep(1)
    except asyncio.CancelledError:
        raise
    except Exception as error:
        log.warning("Playback detection is off: %s: %s", type(error).__name__, error)
        await send({"type": "notice", "text": f"Playback detection is off: {type(error).__name__}: {error}"})
