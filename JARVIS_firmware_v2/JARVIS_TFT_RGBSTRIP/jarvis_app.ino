// Glue between the existing TFT/RGB code, the protocol link and the new modules.
// Everything here runs in loop(), so the TFT, relays and RGB have a single owner.

static uint8_t baseR = 0, baseG = 120, baseB = 255;   // last solid colour
static bool voiceReady = false;

static void play(const Sound& s) { speakerPlay(s.pcm, s.samples); }

void refreshDeviceUI() {
  if (!menuOpen && (currentScreen == SMART_HOME || currentScreen == RGB_CONTROL)) openScreen(currentScreen);
}

void setDevice(Device d, bool on) {
  relayWrite(d, on);
  (d == DEV_LIGHT ? bedroomLight : bedroomFan) = on;
}

void applyColor(int r, int g, int b) {
  rgbRunning = rgbManualMode = false;
  baseR = constrain(r, 0, 255); baseG = constrain(g, 0, 255); baseB = constrain(b, 0, 255);
  setRGB(baseR, baseG, baseB);
}

void applyBrightness(int percent) {
  rgbBrightness = percent * 255 / 100;
  if (rgbManualMode) updateManualRGB();
  else if (!rgbRunning) setRGB(baseR, baseG, baseB);   // effects pick it up by themselves
}

const char* aiStatusText() {
  return aiState == LISTENING ? "LISTENING" : aiState == PROCESSING ? "PROCESSING"
       : aiState == SPEAKING ? "SPEAKING" : "STANDBY";
}

// Redraws only the status box of the existing AI screen.
void setAIState(AIState s) {
  if (aiState == s) return;
  aiState = s;
  if (currentScreen != AI || menuOpen) return;
  Palette p = getPalette();
  tft.fillRect(66, 175, 188, 28, p.bg);
  tft.setTextColor(p.accent, p.bg);
  tft.drawCentreString(aiStatusText(), 160, 183, 2);
}

// Repaints only the status cards when connectivity changes.
void refreshStatusUI() {
  if (menuOpen) return;
  if (currentScreen == HOME) {
    drawCard(12, 164, 140, 42, "BACKEND", backendConnected ? "ONLINE" : "OFFLINE");
    drawCard(168, 164, 140, 42, "CONNECTIVITY", wifiConnected ? "CONNECTED" : "OFFLINE");
  } else if (currentScreen == SYSTEM) {
    drawCard(166, 65, 142, 55, "BACKEND", backendConnected ? "ONLINE" : "OFFLINE");
  }
}

static void runVoiceCommand(int c) {
  switch (c) {
    case CMD_LIGHT_ON:   setDevice(DEV_LIGHT, true);  play(SND_LIGHTS_ON);  break;
    case CMD_LIGHT_OFF:  setDevice(DEV_LIGHT, false); play(SND_LIGHTS_OFF); break;
    case CMD_FAN_ON:     setDevice(DEV_FAN, true);    play(SND_FAN_ON);     break;
    case CMD_FAN_OFF:    setDevice(DEV_FAN, false);   play(SND_FAN_OFF);    break;
    case CMD_RGB_RED:    applyColor(255, 0, 0);       play(SND_COLOR);      break;
    case CMD_RGB_GREEN:  applyColor(0, 255, 0);       play(SND_COLOR);      break;
    case CMD_RGB_BLUE:   applyColor(0, 0, 255);       play(SND_COLOR);      break;
    case CMD_RGB_WHITE:  applyColor(255, 255, 255);   play(SND_COLOR);      break;
    case CMD_RGB_PURPLE: applyColor(150, 0, 255);     play(SND_COLOR);      break;
    case CMD_RGB_WARM:   applyColor(255, 120, 25);    play(SND_COLOR);      break;
    case CMD_RGB_OFF:    stopRGB();                   speakerBeep();        break;
    case CMD_BRIGHT_25:  applyBrightness(25);         speakerBeep();        break;
    case CMD_BRIGHT_50:  applyBrightness(50);         speakerBeep();        break;
    case CMD_BRIGHT_75:  applyBrightness(75);         speakerBeep();        break;
    case CMD_BRIGHT_100: applyBrightness(100);        speakerBeep();        break;
  }
  refreshDeviceUI();
}

void appBegin() {
  voiceReady = voiceBegin();
  Serial.println(voiceReady ? "VOICE: ready, say \"Jarvis\"" : "VOICE: disabled");
}

void appLoop() {
  VoiceEvent ev;
  while (voiceReady && voicePoll(ev)) {
    switch (ev.type) {
      case VE_WAKE:    setAIState(LISTENING); speakerBeep(); break;
      case VE_COMMAND: setAIState(SPEAKING); runVoiceCommand(ev.command); break;
      case VE_TIMEOUT: setAIState(STANDBY); break;    // not a local command: ignore quietly
    }
  }
  if (aiState == SPEAKING && speakerIdle()) setAIState(STANDBY);
}
