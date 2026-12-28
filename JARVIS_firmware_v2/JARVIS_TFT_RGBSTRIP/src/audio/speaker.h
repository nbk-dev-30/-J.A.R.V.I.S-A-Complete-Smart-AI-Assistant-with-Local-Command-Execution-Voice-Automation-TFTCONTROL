#pragma once
#include <stdint.h>
#include <stddef.h>

bool speakerBegin();
// Queue 16 kHz mono PCM. ownsBuffer = free() it after playing. muteMic = ignore the mic meanwhile.
bool speakerPlay(const int16_t* pcm, size_t samples, bool ownsBuffer = false, bool muteMic = true);
void speakerBeep();        // wake acknowledgement
bool speakerMutesMic();
bool speakerIdle();
