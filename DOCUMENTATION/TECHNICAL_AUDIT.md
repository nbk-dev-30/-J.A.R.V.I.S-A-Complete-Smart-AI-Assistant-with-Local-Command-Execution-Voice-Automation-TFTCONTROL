# Technical audit — GitHub-ready packaging

## 1. Executive summary

The supplied archive contains a modular Windows laptop application and an ESP32-S3 firmware project. The Python side is organized into backend AI, voice, ESP bridge, and frontend modules. The firmware separates the main TFT/RGB sketch from network, application glue, relay, speaker, and voice modules.

The main release risks in the supplied archive were packaging/privacy issues rather than source-code edits. They have been addressed in this GitHub-ready package by excluding local/runtime material and adding documentation and configuration templates.

**No Python, JavaScript, HTML, CSS, Arduino, C, or C++ application/firmware source code was intentionally modified.**

## 2. Packaging findings and actions

| Severity | Finding in supplied archive | Release action |
|---|---|---|
| Critical | `.env` was included in the archive | Excluded; added `.env.example` |
| Critical | `secrets.h` was included (its values were blank in this copy, but it is a local secret file) | Excluded; added `secrets.h.example` |
| Critical | `browser_profile/` contained extensive browser state/cache/session data | Entire directory excluded |
| High | Bundled `.venv/` included Python 3.15 package/bytecode material, while the requested target is Python 3.12 | Excluded; added Python 3.12 setup instructions |
| High | `config/directories.json` contained a Windows user path and machine-specific locations | Excluded; application generates local defaults when missing |
| High | `kokoro-v1.0.onnx` was approximately 325.5 MB, exceeding GitHub's normal 100 MB file limit | Excluded; retained downloader script and documented download step |
| Medium | `setup_env.py` expects `.env.example`, but the supplied archive did not contain it | Added `.env.example` |
| Medium | Firmware README instructs copying `secrets.h.example`, but the supplied archive did not contain that example | Added `secrets.h.example` |
| Medium | Existing `requirements-esp.txt` did not declare the complete backend dependency set | Added canonical `requirements.txt`; retained original dependency file |
| Medium | Runtime logs and screen captures were bundled | Excluded; ignore rules added |
| Low | Python bytecode and IDE-local settings were bundled | Excluded |

The Kokoro files in the original archive were `kokoro-v1.0.onnx` (325,532,387 bytes) and `voices-v1.0.bin` (28,214,398 bytes). The firmware speech model `model/srmodels.bin` (3,340,322 bytes) is retained.

## 3. Application architecture review

### Strengths

- Clear module boundaries for conversation, intent handling, tool registration, voice, ESP32 service, and WebSocket bridge.
- NVIDIA chat requests are streamed.
- The model receives a fixed tool registry rather than a general shell command interface.
- Hardware actions are mapped to explicit command names.
- Backend host configuration is guarded to localhost.
- WebSocket routes validate origin; the HTTP server uses TrustedHostMiddleware.
- ESP32 commands and responses use HMAC-SHA256 signatures and command acknowledgements.
- The ESP32 firmware separates local voice processing from the laptop conversation pipeline.
- The bridge reconnects after transport failures and publishes device state to subscribers.

### Important limitations and follow-up checks

1. **Python 3.12 runtime validation remains outstanding.** The supplied `.venv` was not suitable for reuse and showed Python 3.15 artifacts. The new dependency files are declarations, not a successful clean-room Python 3.12 installation test.
2. **No automated test suite was present in the archive.** The two diagnostic scripts are useful smoke tests, but they are not a regression suite.
3. **Dependencies are not fully locked.** The new requirements files do not pin a complete tested dependency graph. After a successful Python 3.12 installation, create a tested lock/constraints file and record exact versions.
4. **Windows is the practical target.** The source uses Windows window APIs, `os.startfile`, PyAutoGUI, a hard-coded Brave path with Edge fallback, and WinRT media APIs.
5. **Speech fallback is narrower than its description may suggest.** `faster-whisper` is invoked when Groq returns HTTP 429. A missing/invalid Groq key or another HTTP error is not automatically routed to the local fallback.
6. **Kokoro is initialized during backend warm-up.** The dashboard's ordinary spoken reply path currently uses browser `speechSynthesis` (`USE_DANIEL = false`), while `/tts` renders with local Kokoro. Keep the distinction clear when testing voice behavior.
7. **Browser automation has two contexts.** Playwright uses its own persistent profile; other actions can interact with the visible desktop/default browser. Keep the profile local and review screen-action permissions.
8. **Screen vision is a cloud boundary.** Captured screenshots can be submitted to Groq or NVIDIA according to configured providers. Treat screenshots as potentially sensitive.
9. **The ESP32 WebSocket is authenticated, not encrypted.** HMAC protects message integrity/authenticity but does not provide transport confidentiality.
10. **The dashboard has no user login.** Its localhost-only guard is important. Do not expose it to a LAN or the public internet without adding authentication and transport security.
11. **Firmware hardware validation is not established by this packaging audit.** The firmware README says the listed ESP32 core versions were compile-tested but not run on hardware, and identifies the microphone path as new and needing tuning. Run the full hardware test sequence on the target board.
12. **Relay polarity is hardware-dependent.** `RELAY_ON` defaults to HIGH; an active-low relay board needs the correct setting. Confirm OFF state with mains disconnected.
13. **No license was supplied.** Decide on a license before presenting the project as open source.

## 4. Dependency coverage added

`requirements.txt` includes the shared backend stack and references `requirements-esp.txt` for audio, browser, and Windows integration packages. The added main requirements cover:

- FastAPI and Uvicorn.
- python-dotenv.
- httpx and NumPy.
- OpenWakeWord and ONNX Runtime.

`requirements-local-stt.txt` separately declares `faster-whisper`, which is only needed for the optional local STT fallback.

The package list should be installed and tested in a fresh Python 3.12 virtual environment on the target Windows machine. Do not regenerate a dependency freeze from the old bundled Python 3.15 environment.

## 5. Suggested post-release validation

1. Create a fresh Python 3.12 virtual environment and install `requirements.txt`.
2. Run `python setup_env.py` and configure only the services you intend to test.
3. Start the backend and confirm dashboard, status, chat, and voice.
4. Test Groq STT with a valid key; separately test the optional local fallback if installed.
5. Test the Kokoro download and `/tts` endpoint.
6. Test Playwright browser startup and screen vision with explicit permission.
7. Run `check_esp.py` and test the signed handshake.
8. Flash the firmware model partition and test the ESP32 on the actual board with mains disconnected.
9. Test relay polarity, RGB, local voice commands, state synchronization, weather/news, and reconnect behavior.
10. Add automated tests and a Python 3.12 CI workflow after the runtime baseline is stable.

## 6. Packaging verification boundary

This archive was checked for the presence of excluded local state, oversized files, and source-file preservation. The package was not run against live API credentials, flashed to an ESP32, or validated as a complete Python 3.12 deployment. Those are explicit next-step tests, not claims made by this release.
