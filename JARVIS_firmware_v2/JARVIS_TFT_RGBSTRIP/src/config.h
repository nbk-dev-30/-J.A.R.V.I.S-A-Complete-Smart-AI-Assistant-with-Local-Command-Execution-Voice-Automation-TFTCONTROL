// Board configuration. All GPIO and tuning values for the added modules live here.
#pragma once
#include <Arduino.h>

// Relays
#define LIGHT_PIN   3     // GPIO3 is a strapping pin (JTAG select); ignored with default eFuses
#define FAN_PIN     18
#define RELAY_ON    HIGH  // set to LOW if your relay board is active-low

// INMP441 (L/R pin tied to GND = left slot)
#define MIC_BCLK    21
#define MIC_WS      47
#define MIC_SD      38
#define MIC_SHIFT   14    // 32-bit to 16-bit. Lower = louder (13 is 2x of 14)

// MAX98357A
#define AMP_BCLK    16
#define AMP_LRCLK   17
#define AMP_DIN     15
#define VOLUME_PCT  60

#define SAMPLE_RATE 16000

// Backend
#define INFO_REFRESH_MS     (10UL * 60UL * 1000UL)
