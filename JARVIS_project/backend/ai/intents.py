"""Plain commands run directly, without waiting for the AI to pick a tool."""
import asyncio
import re
from urllib.parse import quote

from . import actions, browser, desktop, focus, screen, tool_manager, web

SITES = {"youtube": "youtube.com", "google": "google.com", "gmail": "mail.google.com", "github": "github.com",
         "whatsapp": "web.whatsapp.com", "instagram": "instagram.com", "linkedin": "linkedin.com",
         "spotify": "open.spotify.com",
         "youtube music": "music.youtube.com", "google maps": "maps.google.com", "google drive": "drive.google.com", "chatgpt": "chatgpt.com", "wikipedia": "wikipedia.org"}
THEMES = ["IRON_MAN", "JARVIS_BLUE", "STARK_WHITE", "ALERT_RED", "RELAXATION", "NIGHT_MODE"]
_theme = -1


def _clean(text: str) -> str:
    text = text.lower().replace(" dot ", ".").replace("you tube", "youtube")
    text = re.sub(r"[,!?]|\.(?=\s|$)", "", text)
    text = re.sub(r"\b(hey |ok |okay )?jarvis\b|\bplease\b|\b(can|could|will|would) you\b", "", text)
    return " ".join(text.split())


async def _device(tool: str, label: str) -> str:
    result = await tool_manager.run_async(tool)
    return f"{label}, sir." if result == "SUCCESS" else f"I could not do that, sir. {result}."


async def handle(text: str, confirm=None) -> str | None:
    """Return the reply if this was a direct command, otherwise None."""
    global _theme
    said = _clean(text)
    if re.search(r"\b(don't|do not|never)\b", said):
        return None

    if re.fullmatch(r"(show|open)( me)? your browser", said):
        await browser.raise_tab(await browser.page())
        focus.last = "jarvis"
        return "Here is my browser, sir."
    # "Play this" means the thing under your mouse, not a search for those words.
    if re.match(r"(play|start)\b", said) and (re.search(r"\b(pointing|pointer|cursor|mouse)\b", said) or re.fullmatch(
            r"(play|start) (this|that|it|the|)\s*(video|song|music|one|)", said) and said not in ("play", "start")):
        result = await screen.run("click", "this", "", None, "click")
        return "Playing it now, sir." if result.startswith("SUCCESS") else result

    if re.search(r"\bpointing (at|to)\b", said):
        return await screen.run("pointer", "", "", None, said)
    if re.match(r"(click|press|select)\b", said) and re.search(r"\b(pointer|cursor|mouse|this|that|here|pointing)\b", said):
        result = await screen.run("click", "this", "", None, "click")
        return "Clicked, sir." if result.startswith("SUCCESS") else result

    if re.fullmatch(r"(?:take (?:me |it )?(?:back )?(?:to )?|(?:go |come |get )?(?:back|return) to |open |show (?:me )?|switch to )"
                    r"(?:the |my |your )?(?:jarvis )?(?:dashboard|interface|home ?page)", said):
        return await web.dashboard()

    another = re.fullmatch(r"(?:i want (?:you )?to )?(?:play|put on|show me) (?:another|a different|the next|next|one more|some other)"
                           r"(?: one)?(?: (?:video|song))?(?: (?:of|about|by|from) (.+))?", said)
    if another or said in ("next video", "another one", "another video"):
        return await web.play((another and another[1]) or "")

    sites = "|".join(web.SEARCH)        # "youtube music" is listed before "youtube"
    first = re.fullmatch(rf"search (?:on |in )?({sites}) (?:for )?(.+)", said)
    later = re.fullmatch(rf"(?:search|look up)(?: for)? (.+?)(?: (?:on|in) ({sites}))?", said)
    if first:
        return await web.search(first[2], first[1])
    if later and not re.search(r"\b(my|folder|file|files)\b", later[1]):
        return await web.search(later[1], later[2])

    if re.fullmatch(r"(click|press|select)( on)? (the )?video", said):     # no number: the one you point at
        result = await screen.run("click", "this", "", None, "click")
        return "Clicked, sir." if result.startswith("SUCCESS") else result

    platform = re.fullmatch(r"play (.+?) on (spotify|youtube music)", said)
    if platform:
        base = "https://open.spotify.com/search/" if platform[2] == "spotify" else "https://music.youtube.com/search?q="
        await actions.run("open_website", {"url": base + quote(platform[1])}, None, "open")
        await asyncio.sleep(3)                  # let the results load
        result = await screen.run("click", "the play button of the top result", "", confirm, "click")
        return "Playing it now, sir." if result.startswith("SUCCESS") else result

    moves = {"scroll down": "scroll_down", "scroll up": "scroll_up", "go back": "back"}
    if said in moves:
        if focus.last == "jarvis":
            result = await desktop.run("browser", {"action": moves[said]}, None, said)
        else:
            result = await screen.run(moves[said], "", "", None, said)
        return "Done, sir." if result == "SUCCESS" else result

    if said in ("pause", "resume", "pause the video", "resume the video"):
        result = await desktop.run("browser", {"action": said.split()[0]}, None, said)
        return "Done, sir." if result == "SUCCESS" else result

    closing = re.fullmatch(r"close (?:the |this |that |my |your )?(?:(current|.+?) )??(?:tab|page|window)"
                           r"|close (youtube|google|gmail|github)", said)
    if closing:
        name = closing[1] or closing[2] or ""
        name = "" if name in ("current", "browser") else name
        if "your" in said.split():
            result = await browser.close(name)
        else:
            titles = [await t.title() for t in browser._context.pages] if browser._context else []
            result = await screen.close_tab(name, titles)
            if result != "SUCCESS" and titles:
                result = await browser.close(name)
        return "Tab closed, sir." if result == "SUCCESS" else f"I could not close it, sir. {result.removeprefix('FAILED: ')}."

    video = re.fullmatch(r"(?:play|click(?: on)?) (?:the )?(first|second|third)? ?(?:youtube )?video", said)
    song = re.fullmatch(r"play (.+?)(?: on youtube)?", said)
    if video or song:
        try:
            mine = not (browser._context and any("youtube" in t.url for t in browser._context.pages))
            if video and mine and focus.last == "mine":       # YouTube is in your browser
                result = await screen.run("click", f"the {video[1] or 'first'} video thumbnail", "", confirm, "click")
                return "Playing it now, sir." if result.startswith("SUCCESS") else result
            if video:
                await browser.play("", ["first", "second", "third"].index(video[1] or "first") + 1)
            else:
                return await web.play(re.sub(r"^(?:me )?(?:a |an |some )?(?:video of )?", "", song[1]))
            return "Playing it now, sir."
        except Exception as error:
            return f"I could not play that, sir. {type(error).__name__}."

    named = re.fullmatch(r"(?:click|press|select)(?: on)? (?:the )?(.+)", said)
    if named and not re.fullmatch(r"(first|second|third)? ?(youtube )?video", named[1]):
        if focus.last == "jarvis":
            result = await desktop.run("browser", {"action": "click", "target": named[1]}, confirm, said)
        else:
            result = await screen.run("click", named[1], "", confirm, said)
        return "Clicked, sir." if result.startswith("SUCCESS") else result

    folder = re.fullmatch(r"open (?:the |my )?(.+?)(?: folder| directory)?", said)
    if folder and folder[1] in desktop.aliases():
        result = await desktop.run("open_folder", {"path": folder[1]}, None, said)
        return f"Opening {folder[1]}, sir." if result.startswith("SUCCESS") else result

    names = "|".join(sorted(SITES, key=len, reverse=True))     # some names have spaces
    opening = re.fullmatch(rf"(?:open|go to|visit|launch) (?:the )?({names}|[\w.\-/:]+?)(?: website| site)?", said)
    if opening:
        target = SITES.get(opening[1], opening[1])
        if "." in target:
            result = await actions.run("open_website", {"url": target}, None, said)
            return f"Opening {opening[1]}, sir." if result == "SUCCESS" else result

    if "screen" in said and re.search(r"\b(what|what's|read|see|look|describe|check|explain|summari[sz]e)\b", said):
        return await actions.run("read_screen", {"question": text}, None, said)

    if re.search(r"\b(news|headlines|bulletin)\b", said) and not re.search(r"\b(about|on|search|open|off)\b", said):
        from ..esp import service
        await service.refresh("news")
        if not service.headlines:
            return "I could not fetch the news, sir."
        return "Here are the headlines. " + " ".join(f"{t.rstrip('.')}." for t in service.headlines)

    powers = re.findall(r"\b(light|fan)s?\b", said)
    switch = re.search(r"\b(on|off)\b", said)
    command = re.search(r"\b(turn|switch|put)\b", said) or re.fullmatch(r"(the )?(bedroom )?(lights?|fan) (on|off)", said)
    if powers and switch and command and "theme" not in said:
        replies = [await _device(f"turn_{switch[1]}_{d}", f"The {d} is {switch[1]}") for d in dict.fromkeys(powers)]
        return " ".join(replies)

    if "theme" in said and re.search(r"\b(change|switch|set|apply|next|use|activate)\b", said):
        named = [i for i, t in enumerate(THEMES) if t.replace("_", " ").lower() in said]
        _theme = named[0] if named else (_theme + 1) % len(THEMES)
        name = THEMES[_theme]
        return await _device(f"theme_{name.lower()}", f"{name.replace('_', ' ').title()} theme applied")
    return None
