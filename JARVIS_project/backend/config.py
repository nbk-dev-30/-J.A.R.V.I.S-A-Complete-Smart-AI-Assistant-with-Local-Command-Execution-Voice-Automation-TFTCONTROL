"""Settings from .env. Secret values never leave this process."""
import os
from pathlib import Path
from dotenv import load_dotenv

ROOT = Path(__file__).resolve().parent.parent
load_dotenv(ROOT / ".env")

for _k, _v in (("NVIDIA_API_BASE_URL", "https://integrate.api.nvidia.com/v1"),
               ("NVIDIA_MODEL", "nvidia/nemotron-3-nano-omni-30b-a3b-reasoning"),
               ("GROK_API_BASE_URL", "https://api.x.ai/v1")):
    os.environ[_k] = os.getenv(_k) or _v

# Accept a Groq key saved under the earlier GROK name.
os.environ["GROQ_API_KEY"] = os.getenv("GROQ_API_KEY") or os.getenv("GROK_API_KEY") or ""

HOST = os.getenv("JARVIS_HOST") or "127.0.0.1"
PORT = int(os.getenv("JARVIS_PORT") or 8000)

REQUIRED = {
    "AI": ("NVIDIA_API_KEY", "NVIDIA_API_BASE_URL", "NVIDIA_MODEL"),
    "Speech to text": ("GROQ_API_KEY",),
    "News": ("NEWS_API_KEY",),
    "Weather": ("WEATHER_API_KEY", "WEATHER_LOCATION"),
    "ESP32": ("JARVIS_DEVICE_ID", "JARVIS_DEVICE_SECRET", "JARVIS_DEVICE_HOST", "JARVIS_DEVICE_PORT"),
}

def configured() -> dict[str, bool]:
    """Report only whether each group is filled in, never the values."""
    state = {name: all(os.getenv(k) for k in keys) for name, keys in REQUIRED.items()}
    voice = ROOT / "models" / "kokoro"
    state["Voice"] = all((voice / f).exists() for f in ("kokoro-v1.0.onnx", "voices-v1.0.bin"))
    return state
