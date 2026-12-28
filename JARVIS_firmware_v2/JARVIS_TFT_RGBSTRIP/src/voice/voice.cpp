// One mic stream -> ESP-SR front end -> WakeNet ("Jarvis"), then MultiNet (offline commands)
// The microphone is used only for these on-board commands; no audio leaves the ESP32.
#include <Arduino.h>
#include <ESP_I2S.h>
#include <esp_partition.h>
#include <esp_afe_sr_iface.h>
#include <esp_afe_sr_models.h>
#include <esp_mn_iface.h>
#include <esp_mn_models.h>
#include <esp_mn_speech_commands.h>
#include <model_path.h>
extern "C" {                        // the header lacks its own C linkage guard
#include <flite_g2p.h>
}
#include "voice.h"
#include "../config.h"
#include "../audio/speaker.h"

static const struct { VoiceCommand id; const char* text; } PHRASES[] = {
  {CMD_LIGHT_ON,  "turn on the light"},   {CMD_LIGHT_ON,  "turn on the lights"},  {CMD_LIGHT_ON,  "switch on the light"},
  {CMD_LIGHT_OFF, "turn off the light"},  {CMD_LIGHT_OFF, "turn off the lights"}, {CMD_LIGHT_OFF, "switch off the light"},
  {CMD_FAN_ON,    "turn on the fan"},     {CMD_FAN_ON,    "switch on the fan"},
  {CMD_FAN_OFF,   "turn off the fan"},    {CMD_FAN_OFF,   "switch off the fan"},
  {CMD_RGB_RED,    "turn the lights red"},    {CMD_RGB_GREEN,  "turn the lights green"},
  {CMD_RGB_BLUE,   "turn the lights blue"},   {CMD_RGB_WHITE,  "turn the lights white"},
  {CMD_RGB_PURPLE, "turn the lights purple"}, {CMD_RGB_WARM,   "warm light mode"},
  {CMD_RGB_OFF,    "turn off the color lights"},
  {CMD_BRIGHT_25,  "set brightness to twenty five percent"},
  {CMD_BRIGHT_50,  "set brightness to fifty percent"},
  {CMD_BRIGHT_75,  "set brightness to seventy five percent"},
  {CMD_BRIGHT_100, "set brightness to one hundred percent"},
};

static I2SClass mic;
static const esp_afe_sr_iface_t* afe;
static esp_afe_sr_data_t* afeData;
static const esp_mn_iface_t* mn;
static model_iface_data_t* mnData;
static QueueHandle_t events;

static void emit(VoiceEventType t, int cmd = -1) {
  VoiceEvent e = { t, cmd };
  xQueueSend(events, &e, 0);
}

static void feedTask(void*) {
  const int n = afe->get_feed_chunksize(afeData);
  int32_t* raw = (int32_t*)heap_caps_malloc(n * 4, MALLOC_CAP_INTERNAL);
  int16_t* pcm = (int16_t*)heap_caps_malloc(n * 2, MALLOC_CAP_INTERNAL);
  if (!raw || !pcm) { Serial.println("VOICE: no memory for mic buffers"); vTaskDelete(nullptr); }
  for (;;) {
    size_t got = mic.readBytes((char*)raw, n * 4);
    if (got != (size_t)n * 4) { vTaskDelay(1); continue; }
    bool mute = speakerMutesMic();        // don't let JARVIS hear itself
    for (int i = 0; i < n; i++)
      pcm[i] = mute ? 0 : constrain(raw[i] >> MIC_SHIFT, -32768, 32767);
    afe->feed(afeData, pcm);
  }
}

static void detectTask(void*) {
  bool listening = false;
  for (;;) {
    afe_fetch_result_t* r = afe->fetch(afeData);
    if (!r || r->ret_value == ESP_FAIL) { vTaskDelay(10); continue; }

    if (!listening) {
      if (r->wakeup_state == WAKENET_DETECTED) {
        afe->disable_wakenet(afeData);
        mn->clean(mnData);
        listening = true;
        emit(VE_WAKE);
      }
      continue;
    }

    esp_mn_state_t s = mn->detect(mnData, r->data);
    if (s == ESP_MN_STATE_DETECTED) emit(VE_COMMAND, mn->get_results(mnData)->command_id[0]);
    else if (s == ESP_MN_STATE_TIMEOUT) emit(VE_TIMEOUT);
    else continue;
    listening = false;
    afe->enable_wakenet(afeData);
  }
}

// esp_srmodel_init() on a blank partition is unsafe, so check the model count first.
static bool modelFlashed() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
  uint32_t count = 0;
  return p && esp_partition_read(p, 0, &count, 4) == ESP_OK && count > 0 && count < 32;
}

bool voiceBegin() {
  if (!modelFlashed()) { Serial.println("VOICE: no model partition data. Flash model/srmodels.bin (see README)"); return false; }
  srmodel_list_t* models = esp_srmodel_init("model");
  if (!models) return false;

  afe_config_t* cfg = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
  if (!cfg || !cfg->wakenet_model_name) { Serial.println("VOICE: wake word model missing"); return false; }
  Serial.printf("VOICE: wake model %s\n", cfg->wakenet_model_name);
  afe = esp_afe_handle_from_config(cfg);
  afeData = afe->create_from_config(cfg);
  afe_config_free(cfg);
  if (!afeData) return false;

  char* name = esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
  if (!name) { Serial.println("VOICE: command model missing"); return false; }
  mn = esp_mn_handle_from_name(name);
  mnData = mn->create(name, 6000);
  if (!mnData) return false;
  esp_mn_commands_alloc(mn, mnData);
  for (auto& ph : PHRASES) {
    char* phonemes = flite_g2p(ph.text, 1);
    if (!phonemes) continue;
    esp_mn_commands_phoneme_add(ph.id, ph.text, phonemes);
    free(phonemes);
  }
  if (esp_mn_commands_update()) Serial.println("VOICE: some command phrases were rejected");

  mic.setPins(MIC_BCLK, MIC_WS, -1, MIC_SD);
  if (!mic.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) return false;

  events = xQueueCreate(4, sizeof(VoiceEvent));
  if (!events) return false;
  xTaskCreatePinnedToCore(feedTask, "mic_feed", 4096, nullptr, 5, nullptr, 0);
  xTaskCreatePinnedToCore(detectTask, "sr_detect", 8192, nullptr, 3, nullptr, 1);
  return true;
}

bool voicePoll(VoiceEvent& ev) { return events && xQueueReceive(events, &ev, 0) == pdTRUE; }
