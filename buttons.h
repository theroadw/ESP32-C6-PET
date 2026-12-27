// Three side buttons with multi-tap detection
#pragma once
#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_sleep.h>

struct Button {
  uint8_t pin, activeLevel;
  bool down = false, ignore = false;
  uint32_t changed = 0, released = 0;
  uint8_t taps = 0;

  void begin() {
    pinMode(pin, INPUT_PULLUP);
    down = ignore = digitalRead(pin) == activeLevel;   // ignore a press held since power-on
    gpio_wakeup_enable((gpio_num_t)pin, activeLevel ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL);
  }
  // returns the number of taps once the tap sequence has finished, else 0
  int poll() {
    uint32_t now = millis();
    bool raw = digitalRead(pin) == activeLevel;
    if (raw != down && now - changed > 25) {
      down = raw; changed = now;
      if (!down) {
        if (!ignore) { taps++; released = now; }
        ignore = false;
      }
    }
    if (!down && taps && now - released > 500) { int n = taps; taps = 0; return n; }
    return 0;
  }
};
