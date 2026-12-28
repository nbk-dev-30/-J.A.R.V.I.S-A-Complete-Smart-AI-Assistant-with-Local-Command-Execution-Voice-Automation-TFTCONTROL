// JARVIS protocol v1: signed commands over a WebSocket server on port 81.
// v1 commands work as before. Added: "hello" (session + events), weather, news,
// brightness, and a "state" event so the laptop always mirrors the devices.
WebSocketsServer wsLink(81);
Preferences store;
uint64_t lastSequence = 0;

static bool greeted[WEBSOCKETS_SERVER_CLIENT_MAX];   // sent a valid hello: receives events
static bool fresh[WEBSOCKETS_SERVER_CLIENT_MAX];     // proved freshness with a nonce (no NTP needed)
static bool verified[WEBSOCKETS_SERVER_CLIENT_MAX];  // sent at least one valid command
static uint32_t nonce[WEBSOCKETS_SERVER_CLIENT_MAX];
static String lastState;                             // last state sent to the laptop

// HMAC-SHA256 built on mbedtls_md(), which exists in esp32 core 3.x and 4.x
// (core 4.x no longer has mbedtls_md_hmac).
String hmacHex(const String& text) {
  const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  uint8_t key[64] = {0}, pad[64], inner[32], out[32];
  size_t keyLen = strlen(DEVICE_SECRET);
  if (keyLen > 64) mbedtls_md(sha, (const uint8_t*)DEVICE_SECRET, keyLen, key);
  else memcpy(key, DEVICE_SECRET, keyLen);

  uint8_t* buf = (uint8_t*)malloc(64 + max((size_t)text.length(), (size_t)32));
  if (!buf) return String();
  for (int i = 0; i < 64; i++) buf[i] = key[i] ^ 0x36;
  memcpy(buf + 64, text.c_str(), text.length());
  mbedtls_md(sha, buf, 64 + text.length(), inner);
  for (int i = 0; i < 64; i++) pad[i] = key[i] ^ 0x5c;
  memcpy(buf, pad, 64);
  memcpy(buf + 64, inner, 32);
  mbedtls_md(sha, buf, 96, out);
  free(buf);

  char hex[65];
  for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", out[i]);
  return String(hex);
}

bool sameText(const String& a, const String& b) {   // constant time
  if (a.length() != b.length()) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.length(); i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

const char* runCommand(const String& action, JsonObject p, uint8_t client) {
  String state = p["state"] | "";
  if (action == "set_device") {
    String device = p["device"] | "";
    if ((device != "light" && device != "fan") || (state != "ON" && state != "OFF")) return "INVALID_COMMAND";
    bool on = state == "ON";
    bool light = device == "light";
    setDevice(light ? DEV_LIGHT : DEV_FAN, on);
    const Sound& s = light ? (on ? SND_LIGHTS_ON : SND_LIGHTS_OFF) : (on ? SND_FAN_ON : SND_FAN_OFF);
    speakerPlay(s.pcm, s.samples);
    return "SUCCESS";
  }
  if (action == "set_weather") {
    if (!p["temperature"].is<float>() || !p["humidity"].is<float>()) return "INVALID_COMMAND";
    float t = p["temperature"], h = p["humidity"];
    if (t < -60 || t > 60 || h < 0 || h > 100) return "INVALID_COMMAND";
    snprintf(envTemp, sizeof(envTemp), "%.1f C", t);
    snprintf(envHumidity, sizeof(envHumidity), "%.0f %%", h);
    snprintf(envWeather, sizeof(envWeather), "%s", p["condition"] | "UNKNOWN");
    if (!menuOpen && currentScreen == ENVIRONMENT) openScreen(ENVIRONMENT);
    return "SUCCESS";
  }
  if (action == "set_news") {
    JsonArray list = p["headlines"];
    if (list.isNull() || list.size() == 0) return "INVALID_COMMAND";
    for (int i = 0; i < NEWS_COUNT; i++)
      snprintf(headlines[i], sizeof(headlines[i]), "%s", list[i] | "");
    if (!menuOpen && currentScreen == NEWS) drawHeadlines();
    return "SUCCESS";
  }
  if (action == "set_brightness") {
    int percent = p["percent"] | -1;
    if (percent < 0 || percent > 100) return "INVALID_COMMAND";
    applyBrightness(percent);
    return "SUCCESS";
  }
  if (action == "set_rgb") {
    if (state == "OFF") { stopRGB(); return "SUCCESS"; }
    if (state != "ON") return "INVALID_COMMAND";
    rgbBrightness = constrain(p["brightness"] | 180, 0, 255);
    applyColor(p["color"]["r"] | 0, p["color"]["g"] | 120, p["color"]["b"] | 255);
    return "SUCCESS";
  }
  if (action == "set_theme") {
    const char* names[] = {"IRON_MAN", "JARVIS_BLUE", "STARK_WHITE", "ALERT_RED", "RELAXATION", "NIGHT_MODE"};
    const uint8_t c[][4] = {{255,40,0,220}, {0,120,255,200}, {255,255,255,230},
                            {255,0,0,255}, {120,40,255,110}, {255,60,0,40}};
    String theme = p["theme"] | "";
    for (int i = 0; i < 6; i++) if (theme == names[i]) {
      rgbBrightness = c[i][3];
      applyColor(c[i][0], c[i][1], c[i][2]);
      return "SUCCESS";
    }
    return "INVALID_COMMAND";
  }
  if (action == "set_effect") {
    String effect = p["effect"] | "";
    for (int i = 0; i < 12; i++) if (effect == rgbModeNames[i]) {
      startRGBMode((RGBMode)(i + 1));
      return "SUCCESS";
    }
  }
  return "INVALID_COMMAND";
}

static void sendSigned(uint8_t client, JsonDocument& body) {
  JsonDocument reply;
  String text, out;
  serializeJson(body, text);
  reply["v"] = 1;
  reply["body"] = text;
  reply["sig"] = hmacHex(text);
  serializeJson(reply, out);
  wsLink.sendTXT(client, out);
}

static int eventClient() {
  for (int i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) if (greeted[i]) return i;
  return -1;
}

static void sendEvent(uint8_t client, const char* name) {
  JsonDocument e;
  e["type"] = "event";
  e["device_id"] = DEVICE_ID;
  e["event"] = name;
  sendSigned(client, e);
}

static void stateJson(JsonDocument& e) {
  bool solid = !rgbRunning && (rgbR || rgbG || rgbB);
  e["type"] = "event";
  e["device_id"] = DEVICE_ID;
  e["event"] = "state";
  e["light"] = bedroomLight;
  e["fan"] = bedroomFan;
  e["brightness"] = (rgbBrightness * 100 + 127) / 255;
  e["effect"] = rgbRunning ? rgbModeNames[(int)activeRGBMode - 1] : "";
  e["rgb_on"] = rgbRunning || solid;
  e["r"] = !solid ? 0 : rgbManualMode ? (manualR ? 255 : 0) : baseR;
  e["g"] = !solid ? 0 : rgbManualMode ? (manualG ? 255 : 0) : baseG;
  e["b"] = !solid ? 0 : rgbManualMode ? (manualB ? 255 : 0) : baseB;
}

// Touch, voice and network changes all end up here, so nothing needs its own hook.
static void publishState() {
  static uint32_t last = 0;
  int client = eventClient();
  if (client < 0 || millis() - last < 200) return;
  JsonDocument e;
  stateJson(e);
  String now;
  serializeJson(e, now);
  if (now == lastState) return;
  last = millis();
  lastState = now;
  sendSigned(client, e);
}

static void dropClient(uint8_t client) {
  greeted[client] = fresh[client] = verified[client] = false;
  nonce[client] = 0;
}

void handleFrame(uint8_t client, const uint8_t* data, size_t length) {
  if (length > 1500) return;
  JsonDocument frame, cmd;
  if (deserializeJson(frame, data, length)) return;
  String body = frame["body"] | "";
  if (deserializeJson(cmd, body)) return;

  const char* status = "UNAUTHORIZED";
  uint32_t challenge = 0;
  uint64_t sequence = cmd["sequence"].as<uint64_t>();
  String action = cmd["action"] | "";
  bool signedOk = strlen(DEVICE_SECRET) >= 16 && frame["v"] == 1 &&
                  sameText(hmacHex(body), frame["sig"] | "") &&
                  cmd["device_id"] == DEVICE_ID && sequence > lastSequence;

  if (signedOk) {
    time_t now = time(nullptr);
    bool clockSet = now > 1700000000;
    bool onTime = clockSet && llabs((long long)now - cmd["timestamp"].as<long long>()) <= 30;
    if (action == "hello" && nonce[client] && cmd["payload"]["nonce"].as<uint32_t>() == nonce[client])
      fresh[client] = true;

    if (onTime || fresh[client]) {
      lastSequence = sequence;
      store.putULong64("seq", sequence);
      verified[client] = true;
      if (action == "hello") {
        greeted[client] = true;
        lastState = "";                 // send the current state to this client
        status = "SUCCESS";
      } else {
        status = runCommand(action, cmd["payload"], client);
        if (action == "set_device" || action == "set_rgb" || action == "set_theme" || action == "set_effect" || action == "set_brightness")
          refreshDeviceUI();
      }
    } else if (action == "hello") {
      // No usable clock (e.g. router without internet): ask for a nonce round trip.
      lastSequence = sequence;
      nonce[client] = esp_random() | 1;
      challenge = nonce[client];
      status = "CHALLENGE";
    }
  }
  if (!strcmp(status, "UNAUTHORIZED")) Serial.println("Command rejected");

  JsonDocument ack;
  ack["type"] = "acknowledgement";
  ack["device_id"] = DEVICE_ID;
  ack["command_id"] = cmd["command_id"];
  ack["status"] = status;
  if (challenge) ack["nonce"] = challenge;
  sendSigned(client, ack);
}

void jarvisLinkBegin() {
  store.begin("jarvis");
  lastSequence = store.getULong64("seq", 0);
  if (strlen(DEVICE_SECRET) < 16) Serial.println("LINK: set DEVICE_SECRET (16+ chars); all commands are rejected");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTime(0, 0, "pool.ntp.org");
  wsLink.begin();
  wsLink.enableHeartbeat(15000, 3000, 2);      // notice a backend that vanished
  wsLink.onEvent([](uint8_t client, WStype_t type, uint8_t* data, size_t length) {
    if (type == WStype_TEXT) handleFrame(client, data, length);
    else if (type == WStype_CONNECTED || type == WStype_DISCONNECTED) dropClient(client);
  });
}

void jarvisLinkLoop() {
  static bool was = false, hadBackend = false, askedInfo = false;
  static uint32_t lastInfo = 0;
  wifiConnected = WiFi.status() == WL_CONNECTED;
  if (wifiConnected != was) {
    was = wifiConnected;
    if (wifiConnected) { Serial.print("ESP32 IP: "); Serial.println(WiFi.localIP()); }
    refreshStatusUI();
  }
  wsLink.loop();

  bool online = false;
  for (int i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) online |= verified[i];
  if (online != hadBackend) {
    hadBackend = backendConnected = online;
    speakerPlay(online ? SND_NET_UP.pcm : SND_NET_DOWN.pcm, online ? SND_NET_UP.samples : SND_NET_DOWN.samples);
    refreshStatusUI();
  }

  int client = eventClient();
  if (client < 0) askedInfo = false;
  else if (!askedInfo || millis() - lastInfo >= INFO_REFRESH_MS) {
    askedInfo = true;
    lastInfo = millis();
    sendEvent(client, "request_info");
  }
  publishState();
}
