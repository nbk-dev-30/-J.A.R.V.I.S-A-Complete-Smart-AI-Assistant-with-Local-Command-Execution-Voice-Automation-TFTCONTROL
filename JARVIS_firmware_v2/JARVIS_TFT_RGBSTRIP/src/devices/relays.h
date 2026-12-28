#pragma once
enum Device { DEV_LIGHT, DEV_FAN };
void relaysBegin();                    // call first in setup(): both relays OFF
void relayWrite(Device d, bool on);
