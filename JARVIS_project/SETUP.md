# JARVIS Project — Setup (Windows / Python 3.12)

This guide covers the laptop application in this directory. Firmware setup is documented separately under `../DOCUMENTATION/HARDWARE_AND_FIRMWARE.md`.

## 1. Prerequisites

- Windows 10 or Windows 11.
- Python 3.12 installed and available through the Windows Python launcher (`py -3.12`).
- A supported browser: Brave at the path configured in `backend/ai/browser.py`, or Microsoft Edge (the code falls back to the `msedge` Playwright channel).
- Microphone and speaker permissions in the browser for voice interaction.
- Internet access for configured AI/STT/news/weather services.

The code uses Windows-specific functionality in desktop/window handling and media detection. Linux/macOS are not supported by the current implementation.

## 2. Create a clean virtual environment

Run from this directory:

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\Activate.ps1
python --version
```

The version output should begin with `Python 3.12`.

If PowerShell blocks activation, use CMD instead:

```bat
.venv\Scripts\activate.bat
```

Do not copy a virtual environment from another machine or Python version.

## 3. Install dependencies

```powershell
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
```

`requirements.txt` includes the shared backend packages and includes `requirements-esp.txt` for the additional browser, audio, and Windows integration dependencies.

The project has not been supplied with a Python 3.12 lockfile. The manifest is a dependency declaration, not proof that every dependency combination has been tested on every Windows installation.

### Optional local Whisper fallback

The normal speech-to-text path uses Groq. The code attempts the local `faster-whisper` fallback when Groq returns HTTP 429 (rate limit). To install that optional fallback:

```powershell
python -m pip install -r requirements-local-stt.txt
```

The current code does not automatically use this fallback for a missing/invalid Groq key or every other Groq error.

## 4. Create local environment configuration

The repository includes `.env.example`, not a real `.env`.

```powershell
python setup_env.py
```

This creates `.env` from `.env.example`, or appends missing settings without overwriting existing values. Edit `.env` and add the required values.

At minimum, configure:

- `NVIDIA_API_KEY` for AI chat.
- `GROQ_API_KEY` for the primary speech-to-text service.
- `WEATHER_API_KEY` and `WEATHER_LOCATION` if weather is wanted.
- `NEWS_API_KEY` if using GNews or NewsAPI; the backend also has an RSS fallback.
- `JARVIS_DEVICE_HOST`, `JARVIS_DEVICE_ID`, and `JARVIS_DEVICE_SECRET` if connecting the ESP32.

See [`../DOCUMENTATION/CONFIGURATION.md`](../DOCUMENTATION/CONFIGURATION.md) for all settings and matching firmware values.

## 5. Download the local Kokoro TTS models

The model files are not tracked in Git because the ONNX file is larger than GitHub's standard 100 MB file limit. Download them into `models/kokoro/`:

```powershell
python -m backend.voice.download_voice
```

The script downloads `kokoro-v1.0.onnx` and `voices-v1.0.bin`. The total download is approximately 354 MB based on the sizes in the supplied archive.

The backend attempts to warm up Kokoro during startup. If the model is missing, it logs a warm-up warning. The dashboard's normal reply playback currently uses the browser's built-in `speechSynthesis` path (`USE_DANIEL = false` in `frontend/src/voice.js`); the `/tts` endpoint and voice prompts use the local Kokoro renderer, with browser speech synthesis as a frontend fallback for the permission prompt.

## 6. Start JARVIS

From this directory, with `.venv` active:

```powershell
python -m backend.main
```

Open `http://127.0.0.1:8000` in the browser.

Do not change `JARVIS_HOST` to a LAN/public address. `backend/main.py` intentionally exits unless the host is `127.0.0.1` or `localhost`.

## 7. Useful diagnostics

Run these from this directory, with the same `.venv` active:

```powershell
python check_esp.py
python check_screen.py
```

- `check_esp.py` checks the configured TCP connection and signed WebSocket hello to the ESP32. Stop the main backend before running it.
- `check_screen.py` captures a local screenshot into `screen_test.jpg` and tests configured vision providers. That screenshot is private local runtime data and is ignored by Git.

## 8. Runtime directories

The application may create these directories/files locally:

- `.venv/` — Python environment.
- `.env` — credentials and settings.
- `browser_profile/` — persistent Playwright browser state.
- `logs/` — application logs and diagnostic screenshots.
- `models/kokoro/` — downloaded local voice models.
- `config/directories.json` — local folder aliases, generated on first use.
- `config/personality.json` — active/custom personality state, written when changed.

These are machine-specific or runtime files and must not be committed.

## 9. Troubleshooting

### `ModuleNotFoundError: No module named 'uvicorn'`

The environment running JARVIS does not have Uvicorn installed. Activate the project `.venv` and run:

```powershell
python -m pip install -r requirements.txt
python -c "import uvicorn; print(uvicorn.__version__)"
```

Use `python -m pip`, not a `pip` command that might point to another Python installation.

### Dashboard does not open

- Confirm the terminal reports the server starting on `127.0.0.1:8000`.
- Check whether another process is already using port 8000.
- Open `http://127.0.0.1:8000`, not `http://0.0.0.0:8000`.

### Speech-to-text fails

- Check `GROQ_API_KEY` and internet connectivity.
- The local `faster-whisper` fallback is only attempted on Groq HTTP 429 in the current code.
- Install `requirements-local-stt.txt` if you want that fallback.

### Kokoro reports a missing model

Run `python -m backend.voice.download_voice` from this directory and check that both files exist under `models/kokoro/`.

### ESP32 link stays offline

- Check that the laptop and ESP32 are on the same trusted local network.
- Set `JARVIS_DEVICE_HOST` to the ESP32 IP address (without a URL scheme).
- Check port `81`, matching device ID, and an identical secret of at least 16 characters in `.env` and `secrets.h`.
- Allow the Python executable through the Windows firewall on the private network.
- Run `python check_esp.py` with the backend stopped.

### Browser automation cannot start

- Install Brave at the path in `backend/ai/browser.py`, or install Microsoft Edge for the fallback channel.
- Confirm the Python environment includes Playwright.
- The application creates its own `browser_profile/` on first launch; do not copy a profile from another computer.

### Media playback detection is disabled

The media watcher uses Windows Runtime media-control APIs. If the optional WinRT packages or API are unavailable, the dashboard continues and logs a warning.

## 10. Scope

This setup guide does not alter application behavior. If a command or dependency behaves differently on a clean Python 3.12 machine, record the exact Python version, command, and traceback before changing source code.
