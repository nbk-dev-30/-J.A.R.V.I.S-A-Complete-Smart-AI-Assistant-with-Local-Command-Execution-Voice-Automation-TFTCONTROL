# JARVIS laptop application

This directory contains the Windows/Python laptop side of J.A.R.V.I.S.

- `backend/` — FastAPI server, NVIDIA AI/tool orchestration, Groq STT/Kokoro TTS, OpenWakeWord, desktop/browser actions, and ESP32 bridge.
- `frontend/src/` — dashboard HTML, CSS, and JavaScript.
- `check_esp.py` — ESP32 connectivity and signed-handshake diagnostic.
- `check_screen.py` — local screenshot and vision-provider diagnostic.
- `setup_env.py` — creates/updates `.env` using `.env.example`.
- `requirements.txt` — canonical Python dependency entry point.
- `requirements-esp.txt` — additional browser/audio/Windows integration dependencies.

Use Python 3.12 on Windows. Follow [`SETUP.md`](SETUP.md) before starting the backend. The backend entry point is:

```powershell
python -m backend.main
```

Run the command from this directory with the project's `.venv` active. The dashboard is served at `http://127.0.0.1:8000`.

Do not commit `.env`, `.venv/`, `browser_profile/`, `logs/`, `models/`, or generated `config/` state.
