"""Bring a newly opened window to the front (Windows only; does nothing elsewhere)."""
import asyncio
import os

last = "mine"     # which browser was used last: "mine" or "jarvis"


def windows() -> dict:
    if os.name != "nt":
        return {}
    import ctypes
    from ctypes import wintypes
    user, found = ctypes.windll.user32, {}

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(handle, _):
        title = ctypes.create_unicode_buffer(300)
        user.GetWindowTextW(handle, title, 300)
        if title.value and user.IsWindowVisible(handle):
            found[handle] = title.value
        return True

    user.EnumWindows(each, 0)
    return found


def _raise(handle) -> None:
    import ctypes
    user = ctypes.windll.user32
    if user.IsIconic(handle):
        user.ShowWindow(handle, 9)              # restore if minimised
    user.keybd_event(0x12, 0, 0, 0)             # tapping Alt lets a background app take focus
    user.SetForegroundWindow(handle)
    user.keybd_event(0x12, 0, 2, 0)


async def front(name: str, before: dict) -> None:
    """Raise the window whose title contains `name`, else one that has just appeared."""
    if os.name != "nt":
        return
    for attempt in range(20):                   # up to 4 seconds for it to appear
        await asyncio.sleep(0.2)
        now = windows()
        hit = [h for h, t in now.items() if name and name.lower() in t.lower()]
        if not hit and attempt > 8:
            hit = [h for h in now if h not in before]
        if hit:
            return _raise(hit[0])
