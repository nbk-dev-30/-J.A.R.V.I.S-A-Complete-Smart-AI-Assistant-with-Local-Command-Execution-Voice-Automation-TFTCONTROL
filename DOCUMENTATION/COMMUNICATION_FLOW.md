# Communication flow and protocol

## 1. Browser ↔ Python backend

The dashboard is served from the same origin as the API.

| Route | Type | Purpose |
|---|---|---|
| `/` | HTTP | Serves the dashboard static files |
| `/stt` | POST | Accepts WAV audio and returns a transcript |
| `/tts` | POST | Accepts JSON text and returns generated MP3 audio |
| `/ws` | WebSocket | Chat, streamed AI events, status, and permission responses |
| `/wake` | WebSocket | Receives laptop microphone PCM frames for OpenWakeWord |
| `/devices` | WebSocket | Streams device/weather/news state and accepts fixed device-tool requests |

The server checks request origins for voice and WebSocket routes. Its configured host is intentionally local-only.

### `/ws` message outline

Client messages include:

- `{"type":"chat","text":"..."}` — submit a chat request.
- `{"type":"permission","id":"...","ok":true}` — approve or deny a pending action.
- `{"type":"stop"}` — cancel the current response.
- `{"type":"personalities"}`, `select`, and `save` — load or change personality profiles.
- `"ping"` — request backend status.

Server events include `status`, `personalities`, `delta`, `tool`, `confirm`, `confirm_end`, `done`, `error`, `notice`, and `media`.

## 2. Laptop ↔ ESP32-S3

- Transport: WebSocket.
- ESP32 server port: `81`.
- Protocol version: `v: 1`.
- Authentication/integrity: HMAC-SHA256 over the serialized `body` string.
- Device identity: `device_id`.
- Command tracking: `command_id`.
- Replay/order protection: monotonically increasing `sequence` plus timestamp.

A signed frame has this shape:

```json
{
  "v": 1,
  "body": "{\"device_id\":\"jarvis_esp32_01\",\"command_id\":\"...\",\"action\":\"hello\",\"payload\":{},\"timestamp\":0,\"sequence\":1}",
  "sig": "<HMAC-SHA256 hex digest>"
}
```

The signature is calculated over the exact `body` string, not a separately re-serialized JSON object. The bridge and firmware must therefore retain the same signing convention.

### Handshake

1. The laptop connects to `ws://<ESP32-IP>:81`.
2. It sends a signed `hello`.
3. If the ESP32 has no usable NTP time, it may return `CHALLENGE` with a nonce.
4. The laptop repeats `hello` with that nonce.
5. A successful response opens the session.

The ESP32 accepts authenticated commands and returns signed acknowledgements. Events are sent to a client that has completed `hello`.

### Command families

The firmware README documents these command actions:

- `set_device` — relay device and ON/OFF state.
- `set_rgb` — RGB colour/state/brightness.
- `set_theme` — apply a UI/light theme.
- `set_effect` — start an RGB effect.
- `set_brightness` — set brightness percentage.
- `set_weather` — send temperature, humidity, and condition.
- `set_news` — send headline strings.
- `hello` — session handshake.

Events from the ESP32 include:

- `acknowledgement` — result for a command ID.
- `request_info` — asks the backend to refresh information.
- `state` — light, fan, RGB state, RGB channels, brightness, and effect.

The backend uses millisecond-scale sequence values to avoid the stale/low sequence issue called out in the firmware README. Do not independently change sequence generation in only one endpoint.

## 3. Configuration values that must match

| Laptop `.env` | Firmware `secrets.h` | Requirement |
|---|---|---|
| `JARVIS_DEVICE_ID` | `DEVICE_ID` | Exact match |
| `JARVIS_DEVICE_SECRET` | `DEVICE_SECRET` | Exact match; at least 16 characters |
| `JARVIS_DEVICE_HOST` | — | ESP32 IP address |
| `JARVIS_DEVICE_PORT` | — | Normally `81` |
| — | `WIFI_SSID` | Local Wi-Fi SSID |
| — | `WIFI_PASSWORD` | Local Wi-Fi password |

The ESP32 and laptop must be able to reach each other on the same trusted network. Permit the Python process through the Windows private-network firewall if necessary.

## 4. Data paths and privacy

- Laptop mic audio is sent from the browser to the local backend and then to Groq for STT.
- Laptop wake-word audio is streamed to the local backend for OpenWakeWord inference.
- Screen screenshots may be sent to a configured cloud vision provider.
- AI chat/tool context is sent to NVIDIA.
- ESP32 mic audio is processed on the device for the fixed local command set; the firmware documentation says it is not streamed to the laptop.
- Device commands and state travel over the local, authenticated but unencrypted WebSocket link.
