# Hardware and firmware reference

## 1. Target platform

The supplied firmware targets an ESP32-S3-WROOM-N16R8-class board, a 2.8-inch 320 × 240 TFT, touchscreen, two relay outputs, an analogue 12 V RGB strip driven by three external MOSFETs, an INMP441 microphone, and a MAX98357A I2S amplifier.

The main sketch is:

`JARVIS_firmware_v2/JARVIS_TFT_RGBSTRIP/JARVIS_TFT_RGBSTRIP.ino`

The project also includes `jarvis_app.ino`, `jarvis_link.ino`, `src/`, `User_Setup.h`, `partitions.csv`, and the ESP-SR model binary.

## 2. Pin map from the supplied firmware README/configuration

| Function | ESP32-S3 GPIO |
|---|---|
| Light relay | 3 |
| Fan relay | 18 |
| INMP441 BCLK/SCK | 21 |
| INMP441 WS/LRCLK | 47 |
| INMP441 SD/DOUT | 38 |
| MAX98357A BCLK | 16 |
| MAX98357A LRC | 17 |
| MAX98357A DIN | 15 |
| RGB red MOSFET gate | 4 |
| RGB green MOSFET gate | 5 |
| RGB blue MOSFET gate | 6 |
| TFT SCLK | 12 |
| TFT MISO | 13 |
| TFT MOSI | 11 |
| TFT CS | 10 |
| TFT DC | 9 |
| TFT RST | 8 |
| Touch CS | 7 |

The INMP441 L/R pin is documented as tied to GND for the left channel. Power the microphone from 3.3 V as stated in the firmware README.

## 3. Relay and mains safety

`src/config.h` defines `RELAY_ON` as `HIGH`. The firmware README explicitly warns that an active-low relay board can energize both relays at boot if the polarity is wrong.

- Identify the actual relay-board input polarity before connecting appliances.
- Set `RELAY_ON` to the correct level for the board.
- Verify relay OFF state with mains disconnected.
- Add the recommended pull resistors to the OFF level.
- Keep mains wiring enclosed, fused, isolated, and physically separated from low-voltage electronics.
- Do not use this documentation as a substitute for safe mains wiring practices.

GPIO3 is also noted in the source as a strapping/JTAG-related pin. Review the board schematic and boot behavior.

## 4. TFT, RGB, and UI

- Display: 320 × 240, rotation 1.
- Driver selection in the supplied `User_Setup.h`: ST7789.
- Touch calibration in the main sketch: `{440, 3266, 497, 3095, 1}`(CHECK FOR YOUR SPECIFIC TFT DISPLAY)
- UI themes: ARC, TACTICAL, MINIMAL.
- RGB outputs: GPIO 4/5/6 using LEDC PWM.
- The code has twelve named active RGB effects, plus OFF, manual RGB channel control, and brightness adjustment.
- The strip is analogue RGB, not individually addressable. Use suitable external MOSFET switching and a correctly rated 12 V supply. Do not connect a 12 V strip directly to ESP32 GPIO pins.

## 5. Local firmware voice

`src/voice/voice.cpp` uses ESP-SR front-end, WakeNet, and MultiNet components. It listens for the local wake phrase and then a fixed command set for lights, fan, RGB colour, warm mode, OFF, and preset brightness values.

`src/audio/` provides I2S playback and embedded recorded responses. The firmware README states that microphone audio remains on the ESP32. The microphone is muted while playback clips are active to reduce self-triggering.

The speech models are stored in the `model` partition. If the partition is blank, local voice initialization is disabled. The firmware README gives this flash command:

```powershell
python -m esptool --chip esp32s3 --port <PORT> write_flash 0xC10000 model/srmodels.bin
```

Run it from the firmware sketch directory after installing `esptool` and replacing `<PORT>` with the actual serial port. The model file is included in this repository.

## 6. Arduino IDE configuration from the supplied firmware README

- Board: **ESP32S3 Dev Module**
- Flash size: **16 MB**
- PSRAM: **OPI PSRAM**
- Partition scheme: **Custom**, using the included `partitions.csv`
- Libraries: TFT_eSPI, WebSockets (Markus Sattler), ArduinoJson 7
- ESP32 Arduino core versions noted by the firmware README: 3.3.13 or 4.0.0

Keep the supplied working `User_Setup.h`. The README says the listed core versions were compile-tested but not run on hardware; it also notes that the added microphone code needs hardware testing/tuning. Validate the complete firmware on the actual board before relying on it.

## 7. Firmware module map

| File | Role |
|---|---|
| `JARVIS_TFT_RGBSTRIP.ino` | Main TFT UI, navigation, RGB engine, setup/loop |
| `jarvis_app.ino` | Glue for device state, local voice commands, UI updates |
| `jarvis_link.ino` | Wi-Fi, WebSocket server, signed protocol |
| `src/config.h` | GPIO and audio/backend constants |
| `src/devices/relays.*` | Relay initialization and switching |
| `src/audio/speaker.*` | I2S speaker queue and beep/playback |
| `src/audio/audio_assets.*` | Embedded prerecorded response assets |
| `src/voice/voice.*` | ESP-SR microphone/wake/command pipeline |
| `model/srmodels.bin` | ESP-SR model payload |
| `partitions.csv` | OTA app slots and model partition |

## 8. Suggested hardware test order

Use the sequence in the firmware README:

1. Keep mains disconnected and verify boot.
2. Verify TFT and touchscreen.
3. Verify relay state and polarity without an appliance connected.
4. Verify RGB outputs with a suitable low-voltage supply and MOSFET stage.
5. Confirm the serial log reports `VOICE: ready`.
6. Test the wake word and each local command.
7. Start the laptop backend and verify backend connection, weather/news, and `/panel`.
8. Test state synchronization in both directions.
9. Stop the backend and confirm local ESP32 commands continue to work.

The `/panel` path is mentioned in the firmware README as a device panel route, but the supplied Python server's actual dashboard is served at `/`; use the implemented dashboard and verify the panel route against the running version before relying on it.
