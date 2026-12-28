# System architecture

## 1. System boundary

J.A.R.V.I.S. is split into a laptop application and an ESP32-S3 device.

```text
                   External services
       NVIDIA API | Groq API | Weather | News/RSS
                         ▲
                         │ HTTPS
                         ▼
┌─────────────────────────────────────────────────────────────┐
│ Laptop — Windows / Python 3.12                              │
│                                                             │
│  Browser dashboard                                          │
│  frontend/src                                               │
│       │ HTTP + WebSocket                                    │
│       ▼                                                     │
│  FastAPI server — backend/server.py                         │
│       ├── Conversation / intent routing                     │
│       ├── NVIDIA chat + tool calling                        │
│       ├── Browser and desktop actions                       │
│       ├── Screen capture and vision provider                │
│       ├── Groq STT / Kokoro ONNX TTS / OpenWakeWord         │
│       ├── Windows media watcher                             │
│       └── ESP service + authenticated bridge                │
└───────────────────────────────┬─────────────────────────────┘
                                │ WebSocket, port 81
                                │ HMAC-SHA256 signed frames
                                ▼
┌─────────────────────────────────────────────────────────────┐
│ ESP32-S3 firmware                                           │
│                                                             │
│  TFT + touch UI | Relay outputs | Analogue RGB PWM          │
│  ESP-SR wake/command recognition | I2S speaker              │
│  State events | Weather/news display                        │
└─────────────────────────────────────────────────────────────┘
```

The dashboard is served by the Python backend from `frontend/src`; it does not require a separate frontend build step in the supplied archive.

## 2. Backend startup

1. `python -m backend.main` imports `backend.config`.
2. `config.py` loads `JARVIS_project/.env`, applies default NVIDIA/Grok API base settings, and reads host/port.
3. `main.py` configures console and file logging and enforces a local-only host (`127.0.0.1` or `localhost`).
4. Uvicorn starts `backend.server:app`.
5. FastAPI's lifespan starts the ESP/weather/news service and attempts a Kokoro voice warm-up.
6. Static dashboard files are mounted at `/`.

The server writes its log to `logs/jarvis.log`; the directory is retained by `logs/.keep`.

## 3. Conversation and tool execution

- `frontend/src/app.js` connects to `/ws`, sends chat messages, polls status, and receives streamed events.
- `backend/server.py` creates a `Conversation` instance for the WebSocket session.
- `backend/ai/conversation.py` first checks direct intents, then sends messages and tool schemas to `backend/ai/nemotron.py`.
- `backend/ai/nemotron.py` streams NVIDIA OpenAI-compatible chat-completion deltas.
- `backend/ai/tool_manager.py` exposes a fixed tool set. Hardware commands are mapped to fixed ESP32 actions; desktop and browser tools are delegated to their modules.
- Tool execution results are returned to the model and then streamed to the dashboard.

The tool manager is the action boundary; the model is not given a general shell tool.

## 4. Voice paths

### Laptop/dashboard voice

1. The browser requests microphone access.
2. `frontend/src/voice.js` records audio and converts it to 16 kHz mono WAV.
3. `/stt` calls `backend/voice/speech.py`, which sends the audio to Groq.
4. On Groq HTTP 429, the code attempts `faster-whisper` locally if that optional package is installed.
5. The transcript is submitted through `/ws` as a normal chat message.
6. Replies are streamed to the dashboard. Normal reply playback currently uses browser `speechSynthesis` because `USE_DANIEL` is false in the supplied frontend code.
7. `/tts` renders through local Kokoro ONNX. The frontend also uses this endpoint for a permission prompt and falls back to browser speech synthesis if it fails.

The laptop wake-word toggle streams 16 kHz audio frames from the browser to `/wake`; `openwakeword` checks the `hey_jarvis` model and notifies the frontend when detected.

### ESP32 voice

The ESP32 microphone is handled by `src/voice/voice.cpp` using Espressif speech-recognition components. The firmware listens for its wake word, then recognizes a fixed set of local smart-home phrases. It does not forward microphone audio to the laptop. Commands are applied locally to relays/RGB and prerecorded audio is played by the I2S speaker.

## 5. Browser and desktop automation

There are two distinct browser/desktop paths:

- `backend/ai/browser.py` starts a Playwright persistent context in `JARVIS_project/browser_profile/`. It prefers Brave at a hard-coded Windows path and otherwise selects the Microsoft Edge channel.
- `backend/ai/actions.py`, `desktop.py`, `screen.py`, and `focus.py` interact with the user's visible Windows desktop/default browser using browser launching, Windows window APIs, and PyAutoGUI.

Screen reading captures a screenshot and submits it to the first configured vision provider (Groq first, then NVIDIA). This is a cloud data transfer when a provider is used. Desktop/browser actions may request permission through the dashboard; the exact approval behavior is implemented in the source.

## 6. Smart-home service and bridge

- `backend/esp/service.py` owns current device/weather/news state, periodic refreshes, and dashboard subscriptions.
- `backend/esp/bridge.py` connects to the ESP32 WebSocket, signs commands, checks signed responses, tracks acknowledgements, and reconnects.
- `/devices` streams current state to the smart-home dashboard and accepts fixed tool names for device actions.
- The ESP32 publishes state changes after local touch/voice actions; laptop commands are acknowledged and reflected back.

Weather/news are fetched for the web dashboard and sent to the TFT when the bridge is online.

## 7. Main source responsibilities

| Path | Responsibility |
|---|---|
| `backend/main.py` | Application entry point and Uvicorn startup |
| `backend/server.py` | FastAPI routes, WebSockets, permissions, static dashboard |
| `backend/config.py` | Environment loading and configuration status |
| `backend/ai/conversation.py` | Conversation history and tool-call loop |
| `backend/ai/nemotron.py` | NVIDIA streaming API client |
| `backend/ai/intents.py` | Direct spoken/text command matching |
| `backend/ai/tool_manager.py` | Fixed tool registry and routing |
| `backend/ai/actions.py` | Web navigation and screen vision |
| `backend/ai/desktop.py` | File/folder and browser actions |
| `backend/ai/browser.py` | Dedicated Playwright browser |
| `backend/ai/screen.py` | Screen location and mouse/keyboard operations |
| `backend/esp/service.py` | Device state and weather/news lifecycle |
| `backend/esp/bridge.py` | Signed ESP32 WebSocket protocol |
| `backend/voice/speech.py` | Groq STT and local Kokoro TTS |
| `backend/voice/wake_word.py` | Laptop OpenWakeWord detector |
| `backend/media.py` | Windows media playback status |
| `frontend/src/` | Dashboard, chat, voice, settings, and smart-home UI |
| `JARVIS_TFT_RGBSTRIP.ino` | TFT UI and RGB engine |
| `jarvis_link.ino` | ESP32 Wi-Fi/WebSocket protocol |
| `jarvis_app.ino` | Firmware application glue and local voice actions |
| `src/voice/voice.cpp` | ESP32 wake/command recognition |
| `src/audio/` | Speaker playback and prerecorded audio assets |
