# J.A.R.V.I.S.

**Just A Rather Very Intelligent System**

J.A.R.V.I.S. is a Windows-first personal assistant that combines a browser-based AI dashboard, voice interaction, desktop and browser automation, and an ESP32-S3 smart-home controller.

This repository contains two connected projects:

- **`JARVIS_project/`** — Python backend, web dashboard, AI/tool orchestration, voice services, browser and desktop automation, and the laptop-to-ESP32 bridge.
- **`JARVIS_firmware_v2/`** — ESP32-S3 touchscreen interface, RGB lighting, relay control, offline voice commands, and the authenticated WebSocket link.


## Contents

```text
J.A.R.V.I.S/
├── README.md
├── .gitignore
├── DOCUMENTATION/
│   ├── ARCHITECTURE.md
│   ├── COMMUNICATION_FLOW.md
│   ├── CONFIGURATION.md
│   ├── HARDWARE_AND_FIRMWARE.md
│   └── TECHNICAL_AUDIT.md
├── JARVIS_project/
│   ├── .env.example
│   ├── .python-version
│   ├── requirements.txt
│   ├── requirements-esp.txt
│   ├── requirements-local-stt.txt
│   ├── SETUP.md
│   ├── backend/
│   ├── frontend/
│   ├── config/                 # generated local settings; ignored by Git
│   └── check_esp.py
└── JARVIS_firmware_v2/
    └── JARVIS_TFT_RGBSTRIP/
        ├── secrets.h.example
        ├── JARVIS_TFT_RGBSTRIP.ino
        ├── jarvis_app.ino
        ├── jarvis_link.ino
        ├── src/
        ├── model/srmodels.bin
        ├── partitions.csv
        └── README.md
```

The `config/` directory is created by the application when local folder aliases or custom personality settings are first saved. It is intentionally not pre-populated with machine-specific settings.

## Main capabilities

### Laptop application

- FastAPI/Uvicorn backend serves the dashboard and API endpoints on localhost.
- Streaming AI conversation through NVIDIA's OpenAI-compatible chat-completions API.
- Tool-based commands for smart-home controls, time/status, web search, YouTube, browser actions, screen reading, and desktop file/folder operations.
- Permission prompts for actions that require user approval.
- Browser automation through Playwright using a dedicated persistent JARVIS browser profile.
- Interaction with the currently visible desktop/browser through Windows automation and screen vision.
- Browser microphone capture, Groq speech-to-text, browser speech synthesis, and a local Kokoro ONNX TTS endpoint.
- Laptop wake-word detection using OpenWakeWord (`Hey Jarvis`).
- Weather and technology-news retrieval for the dashboard and ESP32.
- Windows media playback status reporting when the WinRT media APIs are available.

### ESP32-S3 device

- 320 × 240 TFT dashboard with ARC, TACTICAL, and MINIMAL themes.
- Touchscreen navigation and smart-home controls.
- Two relay outputs for the light and fan.
- Three-channel PWM control for a 12 V analogue RGB strip through external MOSFETs.
- Twelve named RGB effects plus manual colour/brightness control.
- On-device voice wake/command processing using Espressif speech-recognition components.
- Local prerecorded audio/beep feedback through a MAX98357A I2S amplifier.
- Signed WebSocket communication with the laptop backend for state, weather, and news.

The laptop wake phrase and ESP32 wake phrase are separate paths: the laptop dashboard uses `Hey Jarvis`; the firmware README describes saying `Jarvis` to the ESP32.

## Requirements

- Windows 10/11 is the intended laptop platform. Several modules use Windows APIs, `os.startfile`, Windows window handles, and WinRT media controls.
- Python **3.12** is the target interpreter for the laptop backend.
- An ESP32-S3 board matching the firmware configuration, with the required display, touch, microphone, amplifier, relays, and RGB MOSFET stage.
- Internet access for the NVIDIA and Groq services and any configured weather/news providers.
- Arduino IDE and the libraries/toolchain listed in the firmware README.

The bundled virtual environment from the original archive was deliberately removed. It contained Python 3.15 package/bytecode material and is not a portable way to reproduce the Python 3.12 environment. The requirements files are the installation starting point; a clean Python 3.12 installation still needs to be validated on the target machine.

## Quick start — laptop

Open PowerShell:

```powershell
cd JARVIS_project

py -3.12 -m venv .venv
.\.venv\Scripts\Activate.ps1

python -m pip install --upgrade pip
python -m pip install -r requirements.txt

python setup_env.py
```

Edit `JARVIS_project/.env` and add the API keys and device settings you intend to use. The `.env` file is created locally from `.env.example` and is ignored by Git.

Download the local Kokoro voice files when required:

```powershell
python -m backend.voice.download_voice
```

Then start the backend from inside `JARVIS_project`:

```powershell
python -m backend.main
```

Open:

```text
http://127.0.0.1:8000
```

Detailed steps and configuration notes are in [`JARVIS_project/SETUP.md`](JARVIS_project/SETUP.md).

## Quick start — firmware

1. Open `JARVIS_firmware_v2/JARVIS_TFT_RGBSTRIP/JARVIS_TFT_RGBSTRIP.ino` in Arduino IDE.
2. Install/configure the ESP32-S3 board support and libraries specified in the firmware README.
3. Copy `secrets.h.example` to `secrets.h` and set Wi-Fi credentials plus a device secret. Do not commit `secrets.h`.
4. Check the relay polarity and wiring before connecting any mains-powered appliance.
5. Select the ESP32-S3 Dev Module, 16 MB flash, OPI PSRAM, and the custom partition table.
6. Upload the sketch and flash `model/srmodels.bin` to the model partition at the address documented in the firmware README.
7. Set matching device ID and secret values in the laptop `.env`.

See [`DOCUMENTATION/HARDWARE_AND_FIRMWARE.md`](DOCUMENTATION/HARDWARE_AND_FIRMWARE.md) and the firmware's own README before powering hardware.

## Architecture and data flow

- Browser dashboard ↔ FastAPI backend: HTTP for `/stt` and `/tts`; WebSockets for `/ws`, `/wake`, and `/devices`.
- Backend ↔ NVIDIA: chat/tool-calling requests and, when configured, screen-vision requests.
- Backend ↔ Groq: speech-to-text and optional screen-vision requests.
- Backend ↔ weather/news services: configured external API/RSS requests.
- Backend ↔ ESP32-S3: WebSocket on port 81 with HMAC-SHA256 signed frames.
- ESP32 microphone audio is processed on-device for its local command set; the firmware README states that this audio is not streamed to the laptop.

A more detailed component map is in [`DOCUMENTATION/ARCHITECTURE.md`](DOCUMENTATION/ARCHITECTURE.md), and the message-level details are in [`DOCUMENTATION/COMMUNICATION_FLOW.md`](DOCUMENTATION/COMMUNICATION_FLOW.md).

## Important operating and security notes

- The backend deliberately binds to `127.0.0.1` by default and rejects non-local host configuration. Do not expose it to the public internet or forward its port.
- The ESP32 link is authenticated with HMAC, but the WebSocket transport is not encrypted. Keep it on a trusted local network.
- Screen-reading/vision features can send screenshots to the configured cloud vision provider. Groq STT sends laptop microphone recordings to Groq.
- The dedicated JARVIS browser profile is created locally at runtime. It can contain cookies and sessions after use; never commit it.
- API keys belong in `.env`; Wi-Fi credentials and the device secret belong in local `secrets.h`.
- The default relay polarity in `src/config.h` is active-high. If the physical relay board is active-low, configure the correct polarity before connecting an appliance. Follow the firmware safety warning.
- The large Kokoro ONNX and voice files are intentionally not in this repository because the ONNX file exceeds GitHub's normal 100 MB file limit. Use the retained downloader script.

## Project status and verification boundary

The source archive contains working application modules and firmware source, but this packaging audit did not flash hardware or run an end-to-end live API session. The firmware README itself distinguishes compile-tested ESP32 core versions from hardware validation and calls out the new microphone path as requiring hardware tuning. Do not interpret this documentation package as a new hardware certification or full regression test.

The audit findings and remaining checks are documented in [`DOCUMENTATION/TECHNICAL_AUDIT.md`](DOCUMENTATION/TECHNICAL_AUDIT.md).



## Documentation index

- [Architecture](DOCUMENTATION/ARCHITECTURE.md)
- [Communication flow and ESP32 protocol](DOCUMENTATION/COMMUNICATION_FLOW.md)
- [Configuration reference](DOCUMENTATION/CONFIGURATION.md)
- [Hardware and firmware](DOCUMENTATION/HARDWARE_AND_FIRMWARE.md)
- [Technical audit and recommendations](DOCUMENTATION/TECHNICAL_AUDIT.md)
