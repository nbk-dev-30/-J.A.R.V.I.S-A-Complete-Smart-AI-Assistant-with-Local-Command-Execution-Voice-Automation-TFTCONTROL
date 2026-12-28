# JARVIS firmware

## First test: keep mains disconnected
`RELAY_ON` is `HIGH`, as in the original `jarvis_link.ino`. **If your relay board is active-low, both
relays will be ON at boot.** Power up with no appliance connected. If the relays click on, set
`RELAY_ON LOW` in `src/config.h`. Add a pull resistor to the OFF level on GPIO3 and GPIO18, because
the pins float until the sketch starts. Some 5 V active-low boards do not switch off cleanly from 3.3 V.
Keep mains wiring enclosed, fused and isolated from the low-voltage side.

## Build and flash
1. Arduino IDE, esp32 core 3.3.13 or 4.0.0 (both compile-tested; neither run on hardware). Libraries: TFT_eSPI, WebSockets (Markus Sattler), ArduinoJson 7.
2. Keep your working `User_Setup.h` (`User_Setup_example.h` is for reference).
3. Copy `secrets.h.example` to `secrets.h`. `DEVICE_SECRET` must be at least 16 characters.
4. Tools: board **ESP32S3 Dev Module**, Flash **16MB**, PSRAM **OPI PSRAM**, Partition Scheme **Custom**
   (uses `partitions.csv` here: two 6 MB app slots + model partition).
5. Upload the sketch.
6. Flash the speech models once (again only after "Erase All Flash"):
   `python -m esptool --chip esp32s3 --port <PORT> write_flash 0xC10000 model/srmodels.bin`

## Wiring
| Part | Pins |
|---|---|
| Light relay / fan relay | GPIO 3 / GPIO 18 |
| INMP441 SCK, WS, SD | 21, 47, 38 (L/R to GND, VDD 3.3 V) |
| MAX98357A BCLK, LRC, DIN | 16, 17, 15 |
| RGB R, G, B (MOSFET gates) | 4, 5, 6 |
| TFT SCLK, MISO, MOSI, CS, DC, RST, touch CS | 12, 13, 11, 10, 9, 8, 7 |

## Voice (ESP32 microphone: local commands only)
Say "Jarvis", wait for the beep, then: turn on/off the light(s); turn on/off the fan; turn the lights
red/green/blue/white/purple; warm light mode; turn off the color lights; set brightness to twenty five /
fifty / seventy five / one hundred percent. Anything else is ignored. No audio leaves the ESP32.

For conversation, use the web dashboard with the laptop's microphone and speaker.

## Laptop backend
Lives in your JARVIS V2 project (`backend/esp/`). It shares device state, weather and news with the
ESP32. Device panel: http://127.0.0.1:8000/panel

## Protocol
WebSocket server on the ESP32, port 81. Text frame: `{"v":1,"body":"<json>","sig":HMAC-SHA256(body)}`.
Command body: `device_id, command_id, action, payload, timestamp, sequence` (sequence must always increase).

| Direction | Message |
|---|---|
| to ESP32 | `set_device`, `set_rgb`, `set_theme`, `set_effect` (unchanged) |
| to ESP32 | `hello`, `set_brightness {percent}`, `set_weather {temperature,humidity,condition}`, `set_news {headlines[]}` |
| from ESP32 | signed `acknowledgement`; events `request_info`, `state {light,fan,rgb_on,r,g,b,brightness,effect}` |

Events go only to a client that sent `hello`. If the ESP32 has no NTP time, `hello` returns
`CHALLENGE` with a nonce; repeating it with that nonce opens the session.
If your old backend uses small sequence numbers, the ESP32 rejects them after the bridge has
connected (it sends millisecond timestamps). Use the same scheme in both.

## Files
| File | Role |
|---|---|
| `JARVIS_TFT_RGBSTRIP.ino` | Your UI and RGB code, with small hooks |
| `jarvis_link.ino` | Network and protocol |
| `jarvis_app.ino` | `setDevice`, `applyColor`, voice actions, status redraws |
| `src/config.h` | Pins and tuning |
| `src/devices/relays.*` | Relay output, safe start |
| `src/audio/speaker.*` | Playback queue task |
| `src/audio/audio_assets.*` | Your recordings (regenerate with `tools/make_audio_assets.py`) |
| `src/voice/voice.*` | Mic, wake word, offline commands |

Tasks: mic feed (core 0), speech detection and speaker (core 1). The TFT, relays, RGB and network stay in `loop()`.

## Test order on hardware
1. Boot: greeting plays, UI as before. 2. Relays by touch, no mains. 3. Serial shows `VOICE: ready`.
4. "Jarvis" gives a beep; try each command. 5. Start the backend: connection sound, BACKEND ONLINE, weather and news. Open /panel.
6. Tap LIGHT on the TFT: the panel follows. Click Fan on the panel: the relay and TFT follow.
7. Stop the backend: offline sound, local commands still work.

## Limitations
- Not run on hardware. The mic code is new, because your tested capture code was not supplied.
- The mic is muted while recordings play.
- Saying "Hey Jarvis" to the laptop near the ESP32 will also wake the ESP32 (it hears "Jarvis").
- No processing, error or wake recordings; a beep covers these.
- The link is authenticated but not encrypted; use it only on your own network.
- Wake word accuracy and the command phrases need tuning with your voice and room.


## NOTE
- THE User_Setup.h is specific to my tft display configuration, check yours and update it accordingly