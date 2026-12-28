#pragma once
#include <stdint.h>
#include <stddef.h>
struct Sound { const int16_t* pcm; size_t samples; };

extern const Sound SND_BOOT;
extern const Sound SND_COLOR;
extern const Sound SND_FAN_OFF;
extern const Sound SND_FAN_ON;
extern const Sound SND_LIGHTS_OFF;
extern const Sound SND_LIGHTS_ON;
extern const Sound SND_NET_UP;
extern const Sound SND_NET_DOWN;
