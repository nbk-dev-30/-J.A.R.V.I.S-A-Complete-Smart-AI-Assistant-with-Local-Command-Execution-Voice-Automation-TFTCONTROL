"""Search inside a named site, and play the most viewed YouTube match, in your own browser."""
import asyncio
import html
import json
import re
import webbrowser
from urllib.parse import quote, quote_plus

import httpx

from ..config import ROOT
from . import focus

SEARCH = {
    "youtube music": "https://music.youtube.com/search?q=", "youtube": "https://www.youtube.com/results?search_query=",
    "spotify": "https://open.spotify.com/search/", "google": "https://www.google.com/search?q=",
    "amazon": "https://www.amazon.in/s?k=", "flipkart": "https://www.flipkart.com/search?q=",
    "github": "https://github.com/search?q=", "wikipedia": "https://en.wikipedia.org/w/index.php?search=",
}


def current_site() -> str:
    """The known site in your front-most browser window, else Google."""
    for title in focus.windows().values():
        low = title.lower()
        if "brave" in low and "jarvis" not in low.replace(".", ""):
            return next((s for s in SEARCH if s in low), "google")
    return "google"


async def _open(url: str, title: str) -> None:
    before = focus.windows()
    await asyncio.to_thread(webbrowser.open_new_tab, url)
    focus.last = "mine"
    await focus.front(title, before)


async def search(query: str, site: str | None = None) -> str:
    site = site or current_site()
    encode = quote if site == "spotify" else quote_plus
    await _open(SEARCH[site] + encode(query), site)
    return f"Searching {site} for {query}, sir."


last_query = ""
played: set[str] = set()       # so "play another" never repeats one
DASHBOARD = "http://127.0.0.1:8000"


async def dashboard() -> str:
    """Switch to the JARVIS tab if it is open, otherwise open it."""
    title = re.search(r"<title>(.*?)</title>", (ROOT / "frontend/src/index.html").read_text(encoding="utf-8"))[1]
    title = html.unescape(title)
    windows = [h for h, t in focus.windows().items() if "brave" in t.lower()]
    for handle in windows:
        focus._raise(handle)
        for _ in range(15):                       # walk through this window's tabs
            await asyncio.sleep(0.25)
            if focus.windows().get(handle, "").startswith(title):
                focus.last = "mine"
                return "Back on the dashboard, sir."
            import pyautogui
            pyautogui.hotkey("ctrl", "tab")
    await _open(DASHBOARD, title)
    return "Opening the dashboard, sir."


def most_viewed(page: str, first: int = 8, skip=()) -> str | None:
    """Video id with the most views among the first (most relevant) results."""
    found = re.search(r"ytInitialData\s*=\s*", page)
    if not found:
        return None
    data = json.JSONDecoder().raw_decode(page, found.end())[0]
    videos = []

    def walk(node):
        if isinstance(node, dict):
            video = node.get("videoRenderer")
            if video and video.get("videoId"):
                digits = re.sub(r"\D", "", video.get("viewCountText", {}).get("simpleText", ""))
                videos.append((int(digits or 0), video["videoId"]))
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)

    walk(data)
    videos = [v for v in videos if v[1] not in skip]
    return max(videos[:first], key=lambda v: v[0])[1] if videos else None


async def play(query: str) -> str:
    """`query` empty means: another one like the last."""
    global last_query
    query = last_query = query or last_query or "popular videos"
    video = None
    try:
        async with httpx.AsyncClient(timeout=8, follow_redirects=True) as client:
            response = await client.get("https://www.youtube.com/results",
                                        params={"search_query": query, "hl": "en", "gl": "IN"},
                                        headers={"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64)",
                                                 "Accept-Language": "en"})
        video = most_viewed(response.text, skip=played)
    except Exception:
        pass
    if not video:
        await search(query, "youtube")
        return "I could not pick a video, so here are the results, sir."
    played.add(video)
    await _open(f"https://www.youtube.com/watch?v={video}", "youtube")
    return "Playing it now, sir."
