/*
============================================================
                  J.A.R.V.I.S. TFT V3.3
============================================================

Controller : ESP32-S3-WROOM-N16R8
Display    : 2.8 inch TFT, 320 x 240
Library    : TFT_eSPI
RGB Driver : IRLZ44N x 3
LED Strip  : 12V Analog RGB 5050

FEATURES
--------
1. Cinematic boot animation
2. AI reactor breathing animation
3. Navigation menu
4. Smart Home circular controls
5. RGB lighting - 12 effects
6. Individual RGB channel control
7. Adjustable RGB brightness
8. Environment dashboard
9. News dashboard
10. System information
11. Three TFT themes

============================================================
*/

// ============================================================
// 1. LIBRARIES
// ============================================================

#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <math.h>
#include <WiFi.h>
#include <WebSocketsServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <mbedtls/md.h>
#include <time.h>
#include "secrets.h"
#include "src/config.h"
#include "src/devices/relays.h"
#include "src/audio/speaker.h"
#include "src/audio/audio_assets.h"
#include "src/voice/voice.h"

TFT_eSPI tft = TFT_eSPI();


// ============================================================
// 2. SCREEN CONFIGURATION
// ============================================================

#define TFT_SCK       12
#define TFT_MISO      13
#define TFT_MOSI      11

#define SCREEN_W      320
#define SCREEN_H      240

#define HEADER_H      34


// ============================================================
// 3. TOUCH CALIBRATION
// ============================================================

uint16_t touchCal[5] = {
  440, 3266, 497, 3095, 1
};


// ============================================================
// 4. SCREEN ENUMERATION
// ============================================================

enum Screen {

  HOME,
  AI,
  SMART_HOME,
  RGB_CONTROL,
  ENVIRONMENT,
  NEWS,
  SYSTEM,
  SETTINGS

};


enum Theme {

  ARC,
  TACTICAL,
  MINIMAL

};


enum AIState {

  STANDBY,
  LISTENING,
  PROCESSING,
  SPEAKING

};


// ============================================================
// 5. RGB MODE ENUMERATION
// ============================================================

enum RGBMode {

  RGB_OFF = 0,

  PRIMARY_COLORS,
  RAINBOW_CYCLE,
  SMOOTH_FADE,
  RAPID_SWITCH,
  RANDOM_COLORS,
  POLICE_MODE,
  JARVIS_BREATHING,
  STROBE_MODE,
  CYBER_MODE,
  WARM_MODE,
  WHITE_PULSE,
  PARTY_MODE

};


// ============================================================
// 6. GLOBAL VARIABLES
// ============================================================

Screen currentScreen = HOME;

Theme currentTheme = ARC;

AIState aiState = STANDBY;


// Navigation

bool menuOpen = false;

bool previousTouch = false;

uint16_t touchX = 0;
uint16_t touchY = 0;

uint32_t lastTouchTime = 0;

const uint16_t TOUCH_DEBOUNCE = 180;


// Backend placeholders

bool backendConnected = false;
bool wifiConnected = false;


// Smart Home states

bool bedroomLight = false;
bool bedroomFan = false;


// Animation variables

uint32_t lastAnimation = 0;

uint16_t animationPhase = 0;


// News variables

uint32_t lastNewsScroll = 0;

uint8_t newsOffset = 0;


// RGB page

uint8_t rgbPage = 0;


// ============================================================
// 7. TFT COLOUR PALETTE
// ============================================================

struct Palette {

  uint16_t bg;
  uint16_t panel;
  uint16_t accent;
  uint16_t secondary;
  uint16_t text;
  uint16_t muted;

};


// ============================================================
// 8. RGB GLOBAL CONFIGURATION
// ============================================================

#define RED_PIN       4
#define GREEN_PIN     5
#define BLUE_PIN      6

#define PWM_FREQ      5000
#define PWM_RES       8

// Maximum output brightness limit
#define MAX_BRIGHTNESS 100


RGBMode activeRGBMode = RGB_OFF;

bool rgbRunning = false;
bool rgbManualMode = false;

uint8_t rgbBrightness = 100;

uint8_t rgbR = 0;
uint8_t rgbG = 0;
uint8_t rgbB = 0;


// Individual channel states

bool manualR = false;
bool manualG = false;
bool manualB = false;


// RGB animation engine

uint16_t rgbStep = 0;

uint8_t rgbPhase = 0;

uint32_t rgbLastUpdate = 0;


// RGB effect names

const char* rgbModeNames[12] = {

  "PRIMARY",
  "RAINBOW",
  "SMOOTH FADE",
  "RAPID",
  "RANDOM",
  "POLICE",
  "JARVIS",
  "STROBE",
  "CYBER",
  "WARM",
  "WHITE PULSE",
  "PARTY"

};


// ============================================================
// 9. PALETTE FUNCTION
// ============================================================

Palette getPalette() {

  switch (currentTheme) {

    case TACTICAL:

      return {

        TFT_BLACK,
        0x10A2,
        TFT_GREEN,
        0xAFE5,
        TFT_GREEN,
        0x7BEF

      };


    case MINIMAL:

      return {

        0x1082,
        0x2124,
        0x07FF,
        TFT_WHITE,
        TFT_WHITE,
        0x9CF3

      };


    default:

      return {

        0x0008,
        0x0864,
        0x07FF,
        0x03EF,
        TFT_WHITE,
        0x7DDF

      };

  }

}


// ============================================================
// 10. NEWS PLACEHOLDERS
// ============================================================

// Placeholders until the backend sends real headlines
char headlines[5][48] = {

  "JARVIS backend integration pending",

  "Latest technology headlines",

  "AI developments and innovations",

  "Robotics and engineering updates",

  "ESP32 system operational"

};

const uint8_t NEWS_COUNT = 5;

// Weather, filled in by the backend
char envTemp[12] = "--.- C";
char envHumidity[10] = "-- %";
char envWeather[32] = "AWAITING API";


// ============================================================
// 11. FUNCTION PROTOTYPES
// ============================================================

// Core

void bootSequence();

void drawHeader();

void openScreen(Screen screen);

void handleTouch();

void drawBackButton();


// Home

void drawHome();


// Navigation

void drawNavigationMenu();

void handleMenuTouch(uint16_t x, uint16_t y);


// AI

void drawAI();

void animateAI(uint32_t now);


// Smart Home

void drawSmartHome();

void drawCircularDevice(
  int x,
  int y,
  int radius,
  const char* label,
  bool state
);


// RGB

void initRGB();

void setRGB(int r, int g, int b);

void stopRGB();

void startRGBMode(RGBMode mode);

void updateRGB(uint32_t now);

void hsvToRGB(
  int hue,
  int &r,
  int &g,
  int &b
);

void drawRGBControl();

void handleRGBTouch(
  uint16_t x,
  uint16_t y
);

void updateManualRGB();


// Other screens

void drawEnvironment();

void drawNews();

void animateNews(uint32_t now);

void drawSystem();

void drawSettings();


// Generic UI

void drawCard(
  int x,
  int y,
  int w,
  int h,
  const char* heading,
  const char* value
);

void drawButton(
  int x,
  int y,
  int w,
  int h,
  const char* label,
  bool pressed
);


// ============================================================
// 12. SETUP
// ============================================================

void setup() {

  relaysBegin();   // first, so the relays are never left floating

  Serial.begin(115200);

  delay(150);

  // SPI initialization

  SPI.begin(
    TFT_SCK,
    TFT_MISO,
    TFT_MOSI
  );


  // TFT initialization

  tft.init();

  tft.setRotation(1);

  tft.setTouch(touchCal);


  // RGB initialization

  initRGB();


  // Random seed

  randomSeed(esp_random());


  // Boot

  if (speakerBegin()) speakerPlay(SND_BOOT.pcm, SND_BOOT.samples);

  tft.fillScreen(TFT_BLACK);

  bootSequence();

  openScreen(HOME);

  jarvisLinkBegin();

  appBegin();


  Serial.println();
  Serial.println("================================");
  Serial.println("       JARVIS TFT V3.3");
  Serial.println("================================");

}


// ============================================================
// 13. MAIN LOOP
// ============================================================

void loop() {

  uint32_t now = millis();


  // Touchscreen

  handleTouch();


  // AI animation

  animateAI(now);


  // News animation

  if (currentScreen == NEWS) {

    animateNews(now);

  }


  // RGB animation engine

  updateRGB(now);


  // Network and voice

  jarvisLinkLoop();

  appLoop();


  delay(5);

}


// ============================================================
// 14. RGB INITIALIZATION
// ============================================================

void initRGB() {

  ledcAttach(
    RED_PIN,
    PWM_FREQ,
    PWM_RES
  );

  ledcAttach(
    GREEN_PIN,
    PWM_FREQ,
    PWM_RES
  );

  ledcAttach(
    BLUE_PIN,
    PWM_FREQ,
    PWM_RES
  );


  setRGB(0, 0, 0);


  Serial.println("RGB LIGHTING INITIALIZED");

}


// ============================================================
// 15. RGB OUTPUT
// ============================================================

void setRGB(int r, int g, int b) {

  r = constrain(r, 0, 255);

  g = constrain(g, 0, 255);

  b = constrain(b, 0, 255);


  // Apply user brightness

  r = (r * rgbBrightness) / 255;

  g = (g * rgbBrightness) / 255;

  b = (b * rgbBrightness) / 255;


  // Apply hardware brightness limit

  r = (r * MAX_BRIGHTNESS) / 255;

  g = (g * MAX_BRIGHTNESS) / 255;

  b = (b * MAX_BRIGHTNESS) / 255;


  rgbR = r;
  rgbG = g;
  rgbB = b;


  ledcWrite(RED_PIN, r);

  ledcWrite(GREEN_PIN, g);

  ledcWrite(BLUE_PIN, b);

}


// ============================================================
// 16. RGB STOP
// ============================================================

void stopRGB() {

  rgbRunning = false;

  rgbManualMode = false;

  activeRGBMode = RGB_OFF;

  manualR = false;
  manualG = false;
  manualB = false;

  setRGB(0, 0, 0);

}


// ============================================================
// 17. RGB MODE START
// ============================================================

void startRGBMode(RGBMode mode) {

  activeRGBMode = mode;

  rgbRunning = true;

  rgbManualMode = false;

  rgbStep = 0;

  rgbPhase = 0;

  rgbLastUpdate = 0;

  Serial.printf(
    "RGB MODE: %d\n",
    mode
  );

}


// ============================================================
// 18. HSV TO RGB
// ============================================================

void hsvToRGB(
  int hue,
  int &r,
  int &g,
  int &b
) {

  hue = constrain(hue, 0, 359);

  float h = hue / 60.0;

  int sector = (int)h;

  float f = h - sector;

  int q = 255 * (1 - f);

  int t = 255 * f;


  switch (sector) {

    case 0:

      r = 255;
      g = t;
      b = 0;

      break;


    case 1:

      r = q;
      g = 255;
      b = 0;

      break;


    case 2:

      r = 0;
      g = 255;
      b = t;

      break;


    case 3:

      r = 0;
      g = q;
      b = 255;

      break;


    case 4:

      r = t;
      g = 0;
      b = 255;

      break;


    default:

      r = 255;
      g = 0;
      b = q;

      break;

  }

}


// ============================================================
// 19. RGB ANIMATION ENGINE
// ============================================================

void updateRGB(uint32_t now) {

  if (!rgbRunning) return;


  // Determine update interval

  uint16_t interval = 100;


  switch (activeRGBMode) {

    case PRIMARY_COLORS:
    case WARM_MODE:

      interval = 500;

      break;


    case RAINBOW_CYCLE:

    case SMOOTH_FADE:

    case JARVIS_BREATHING:

    case CYBER_MODE:

    case WHITE_PULSE:

      interval = 15;

      break;


    case RAPID_SWITCH:
    case PARTY_MODE:

      interval = 100;

      break;


    case RANDOM_COLORS:

      interval = 250;

      break;


    case POLICE_MODE:

      interval = 150;

      break;


    case STROBE_MODE:

      interval = 80;

      break;


    default:

      return;

  }


  if (now - rgbLastUpdate < interval) return;

  rgbLastUpdate = now;


  int r = 0;
  int g = 0;
  int b = 0;


  // --------------------------------------------------------
  // MODE 1: PRIMARY COLOURS
  // --------------------------------------------------------

  if (activeRGBMode == PRIMARY_COLORS) {

    const uint8_t colors[7][3] = {

      {255, 0, 0},
      {0, 255, 0},
      {0, 0, 255},
      {255, 255, 0},
      {0, 255, 255},
      {255, 0, 255},
      {255, 255, 255}

    };

    r = colors[rgbStep % 7][0];

    g = colors[rgbStep % 7][1];

    b = colors[rgbStep % 7][2];

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 2: RAINBOW CYCLE
  // --------------------------------------------------------

  else if (activeRGBMode == RAINBOW_CYCLE) {

    hsvToRGB(
      rgbStep % 360,
      r, g, b
    );

    rgbStep += 3;

    if (rgbStep >= 360) rgbStep = 0;

  }


  // --------------------------------------------------------
  // MODE 3: SMOOTH FADE
  // --------------------------------------------------------

  else if (activeRGBMode == SMOOTH_FADE) {

    const uint8_t colors[8][3] = {

      {255, 0, 0},
      {255, 80, 0},
      {255, 255, 0},
      {0, 255, 0},
      {0, 255, 255},
      {0, 0, 255},
      {150, 0, 255},
      {255, 0, 255}

    };

    int c = (rgbStep / 101) % 8;

    int next = (c + 1) % 8;

    int f = rgbStep % 101;


    r = map(
      f, 0, 100,
      colors[c][0],
      colors[next][0]
    );


    g = map(
      f, 0, 100,
      colors[c][1],
      colors[next][1]
    );


    b = map(
      f, 0, 100,
      colors[c][2],
      colors[next][2]
    );


    rgbStep++;

    if (rgbStep >= 808) rgbStep = 0;

  }


  // --------------------------------------------------------
  // MODE 4: RAPID SWITCH
  // --------------------------------------------------------

  else if (activeRGBMode == RAPID_SWITCH) {

    const uint8_t colors[6][3] = {

      {255, 0, 0},
      {0, 255, 0},
      {0, 0, 255},
      {255, 255, 255},
      {255, 0, 255},
      {0, 255, 255}

    };

    r = colors[rgbStep % 6][0];

    g = colors[rgbStep % 6][1];

    b = colors[rgbStep % 6][2];

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 5: RANDOM COLOURS
  // --------------------------------------------------------

  else if (activeRGBMode == RANDOM_COLORS) {

    r = random(256);

    g = random(256);

    b = random(256);

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 6: POLICE
  // --------------------------------------------------------

  else if (activeRGBMode == POLICE_MODE) {

    const uint8_t colors[5][3] = {

      {255, 0, 0},
      {0, 0, 255},
      {255, 0, 0},
      {0, 0, 255},
      {0, 0, 0}

    };

    r = colors[rgbStep % 5][0];

    g = colors[rgbStep % 5][1];

    b = colors[rgbStep % 5][2];

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 7: JARVIS BREATHING
  // --------------------------------------------------------

  else if (activeRGBMode == JARVIS_BREATHING) {

    r = 0;

    g = rgbStep / 2;

    b = rgbStep;


    if (rgbPhase == 0) {

      rgbStep += 5;

      if (rgbStep >= 255) {

        rgbStep = 255;

        rgbPhase = 1;

      }

    }

    else {

      if (rgbStep <= 5) {

        rgbStep = 0;

        rgbPhase = 0;

      }

      else {

        rgbStep -= 5;

      }

    }

  }


  // --------------------------------------------------------
  // MODE 8: RGB STROBE
  // --------------------------------------------------------

  else if (activeRGBMode == STROBE_MODE) {

    const uint8_t colors[4][3] = {

      {255, 0, 0},
      {0, 255, 0},
      {0, 0, 255},
      {0, 0, 0}

    };

    r = colors[rgbStep % 4][0];

    g = colors[rgbStep % 4][1];

    b = colors[rgbStep % 4][2];

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 9: CYBER
  // --------------------------------------------------------

  else if (activeRGBMode == CYBER_MODE) {

    if (rgbPhase == 0) {

      r = rgbStep;

      g = 0;

      b = 255;

    }

    else {

      r = 0;

      g = rgbStep;

      b = 255;

    }


    if (rgbStep >= 255) {

      rgbStep = 0;

      rgbPhase = !rgbPhase;

    }

    else {

      rgbStep += 5;

    }

  }


  // --------------------------------------------------------
  // MODE 10: WARM AMBIENT
  // --------------------------------------------------------

  else if (activeRGBMode == WARM_MODE) {

    r = 255;

    g = 120;

    b = 25;

    rgbStep++;

  }


  // --------------------------------------------------------
  // MODE 11: WHITE PULSE
  // --------------------------------------------------------

  else if (activeRGBMode == WHITE_PULSE) {

    r = rgbStep;

    g = rgbStep;

    b = rgbStep;


    if (rgbPhase == 0) {

      rgbStep += 5;

      if (rgbStep >= 255) {

        rgbStep = 255;

        rgbPhase = 1;

      }

    }

    else {

      if (rgbStep <= 5) {

        rgbStep = 0;

        rgbPhase = 0;

      }

      else {

        rgbStep -= 5;

      }

    }

  }


  // --------------------------------------------------------
  // MODE 12: PARTY
  // --------------------------------------------------------

  else if (activeRGBMode == PARTY_MODE) {

    const uint8_t colors[6][3] = {

      {255, 0, 100},
      {0, 255, 100},
      {100, 0, 255},
      {255, 255, 0},
      {0, 255, 255},
      {255, 0, 255}

    };

    r = colors[rgbStep % 6][0];

    g = colors[rgbStep % 6][1];

    b = colors[rgbStep % 6][2];

    rgbStep++;

  }


  setRGB(r, g, b);

}


// ============================================================
// 20. BOOT SEQUENCE
// ============================================================

void bootSequence() {

  Palette p = getPalette();

  tft.fillScreen(p.bg);


  // Reactor expansion

  for (int r = 5; r <= 48; r += 3) {

    tft.drawCircle(
      160, 95,
      r,
      p.accent
    );

    delay(18);

  }


  tft.fillCircle(
    160, 95,
    23,
    p.panel
  );


  tft.drawCircle(
    160, 95,
    30,
    p.accent
  );


  tft.setTextColor(
    p.accent,
    p.bg
  );


  tft.drawCentreString(
    "J.A.R.V.I.S.",
    160, 157, 4
  );


  const char* messages[] = {

    "INITIALIZING CORE",
    "DISPLAY INITIALIZED",
    "TOUCH INTERFACE READY",
    "BACKEND CONNECTION PENDING",
    "SYSTEM READY"

  };


  for (int i = 0; i < 5; i++) {

    tft.fillRect(
      30, 205,
      260, 18,
      p.bg
    );

    tft.setTextColor(
      p.text,
      p.bg
    );

    tft.drawCentreString(
      messages[i],
      160, 205, 1
    );

    delay(400);

  }


  // Progress bar

  tft.drawRoundRect(
    50, 188,
    220, 9,
    4,
    p.accent
  );


  for (int i = 0; i <= 214; i += 4) {

    tft.fillRect(
      53, 191,
      i, 3,
      p.accent
    );

    delay(15);

  }


  delay(300);

}


// ============================================================
// 21. HEADER
// ============================================================

void drawHeader() {

  Palette p = getPalette();

  tft.fillRect(
    0, 0,
    SCREEN_W,
    HEADER_H,
    p.panel
  );


  tft.setTextColor(
    p.accent,
    p.panel
  );


  tft.drawString(
    "J.A.R.V.I.S.",
    10, 10, 2
  );


  tft.setTextColor(
    p.muted,
    p.panel
  );


  tft.drawRightString(
    "SYSTEM ONLINE",
    310, 12, 1
  );


  tft.drawFastHLine(
    0, 33,
    SCREEN_W,
    p.accent
  );

}


// ============================================================
// 22. GENERIC CARD
// ============================================================

void drawCard(
  int x,
  int y,
  int w,
  int h,
  const char* heading,
  const char* value
) {

  Palette p = getPalette();

  tft.fillRoundRect(
    x, y, w, h,
    6,
    p.panel
  );


  tft.drawRoundRect(
    x, y, w, h,
    6,
    p.accent
  );


  tft.setTextColor(
    p.muted,
    p.panel
  );


  tft.drawCentreString(
    heading,
    x + w / 2,
    y + 5,
    1
  );


  tft.setTextColor(
    p.text,
    p.panel
  );


  tft.drawCentreString(
    value,
    x + w / 2,
    y + 19,
    2
  );

}


// ============================================================
// 23. GENERIC BUTTON
// ============================================================

void drawButton(
  int x,
  int y,
  int w,
  int h,
  const char* label,
  bool pressed
) {

  Palette p = getPalette();

  uint16_t bg = pressed ? p.accent : p.panel;

  uint16_t fg = pressed ? p.bg : p.accent;


  tft.fillRoundRect(
    x, y, w, h,
    6,
    bg
  );


  tft.drawRoundRect(
    x, y, w, h,
    6,
    p.accent
  );


  tft.setTextColor(
    fg,
    bg
  );


  tft.drawCentreString(
    label,
    x + w / 2,
    y + (h - 8) / 2,
    1
  );

}


// ============================================================
// 24. BACK TO MENU BUTTON
// ============================================================

void drawBackButton() {

  drawButton(
    85, 207,
    150, 27,
    "< BACK TO MENU",
    false
  );

}


// ============================================================
// 25. HOME SCREEN
// ============================================================

void drawHome() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  // Reactor

  tft.drawCircle(
    160, 91,
    37,
    p.accent
  );

  tft.drawCircle(
    160, 91,
    27,
    p.secondary
  );

  tft.fillCircle(
    160, 91,
    12,
    p.accent
  );


  tft.setTextColor(
    p.text,
    p.bg
  );


  tft.drawCentreString(
    "SYSTEM STANDBY",
    160, 139, 2
  );


  drawCard(
    12, 164,
    140, 42,
    "BACKEND",
    backendConnected ? "ONLINE" : "OFFLINE"
  );


  drawCard(
    168, 164,
    140, 42,
    "CONNECTIVITY",
    wifiConnected ? "CONNECTED" : "OFFLINE"
  );


  drawButton(
    105, 211,
    110, 25,
    "MENU",
    false
  );

}


// ============================================================
// 26. NAVIGATION MENU
// ============================================================

const char* menuLabels[6] = {

  "AI",
  "SMART HOME",
  "ENVIRONMENT",
  "NEWS",
  "SYSTEM",
  "SETTINGS"

};


void drawNavigationMenu() {

  Palette p = getPalette();


  // CRITICAL GLITCH FIX

  menuOpen = true;

  currentScreen = HOME;


  // Full-screen redraw removes old animation pixels

  tft.fillScreen(p.bg);

  drawHeader();


  tft.setTextColor(
    p.text,
    p.bg
  );


  tft.drawCentreString(
    "SYSTEM NAVIGATION",
    160, 43, 2
  );


  for (int i = 0; i < 6; i++) {

    int col = i % 2;

    int row = i / 2;

    int x = 12 + col * 154;

    int y = 72 + row * 43;


    drawButton(
      x, y,
      142, 35,
      menuLabels[i],
      false
    );

  }


  drawButton(
    12, 204,
    296, 28,
    "HOME",
    false
  );

}


// ============================================================
// 27. AI SCREEN
// ============================================================

void drawAI() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  tft.setTextColor(
    p.text,
    p.bg
  );


  tft.drawCentreString(
    "VOICE ASSISTANT",
    160, 43, 2
  );


  // Reactor

  tft.drawCircle(
    160, 105,
    45,
    p.accent
  );

  tft.drawCircle(
    160, 105,
    35,
    p.secondary
  );


  tft.setTextColor(
    p.accent,
    p.bg
  );


  tft.drawCentreString(
    "J.A.R.V.I.S.",
    160, 99, 2
  );


  // Status

  tft.drawRoundRect(
    65, 174,
    190, 30,
    6,
    p.accent
  );


  tft.setTextColor(
    p.accent,
    p.bg
  );


  const char* status = aiStatusText();


  tft.drawCentreString(
    status,
    160, 183, 2
  );


  drawBackButton();

}


// ============================================================
// 28. AI BREATHING ANIMATION
// ============================================================

void animateAI(uint32_t now) {

  // Prevent animation on other screens

  if (
    currentScreen != AI ||
    menuOpen
  ) return;


  if (now - lastAnimation < 45) return;

  lastAnimation = now;


  Palette p = getPalette();

  animationPhase += 3;


  float wave = sin(
    animationPhase * 0.01745
  );


  int radius = 39 + (int)(wave * 6);


  // Clear reactor area only

  tft.fillRect(
    100, 60,
    120, 107,
    p.bg
  );


  tft.drawCircle(
    160, 105,
    radius,
    p.accent
  );


  tft.drawCircle(
    160, 105,
    radius - 8,
    p.secondary
  );


  tft.drawCircle(
    160, 105,
    19,
    p.accent
  );


  tft.fillCircle(
    160, 105,
    9,
    p.accent
  );


  // Restore centred logo

  tft.setTextColor(
    p.text,
    p.bg
  );


  tft.drawCentreString(
    "J.A.R.V.I.S.",
    160, 99, 2
  );

}


// ============================================================
// 29. CIRCULAR DEVICE CONTROL
// ============================================================

void drawCircularDevice(
  int x,
  int y,
  int radius,
  const char* label,
  bool state
) {

  Palette p = getPalette();


  uint16_t activeColor = state ?
    p.accent : p.muted;


  uint16_t innerColor = state ?
    p.panel : p.bg;


  // Outer ring

  tft.drawCircle(
    x, y,
    radius,
    activeColor
  );


  tft.drawCircle(
    x, y,
    radius - 4,
    activeColor
  );


  // Filled centre

  tft.fillCircle(
    x, y,
    radius - 7,
    innerColor
  );


  // Inner ring

  tft.drawCircle(
    x, y,
    radius - 12,
    activeColor
  );


  // Device label

  tft.setTextColor(
    activeColor,
    innerColor
  );


  tft.drawCentreString(
    label,
    x, y - 10, 2
  );


  // Status

  tft.drawCentreString(
    state ? "ON" : "OFF",
    x, y + 12, 2
  );

}


// ============================================================
// 30. SMART HOME SCREEN
// ============================================================

void drawSmartHome() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  tft.setTextColor(
    p.accent,
    p.bg
  );


  tft.drawCentreString(
    "SMART HOME",
    160, 42, 2
  );


  // Main bedroom light control

  drawCircularDevice(
    100, 119,
    57,
    "LIGHT",
    bedroomLight
  );


  // Secondary fan control

  drawCircularDevice(
    232, 119,
    42,
    "FAN",
    bedroomFan
  );


  // RGB control entry

  drawButton(
    65, 178,
    190, 26,
    "RGB LIGHTING",
    false
  );


  drawBackButton();

}


// ============================================================
// 31. RGB CONTROL SCREEN
// ============================================================

void drawRGBControl() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  tft.setTextColor(
    p.accent,
    p.bg
  );


  tft.drawCentreString(
    "RGB LIGHTING",
    160, 40, 2
  );


  // --------------------------------------------------------
  // PAGE 1: EFFECTS
  // --------------------------------------------------------

  if (rgbPage == 0) {

    for (int i = 0; i < 12; i++) {

      int col = i % 3;

      int row = i / 3;

      int x = 7 + col * 105;

      int y = 65 + row * 33;


      bool selected =
        rgbRunning &&
        activeRGBMode == (RGBMode)(i + 1);


      drawButton(
        x, y,
        99, 27,
        rgbModeNames[i],
        selected
      );

    }


    drawButton(
      7, 200,
      96, 27,
      "MANUAL RGB",
      false
    );


    drawButton(
      112, 200,
      96, 27,
      rgbRunning ? "STOP" : "OFF",
      false
    );


    drawButton(
      217, 200,
      96, 27,
      "BACK",
      false
    );

  }


  // --------------------------------------------------------
  // PAGE 2: MANUAL RGB
  // --------------------------------------------------------

  else {

    tft.setTextColor(
      p.text,
      p.bg
    );


    tft.drawCentreString(
      "INDIVIDUAL CHANNELS",
      160, 62, 2
    );


    drawButton(
      12, 92,
      92, 43,
      "RED",
      manualR
    );


    drawButton(
      114, 92,
      92, 43,
      "GREEN",
      manualG
    );


    drawButton(
      216, 92,
      92, 43,
      "BLUE",
      manualB
    );


    tft.setTextColor(
      p.text,
      p.bg
    );


    tft.drawCentreString(
      "BRIGHTNESS",
      160, 153, 1
    );


    drawButton(
      25, 169,
      50, 28,
      "-",
      false
    );


    char brightnessText[12];

    sprintf(
      brightnessText,
      "%d%%",
      (rgbBrightness * 100) / 255
    );


    drawButton(
      90, 169,
      140, 28,
      brightnessText,
      false
    );


    drawButton(
      245, 169,
      50, 28,
      "+",
      false
    );


    drawButton(
      85, 207,
      150, 27,
      "< BACK TO MENU",
      false
    );

  }

}


// ============================================================
// 32. MANUAL RGB OUTPUT
// ============================================================

void updateManualRGB() {

  if (!rgbManualMode) return;


  setRGB(
    manualR ? 255 : 0,
    manualG ? 255 : 0,
    manualB ? 255 : 0
  );

}


// ============================================================
// 33. RGB TOUCH HANDLER
// ============================================================

void handleRGBTouch(
  uint16_t x,
  uint16_t y
) {


  // ========================================================
  // EFFECTS PAGE
  // ========================================================

  if (rgbPage == 0) {


    // MANUAL RGB

    if (
      x >= 7 && x <= 103 &&
      y >= 200 && y <= 227
    ) {

      rgbPage = 1;

      rgbRunning = false;

      rgbManualMode = true;


      // Preserve currently selected manual channels

      updateManualRGB();

      drawRGBControl();

      return;

    }


    // STOP / OFF

    if (
      x >= 112 && x <= 208 &&
      y >= 200 && y <= 227
    ) {

      stopRGB();

      drawRGBControl();

      return;

    }


    // BACK TO SMART HOME

    if (
      x >= 217 && x <= 313 &&
      y >= 200 && y <= 227
    ) {

      openScreen(SMART_HOME);

      return;

    }


    // MODE BUTTONS

    if (
      y >= 65 && y <= 191 &&
      x >= 7 && x <= 313
    ) {

      int col = (x - 7) / 105;

      int row = (y - 65) / 33;


      if (
        col < 0 || col > 2 ||
        row < 0 || row > 3
      ) return;


      int index = row * 3 + col;


      if (index >= 0 && index < 12) {

        startRGBMode(
          (RGBMode)(index + 1)
        );

        drawRGBControl();

      }

    }

  }


  // ========================================================
  // MANUAL RGB PAGE
  // ========================================================

  else {


    // BACK TO MENU

    if (
      x >= 85 && x <= 235 &&
      y >= 207 && y <= 234
    ) {

      rgbPage = 0;

      openScreen(HOME);

      drawNavigationMenu();

      return;

    }


    // RED CHANNEL

    if (
      x >= 12 && x <= 104 &&
      y >= 92 && y <= 135
    ) {

      rgbRunning = false;

      rgbManualMode = true;

      manualR = !manualR;

      updateManualRGB();

      drawRGBControl();

      return;

    }


    // GREEN CHANNEL

    if (
      x >= 114 && x <= 206 &&
      y >= 92 && y <= 135
    ) {

      rgbRunning = false;

      rgbManualMode = true;

      manualG = !manualG;

      updateManualRGB();

      drawRGBControl();

      return;

    }


    // BLUE CHANNEL

    if (
      x >= 216 && x <= 308 &&
      y >= 92 && y <= 135
    ) {

      rgbRunning = false;

      rgbManualMode = true;

      manualB = !manualB;

      updateManualRGB();

      drawRGBControl();

      return;

    }


    // BRIGHTNESS DOWN

    if (
      x >= 25 && x <= 75 &&
      y >= 169 && y <= 197
    ) {

      rgbBrightness =
        rgbBrightness >= 15 ?
        rgbBrightness - 15 : 0;


      updateManualRGB();

      drawRGBControl();

      return;

    }


    // BRIGHTNESS UP

    if (
      x >= 245 && x <= 295 &&
      y >= 169 && y <= 197
    ) {

      rgbBrightness =
        rgbBrightness <= 240 ?
        rgbBrightness + 15 : 255;


      updateManualRGB();

      drawRGBControl();

      return;

    }

  }

}


// ============================================================
// 34. ENVIRONMENT SCREEN
// ============================================================

void drawEnvironment() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  drawCard(
    12, 65,
    142, 65,
    "TEMPERATURE",
    envTemp
  );


  drawCard(
    166, 65,
    142, 65,
    "HUMIDITY",
    envHumidity
  );


  drawCard(
    12, 145,
    296, 50,
    "WEATHER",
    envWeather
  );


  drawBackButton();

}


void drawHeadlines() {

  Palette p = getPalette();

  for (int i = 0; i < 4; i++) {

    int y = 75 + i * 31;


    tft.fillRoundRect(
      10, y,
      300, 27,
      5,
      p.panel
    );


    tft.fillCircle(
      23, y + 13,
      3,
      p.accent
    );


    tft.setTextColor(
      p.text,
      p.panel
    );


    tft.drawString(
      headlines[
        (newsOffset + i) % NEWS_COUNT
      ],
      34, y + 8, 1
    );

  }

}


// ============================================================
// 35. NEWS SCREEN
// ============================================================

void drawNews() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  tft.setTextColor(
    p.accent,
    p.bg
  );


  tft.drawString(
    "LATEST HEADLINES",
    12, 43, 2
  );


  drawHeadlines();


  drawBackButton();

}


// ============================================================
// 36. NEWS ANIMATION
// ============================================================

void animateNews(uint32_t now) {

  if (now - lastNewsScroll < 5000) return;

  lastNewsScroll = now;

  newsOffset++;

  if (newsOffset >= NEWS_COUNT) {

    newsOffset = 0;

  }


  drawHeadlines();

}


// ============================================================
// 37. SYSTEM SCREEN
// ============================================================

void drawSystem() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  drawCard(
    12, 65,
    142, 55,
    "ESP32",
    "RUNNING"
  );


  drawCard(
    166, 65,
    142, 55,
    "BACKEND",
    backendConnected ? "ONLINE" : "OFFLINE"
  );


  drawCard(
    12, 133,
    296, 55,
    "PSRAM",
    "CONFIGURED"
  );


  drawBackButton();

}


// ============================================================
// 38. SETTINGS SCREEN
// ============================================================

void drawSettings() {

  Palette p = getPalette();

  menuOpen = false;

  tft.fillScreen(p.bg);

  drawHeader();


  const char* themeName =
    currentTheme == ARC ? "ARC CYAN" :
    currentTheme == TACTICAL ? "TACTICAL" :
    "MINIMAL";


  drawCard(
    12, 72,
    296, 55,
    "ACTIVE THEME",
    themeName
  );


  drawButton(
    12, 148,
    296, 40,
    "CHANGE THEME",
    false
  );


  drawBackButton();

}


// ============================================================
// 39. SCREEN ROUTER
// ============================================================

void openScreen(Screen screen) {

  menuOpen = false;

  currentScreen = screen;


  switch (screen) {

    case HOME:

      drawHome();

      break;


    case AI:

      drawAI();

      break;


    case SMART_HOME:

      drawSmartHome();

      break;


    case RGB_CONTROL:

      drawRGBControl();

      break;


    case ENVIRONMENT:

      drawEnvironment();

      break;


    case NEWS:

      drawNews();

      break;


    case SYSTEM:

      drawSystem();

      break;


    case SETTINGS:

      drawSettings();

      break;

  }

}


// ============================================================
// 40. NAVIGATION TOUCH HANDLER
// ============================================================

void handleMenuTouch(
  uint16_t x,
  uint16_t y
) {


  // HOME BUTTON

  if (
    x >= 12 && x <= 308 &&
    y >= 204 && y <= 232
  ) {

    openScreen(HOME);

    return;

  }


  // MODULE BUTTONS

  if (
    y >= 72 && y <= 193
  ) {

    int col = (x - 12) / 154;

    int row = (y - 72) / 43;


    if (
      x < 12 || x > 308 ||
      col < 0 || col > 1 ||
      row < 0 || row > 2
    ) return;


    // Reject gaps between actual buttons

    int bx = col == 0 ? 12 : 166;

    int by = 72 + row * 43;


    if (
      x > bx + 142 ||
      y > by + 35
    ) return;


    int index = row * 2 + col;


    switch (index) {

      case 0:

        openScreen(AI);

        break;


      case 1:

        openScreen(SMART_HOME);

        break;


      case 2:

        openScreen(ENVIRONMENT);

        break;


      case 3:

        openScreen(NEWS);

        break;


      case 4:

        openScreen(SYSTEM);

        break;


      case 5:

        openScreen(SETTINGS);

        break;

    }

  }

}


// ============================================================
// 41. MAIN TOUCH HANDLER
// ============================================================

void handleTouch() {

  uint16_t x, y;


  bool pressed = tft.getTouch(
    &x, &y
  );


  // Finger released

  if (!pressed) {

    previousTouch = false;

    return;

  }


  // One event per touch

  if (previousTouch) return;


  if (
    millis() - lastTouchTime <
    TOUCH_DEBOUNCE
  ) return;


  previousTouch = true;

  lastTouchTime = millis();


  touchX = x;

  touchY = y;


  Serial.printf(
    "TOUCH X:%u Y:%u\n",
    x, y
  );


  // --------------------------------------------------------
  // MENU HAS PRIORITY
  // --------------------------------------------------------

  if (menuOpen) {

    handleMenuTouch(x, y);

    return;

  }


  // --------------------------------------------------------
  // HOME
  // --------------------------------------------------------

  if (currentScreen == HOME) {

    if (
      x >= 95 && x <= 225 &&
      y >= 205 && y <= 239
    ) {

      drawButton(
        105, 211,
        110, 25,
        "MENU",
        true
      );

      delay(90);

      drawNavigationMenu();

    }

    return;

  }


  // --------------------------------------------------------
  // RGB CONTROL
  // --------------------------------------------------------

  if (currentScreen == RGB_CONTROL) {

    handleRGBTouch(x, y);

    return;

  }


  // --------------------------------------------------------
  // BACK TO MENU BUTTON
  // --------------------------------------------------------

  if (
    x >= 85 && x <= 235 &&
    y >= 207 && y <= 234
  ) {

    drawNavigationMenu();

    return;

  }


  // --------------------------------------------------------
  // SMART HOME
  // --------------------------------------------------------

  if (currentScreen == SMART_HOME) {


    // Main bedroom light circle

    int dx = (int)x - 100;

    int dy = (int)y - 119;


    if (
      dx * dx + dy * dy <= 57 * 57
    ) {

      setDevice(DEV_LIGHT, !bedroomLight);

      drawSmartHome();

      return;

    }


    // Fan circle

    dx = (int)x - 232;

    dy = (int)y - 119;


    if (
      dx * dx + dy * dy <= 42 * 42
    ) {

      setDevice(DEV_FAN, !bedroomFan);

      drawSmartHome();

      return;

    }


    // RGB Lighting

    if (
      x >= 65 && x <= 255 &&
      y >= 178 && y <= 204
    ) {

      rgbPage = 0;

      openScreen(RGB_CONTROL);

      return;

    }

  }


  // --------------------------------------------------------
  // SETTINGS
  // --------------------------------------------------------

  if (currentScreen == SETTINGS) {

    if (
      x >= 12 && x <= 308 &&
      y >= 148 && y <= 188
    ) {

      currentTheme = (Theme)(
        ((int)currentTheme + 1) % 3
      );


      drawSettings();

      return;

    }

  }

}