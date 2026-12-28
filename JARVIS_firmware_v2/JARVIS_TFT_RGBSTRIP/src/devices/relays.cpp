#include <Arduino.h>
#include <driver/gpio.h>
#include "relays.h"
#include "../config.h"

static const int PINS[] = { LIGHT_PIN, FAN_PIN };

void relaysBegin() {
  for (int pin : PINS) {
    // Load the OFF level before enabling the output, so an active-low board does not click.
    gpio_set_level((gpio_num_t)pin, !RELAY_ON);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, !RELAY_ON);
  }
}

void relayWrite(Device d, bool on) {
  digitalWrite(PINS[d], on ? RELAY_ON : !RELAY_ON);
}
