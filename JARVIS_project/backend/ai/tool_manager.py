"""The only actions the model can take. Add tools here, never a shell."""
from datetime import datetime
from .. import config
from . import actions, desktop

TOOLS = {
    "get_time": ("Current local date and time", lambda: datetime.now().astimezone().isoformat()),
    "get_system_status": ("Which services have settings filled in (not a live check)", config.configured),
}

# Hardware: the model can only pick one of these fixed commands.
def _rgb(r: int, g: int, b: int) -> dict:
    return {"state": "ON", "color": {"r": r, "g": g, "b": b}}

DEVICE_TOOLS = {
    f"turn_{state.lower()}_{name}": (f"Turn the bedroom {name} {state.lower()}",
                                     "set_device", {"device": name, "state": state})
    for name in ("light", "fan") for state in ("ON", "OFF")
}
DEVICE_TOOLS.update({
    f"colour_strip_{colour}": (f"Set the RGB colour strip to {colour}", "set_rgb", _rgb(*value))
    for colour, value in {"red": (255, 0, 0), "green": (0, 255, 0), "blue": (0, 0, 255),
                          "white": (255, 255, 255), "purple": (150, 0, 255), "warm": (255, 120, 25)}.items()
})
DEVICE_TOOLS["colour_strip_off"] = ("Turn the RGB colour strip off", "set_rgb", {"state": "OFF"})
DEVICE_TOOLS.update({
    f"set_brightness_{p}": (f"Set the colour strip brightness to {p} percent", "set_brightness", {"percent": p})
    for p in (25, 50, 75, 100)
})
DEVICE_TOOLS.update({
    f"theme_{t.lower()}": (f"Apply the {t.replace('_', ' ').lower()} light theme", "set_theme", {"theme": t})
    for t in ("IRON_MAN", "JARVIS_BLUE", "STARK_WHITE", "ALERT_RED", "RELAXATION", "NIGHT_MODE")
})
DEVICE_TOOLS.update({
    f"effect_{e.lower().replace(' ', '_')}": (f"Start the {e.lower()} light effect", "set_effect", {"effect": e})
    for e in ("PRIMARY", "RAINBOW", "SMOOTH FADE", "RAPID", "RANDOM", "POLICE", "JARVIS", "STROBE",
              "CYBER", "WARM", "WHITE PULSE", "PARTY")
})
LIVE_TOOLS = {"get_weather": "Current weather at home", "get_news": "Latest news headlines; read all of them out",
              "get_device_status": "Whether the bedroom light, fan and colour strip are on"}
TOOLS.update({name: (description, None) for name, description in LIVE_TOOLS.items()})
TOOLS.update({name: (description, None) for name, (description, _, _) in DEVICE_TOOLS.items()})

async def run_async(name: str, args: dict | None = None, confirm=None, said: str = "") -> str:
    if name in desktop.ACTIONS:
        return await desktop.run(name, args or {}, confirm, said)
    if name in actions.ACTIONS:
        return await actions.run(name, args or {}, confirm, said)
    from ..esp import service          # imported here to avoid an import cycle
    if name == "get_device_status":
        return str(service.state["devices"] or "unknown: the ESP32 is not connected")
    if name in ("get_weather", "get_news"):
        return str(await service.refresh(name.removeprefix("get_")) or "not available")
    if name not in DEVICE_TOOLS:
        return run(name)
    _, action, payload = DEVICE_TOOLS[name]
    return await service.device(action, payload)

def schemas() -> list[dict]:
    return [{"type": "function", "function": {"name": n, "description": d,
             "parameters": {"type": "object", "properties": {}}}} for n, (d, _) in TOOLS.items()] + [
            {"type": "function", "function": {"name": n, "description": d,
             "parameters": {"type": "object", "properties": p, "required": list(p)}}}
            for n, (d, p) in {**actions.ACTIONS, **desktop.ACTIONS}.items()]

def run(name: str) -> str:
    return str(TOOLS[name][1]()) if name in TOOLS else "Unknown tool"
