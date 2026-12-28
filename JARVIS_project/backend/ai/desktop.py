"""Folders, files and browser control. No deleting, running or installing."""
import asyncio
import json
import os
import re
import time
from pathlib import Path
from urllib.parse import quote_plus

from ..config import ROOT
from . import browser, focus, screen, web

ALIASES = ROOT / "config" / "directories.json"
TEXT = {".txt", ".md", ".csv", ".json"}
SAFE = TEXT | {".pdf", ".docx", ".xlsx", ".pptx", ".png", ".jpg", ".jpeg", ".mp3", ".mp4"}
SKIP = {"node_modules", "__pycache__", "venv", "AppData", "browser_profile"}


def aliases() -> dict:
    if not ALIASES.exists():                    # written once; edit it to add your folders
        home = Path.home()
        ALIASES.parent.mkdir(exist_ok=True)
        ALIASES.write_text(json.dumps({
            "downloads": str(home / "Downloads"), "documents": str(home / "Documents"),
            "desktop": str(home / "Desktop"), "jarvis project": str(ROOT), "d drive": "D:\\"}, indent=2))
    return json.loads(ALIASES.read_text())


def resolve(text: str) -> Path | None:
    """'d drive/codespace/nemetron', an alias or a full path, only if it really exists."""
    text = str(text).strip().strip('"')
    if Path(text).is_absolute():
        return Path(text) if Path(text).exists() else None
    parts = [p.strip() for p in re.split(r"[\\/>,]+", text) if p.strip()]
    if not parts:
        return None
    known = aliases()
    first = parts[0].lower().removeprefix("my ").removesuffix(" folder").removesuffix(" directory")
    here = Path(known[first]) if first in known else Path.home() / parts[0]
    for part in parts[1:]:
        try:
            here = next((c for c in here.iterdir() if c.name.lower() == part.lower()), here / part)
        except OSError:
            return None
    return here if here.exists() else None


def find(name: str) -> str:
    hits, stop = [], time.monotonic() + 8
    for root in aliases().values():
        for folder, dirs, files in os.walk(root):
            dirs[:] = [d for d in dirs if d not in SKIP and not d.startswith(".")]
            hits += [os.path.join(folder, n) for n in dirs + files if name.lower() in n.lower()]
            if len(hits) >= 15 or time.monotonic() > stop:
                return "\n".join(dict.fromkeys(hits[:15])) or "nothing found in the time limit"
    return "\n".join(dict.fromkeys(hits)) or "nothing found"


def _p(*names):
    return {n: {"type": "string"} for n in names}


ACTIONS = {
    "play_youtube": ("Play a YouTube video in the user's browser. query: what to play, or empty for another one", _p("query")),
    "research": ("Research a topic in JARVIS's own browser and get the results to summarise", _p("query")),
    "screen_action": ("Act on whatever is visible on the user's screen, including their own browser. action: "
                      "pointer (what the mouse points at), click, type, scroll_down, scroll_up, back. "
                      "target: what to act on, or 'this' for the mouse position. text: what to type",
                      _p("action", "target", "text")),
    "open_folder": ("Open a folder in Explorer. path is an alias or e.g. 'd drive/CodeSpace/NEMETRON'", _p("path")),
    "list_folder": ("List the contents of a folder", _p("path")),
    "find_files": ("Search the saved folders for files or folders by part of the name", _p("name")),
    "open_file": ("Open a document, picture or media file with its default app", _p("path")),
    "create_file": ("Create a NEW text or markdown file. path is folder/filename", _p("path", "content")),
    "browser": ("Control JARVIS's own browser only. action: show, type (target is field=value), read, click, back, forward, scroll_down, scroll_up, "
                "play (a YouTube video; target is its name), pause, resume, tabs, switch_tab, close_tab. target: name, else empty",
                _p("action", "target")),
}


async def run(name: str, args: dict, confirm, said: str = "") -> str:
    async def allowed(question):
        return bool(confirm and await confirm(question))

    try:
        if name == "play_youtube":
            return await web.play(str(args.get("query", "")))
        if name == "screen_action":
            return await screen.run(args.get("action", ""), args.get("target", ""), args.get("text", ""), confirm, said)
        if name == "research":
            query = str(args["query"])
            if not re.search(r"research|look up|find out", said, re.I) and not await allowed(f"May I research '{query}'?"):
                return "DENIED by the user"
            await browser.goto("https://duckduckgo.com/?q=" + quote_plus(query), show=False)
            await asyncio.sleep(2)
            return await browser.act("read", "")
        if name == "browser":
            action, target = args.get("action", ""), args.get("target", "")
            if action == "show":
                await browser.raise_tab(await browser.page())
                return "SUCCESS"
            if action == "type" and (not re.search(r"\b(type|write|enter|search)\b", said, re.I)):
                if not await allowed(f"May I type {target}?"):
                    return "DENIED by the user"
            asked = re.search(r"\b(click|press)\b", said, re.I) and not re.search(
                screen.RISKY.pattern, target, re.I)
            if action == "close_tab" and not re.search(r"\bclose\b", said, re.I) or action == "click" and not asked:
                what = f"click '{target}'" if action == "click" else "close this tab"
                if not await allowed(f"May I {what}?"):
                    return "DENIED by the user"
            return await browser.act(action, target)
        if name == "find_files":
            return await asyncio.to_thread(find, args["name"])
        if name == "create_file":
            wanted = Path(args["path"])
            folder = resolve(str(wanted.parent))
            if not folder or wanted.suffix.lower() not in TEXT or (folder / wanted.name).exists():
                return "FAILED: needs an existing folder and a new .txt, .md, .csv or .json name"
            target, content = folder / wanted.name, args.get("content", "")
            if not await allowed(f"May I create {target} ({len(content)} characters)? It starts: {content[:200]}"):
                return "DENIED by the user"
            with open(target, "x", encoding="utf-8") as out:
                out.write(content)
            return f"SUCCESS: created {target}"
        path = resolve(args.get("path", ""))
        if not path:
            return "FAILED: that path does not exist; try find_files"
        if name == "list_folder":
            return "\n".join(c.name + ("/" if c.is_dir() else "") for c in sorted(path.iterdir())[:60]) or "empty"
        if name == "open_folder" and not path.is_dir() or name == "open_file" and path.suffix.lower() not in SAFE:
            return "FAILED: not a folder, or a file type I will not open (programs and scripts are blocked)"
        direct = re.search(r"\b(open|navigate|go to|show)\b", said, re.I)
        if not direct and not await allowed(f"May I open {path}?"):
            return "DENIED by the user"
        before = focus.windows()
        os.startfile(path)          # Windows: Explorer or the default app
        await focus.front(path.name, before)
        return f"SUCCESS: opened {path}"
    except Exception as error:
        return f"FAILED: {type(error).__name__}: {error}"[:300]
