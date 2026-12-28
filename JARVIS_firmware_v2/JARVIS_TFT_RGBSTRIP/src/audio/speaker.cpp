#include <Arduino.h>
#include <ESP_I2S.h>
#include <math.h>
#include "speaker.h"
#include "../config.h"

struct Clip { const int16_t* pcm; size_t samples; bool owned; bool mute; };

static I2SClass out;
static QueueHandle_t clips;
static volatile bool muting = false;
static volatile bool playing = false;
static int16_t beep[SAMPLE_RATE / 10];   // 100 ms

static void speakerTask(void*) {
  static int16_t stereo[512];            // 256 frames, same sample on both slots
  static int16_t silence[512] = {0};
  Clip c;
  for (;;) {
    if (xQueueReceive(clips, &c, portMAX_DELAY) != pdTRUE) continue;
    playing = true;
    muting = c.mute;
    for (size_t i = 0; i < c.samples; ) {
      size_t n = min((size_t)256, c.samples - i);
      for (size_t k = 0; k < n; k++) {
        int16_t v = (int32_t)c.pcm[i + k] * VOLUME_PCT / 100;
        stereo[2 * k] = stereo[2 * k + 1] = v;
      }
      out.write((const uint8_t*)stereo, n * 4);
      i += n;
    }
    for (int i = 0; i < 4; i++) out.write((const uint8_t*)silence, sizeof(silence));   // flush DMA
    if (c.owned) free((void*)c.pcm);
    muting = false;
    playing = false;
  }
}

bool speakerBegin() {
  out.setPins(AMP_BCLK, AMP_LRCLK, AMP_DIN);
  if (!out.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;
  for (size_t i = 0; i < sizeof(beep) / 2; i++)
    beep[i] = 9000 * sinf(2 * PI * 880 * i / SAMPLE_RATE);
  clips = xQueueCreate(6, sizeof(Clip));
  return xTaskCreatePinnedToCore(speakerTask, "speaker", 4096, nullptr, 4, nullptr, 1) == pdPASS;
}

bool speakerPlay(const int16_t* pcm, size_t samples, bool ownsBuffer, bool muteMic) {
  Clip c = { pcm, samples, ownsBuffer, muteMic };
  if (clips && xQueueSend(clips, &c, 0) == pdTRUE) return true;
  if (ownsBuffer) free((void*)pcm);
  return false;
}

void speakerBeep()     { speakerPlay(beep, sizeof(beep) / 2, false, false); }
bool speakerMutesMic() { return muting; }
bool speakerIdle()     { return !playing && (!clips || uxQueueMessagesWaiting(clips) == 0); }
