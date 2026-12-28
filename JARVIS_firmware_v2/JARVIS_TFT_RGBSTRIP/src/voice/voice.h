#pragma once
#include <stdint.h>
#include <stddef.h>

enum VoiceCommand {
  CMD_LIGHT_ON, CMD_LIGHT_OFF, CMD_FAN_ON, CMD_FAN_OFF,
  CMD_RGB_RED, CMD_RGB_GREEN, CMD_RGB_BLUE, CMD_RGB_WHITE, CMD_RGB_PURPLE, CMD_RGB_WARM, CMD_RGB_OFF,
  CMD_BRIGHT_25, CMD_BRIGHT_50, CMD_BRIGHT_75, CMD_BRIGHT_100
};
enum VoiceEventType { VE_WAKE, VE_COMMAND, VE_TIMEOUT };
struct VoiceEvent { VoiceEventType type; int command; };

bool voiceBegin();                       // false if mic or speech models are unavailable
bool voicePoll(VoiceEvent& ev);          // non-blocking
