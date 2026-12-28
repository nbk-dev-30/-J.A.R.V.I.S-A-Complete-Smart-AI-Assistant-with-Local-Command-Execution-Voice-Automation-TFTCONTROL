"""Groq speech-to-text and local Kokoro (ONNX) text-to-speech."""
import asyncio
import io
import logging
import os
import threading
import time
from pathlib import Path

import httpx
import numpy as np
import soundfile

_client = httpx.AsyncClient(timeout=30)

_local = None

def _transcribe_here(audio: bytes) -> str:
    """faster-whisper on this laptop: slower than Groq, but with no daily limit."""
    global _local
    from faster_whisper import WhisperModel
    _local = _local or WhisperModel(os.getenv("LOCAL_STT_MODEL") or "base.en", device="cpu", compute_type="int8")
    parts, _ = _local.transcribe(io.BytesIO(audio), language="en", beam_size=1, vad_filter=True)
    return " ".join(p.text.strip() for p in parts)

async def transcribe(audio: bytes) -> str:
    log = logging.getLogger("jarvis.stt")
    key = os.getenv("GROQ_API_KEY") or ""
    for model in ("whisper-large-v3-turbo", "whisper-large-v3"):   # each has its own quota
        response = await _client.post("https://api.groq.com/openai/v1/audio/transcriptions",
            headers={"Authorization": f"Bearer {key}"}, data={"model": model, "language": "en"},
            files={"file": ("speech.wav", audio, "audio/wav")})
        if response.status_code != 429:
            break
        log.warning("Groq limit reached for %s", model)
    if response.status_code == 429:
        log.warning("Using speech recognition on this laptop")
        return await asyncio.to_thread(_transcribe_here, audio)
    if response.is_error:  # the reason, never our key
        log.error("Groq said: %s", response.text[:200].replace(key or "\0", "***"))
    response.raise_for_status()
    return response.json().get("text", "")

# ---- text-to-speech: runs on this laptop ----
MODEL_DIR = Path(__file__).resolve().parents[2] / "models" / "kokoro"
MODEL_FILES = ("kokoro-v1.0.onnx", "voices-v1.0.bin")
DEFAULT_VOICE = "bm_daniel"          # British male; bm_george also works
_kokoro = None
_lock = threading.Lock()

class Audio:
    """Same two methods the server used on the old streaming response."""
    def __init__(self, data: bytes) -> None:
        self.data = data

    async def aiter_bytes(self):
        for i in range(0, len(self.data), 8192):
            yield self.data[i:i + 8192]

    async def aclose(self) -> None:
        pass

def _resample(samples: np.ndarray, source: int, target: int) -> np.ndarray:
    """Low-pass, then change the sample rate (Kokoro speaks at 24 kHz)."""
    if source == target:
        return samples
    if target < source:
        cutoff = 0.45 * target / source
        n = np.arange(-48, 49)
        taps = 2 * cutoff * np.sinc(2 * cutoff * n) * np.hamming(len(n))
        samples = np.convolve(samples, taps / taps.sum(), mode="same")
    count = int(len(samples) * target / source)
    return np.interp(np.arange(count) * source / target, np.arange(len(samples)), samples)

def _render(text: str, fmt: str, sample_rate: int | None) -> bytes:
    global _kokoro
    started = time.monotonic()
    with _lock:                      # one sentence at a time
        if _kokoro is None:
            from kokoro_onnx import Kokoro
            model, voices = (MODEL_DIR / name for name in MODEL_FILES)
            if not (model.exists() and voices.exists()):
                raise RuntimeError("Voice model missing: run python -m backend.voice.download_voice")
            _kokoro = Kokoro(str(model), str(voices))
        voice = os.getenv("TTS_VOICE") or DEFAULT_VOICE
        samples, rate = _kokoro.create(text, voice=voice, speed=float(os.getenv("TTS_SPEED") or 1.0),
                                       lang="en-gb" if voice.startswith("b") else "en-us")
    target = sample_rate or rate
    samples = np.clip(_resample(samples, rate, target), -1.0, 1.0)
    if fmt == "pcm":                 # ESP32: raw 16-bit mono
        return (samples * 32767).astype("<i2").tobytes()
    out = io.BytesIO()
    soundfile.write(out, samples, target, format="MP3" if fmt == "mp3" else "WAV")
    logging.getLogger("jarvis.tts").info("Voice for %d characters took %.1f s", len(text), time.monotonic() - started)
    return out.getvalue()

async def warm_up() -> None:
    """Load the voice model at startup, so the first reply does not pay for it."""
    try:
        await asyncio.to_thread(_render, "Ready.", "mp3", None)
    except Exception as error:
        logging.getLogger("jarvis.tts").warning("Voice warm-up failed: %s: %s", type(error).__name__, error)

async def synthesize(text: str, fmt: str = "mp3", sample_rate: int | None = None) -> Audio:
    return Audio(await asyncio.to_thread(_render, text, fmt, sample_rate))
