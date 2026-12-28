"""Create .env, or add missing settings to it. Values you already have are never changed."""
from pathlib import Path

root = Path(__file__).resolve().parent
env, example = root / ".env", root / ".env.example"


def pairs(text):
    return {k.strip(): v.strip() for k, v in (line.split("=", 1) for line in text.splitlines()
                                              if "=" in line and not line.lstrip().startswith("#"))}


template = example.read_text(encoding="utf-8")
if not env.exists():
    env.write_text(template, encoding="utf-8")
    print("Created .env")
else:
    text = env.read_text(encoding="utf-8-sig")
    have = pairs(text)
    add = [f"{k}={v}" for k, v in pairs(template).items() if not have.get(k) and v]
    add += [f"{k}=" for k, v in pairs(template).items() if k not in have and not v]
    if add:
        # python-dotenv uses the last line for a name, so appending fills empty values safely.
        env.write_text(text.rstrip("\n") + "\n\n# added by setup_env.py\n" + "\n".join(add) + "\n", encoding="utf-8")
    print(f"Added {len(add)} setting(s) to .env")

values = pairs(env.read_text(encoding="utf-8-sig"))
empty = [k for k in pairs(template) if not values.get(k)]
print("Still empty, fill these in .env:" if empty else "All settings are filled in.", ", ".join(empty))
