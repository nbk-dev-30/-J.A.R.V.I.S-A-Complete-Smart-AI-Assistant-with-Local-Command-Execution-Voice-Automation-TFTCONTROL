# Configuration reference

## 1. Laptop `.env`

Copy `.env.example` to `.env` or run `python setup_env.py` from `JARVIS_project/`. Never commit `.env`.

| Variable | Purpose | Required |
|---|---|---|
| `NVIDIA_API_KEY` | NVIDIA API key for Nemotron chat and NVIDIA vision fallback | Yes for AI chat |
| `NVIDIA_API_BASE_URL` | OpenAI-compatible NVIDIA API base URL | Default supplied |
| `NVIDIA_MODEL` | Chat model identifier | Default supplied |
| `NVIDIA_VISION_MODEL` | Optional model override for screen vision | No |
| `NVIDIA_TEMPERATURE` | Chat sampling temperature | No |
| `NVIDIA_MAX_TOKENS` | Maximum output tokens | No |
| `NVIDIA_THINKING` | Enables model thinking when set to `true` | No |
| `NVIDIA_TIMEOUT` | Request timeout in seconds | No |
| `GROQ_API_KEY` | Groq speech-to-text and optional vision provider | Required for primary STT |
| `GROQ_VISION_MODEL` | Optional Groq vision model override | No |
| `TTS_VOICE` | Kokoro voice ID; supplied default is `bm_daniel` | No |
| `TTS_SPEED` | Kokoro speech speed | No |
| `LOCAL_STT_MODEL` | Faster-Whisper model name for the optional 429 fallback | No |
| `WEATHER_API_KEY` | OpenWeather API key | Optional |
| `WEATHER_LOCATION` | City/location query for weather | Optional |
| `NEWS_API_KEY` | GNews or NewsAPI key | Optional |
| `NEWS_PROVIDER` | `gnews` (default) or `newsapi` | No |
| `JARVIS_DEVICE_HOST` | ESP32 IP address; enter host only, without `ws://` | Optional |
| `JARVIS_DEVICE_PORT` | ESP32 WebSocket port; default `81` | Optional |
| `JARVIS_DEVICE_ID` | ESP32 device identifier | Must match firmware if linked |
| `JARVIS_DEVICE_SECRET` | HMAC secret | Must match firmware if linked |
| `JARVIS_HOST` | Dashboard bind host; must remain `127.0.0.1` or `localhost` | Default supplied |
| `JARVIS_PORT` | Dashboard port; default `8000` | No |

### Example values

The supplied `.env.example` contains non-secret defaults and blank credential fields. A typical device configuration resembles:

```dotenv
JARVIS_DEVICE_HOST=192.XX.XXX.XX
JARVIS_DEVICE_PORT=81
JARVIS_DEVICE_ID=jarvis_esp32_01
JARVIS_DEVICE_SECRET=replace_with_the_same_long_random_secret
```

Use the actual IP shown by the ESP32/network router. The example IP is illustrative only.

### Service behavior notes

- `NVIDIA_API_BASE_URL` and `NVIDIA_MODEL` have defaults in `backend/config.py`.
- `GROQ_API_KEY` is used for the primary STT request. Local `faster-whisper` is attempted only when Groq returns HTTP 429, not for all failures.
- Weather uses OpenWeather. News uses GNews by default or NewsAPI when `NEWS_PROVIDER=newsapi`; Google News RSS is also used as a fallback.
- The ESP bridge starts only when the device host and secret are configured.
- The backend's host guard is intentional. Do not expose the dashboard by changing `JARVIS_HOST` to `0.0.0.0` or a LAN address.

## 2. Firmware `secrets.h`

Copy `JARVIS_firmware_v2/JARVIS_TFT_RGBSTRIP/secrets.h.example` to `secrets.h` in the same directory.

Set:

```cpp
#define WIFI_SSID     "your_wifi_name"
#define WIFI_PASSWORD "your_wifi_password"
#define DEVICE_ID     "jarvis_esp32_01"
#define DEVICE_SECRET "same_long_secret_as_JARVIS_DEVICE_SECRET"
```

`DEVICE_ID` and `DEVICE_SECRET` must match the laptop `.env` values exactly. The firmware README specifies a secret of at least 16 characters. Keep the actual file local and untracked.

## 3. Local runtime configuration

`backend/ai/desktop.py` reads `config/directories.json`. If it does not exist, the application creates default aliases based on the current user's home directory and a `D:\` drive alias. This file is intentionally excluded from the repository because the supplied archive contained machine-specific paths.

`backend/ai/personality.py` reads/writes `config/personality.json`. If absent, built-in defaults are used. Custom personality data is local runtime state and is excluded from Git.

## 4. Local model files

The Kokoro files are downloaded into `JARVIS_project/models/kokoro/` by:

```powershell
python -m backend.voice.download_voice
```

The downloaded files are ignored by Git. The ESP32 speech model `JARVIS_firmware_v2/JARVIS_TFT_RGBSTRIP/model/srmodels.bin` is a separate firmware asset and is retained in the repository.
