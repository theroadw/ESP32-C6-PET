// Idle routine: blink -> look -> expression -> tired -> sleep -> wake, three times, then off
#pragma once
#include <Arduino.h>
#include "config.h"

struct Story {
  enum Phase : uint8_t { AWAKE, TIRED, SLEEPING, FINISHED } phase = AWAKE;
  uint32_t phaseStart = 0, lastBlink = 0, lastExpression = 0;
  int blinks = 0, cycle = 0, last = -1;
  bool yawnedAgain = false;

  void enter(Phase p) {
    static const char *const N[] = {"awake", "tired", "sleeping", "finished (screen off)"};
    phase = p; phaseStart = lastBlink = lastExpression = millis();
    blinks = 0; yawnedAgain = false;
    Serial.printf("idle: %s, round %d\n", N[p], cycle + 1);
  }
  void reset() {                                 // you interacted: start over
    cycle = 0;
    if (phase != AWAKE) enter(AWAKE);
    phaseStart = lastBlink = lastExpression = millis();
    blinks = 0;
  }
  static bool passed(uint32_t since, uint32_t ms, float speed) { return (millis() - since) * speed >= ms; }
  template <int N> int pick(const int (&options)[N]) {
    int c = options[random(N)];
    for (int i = 0; i < 4 && c == last; i++) c = options[random(N)];
    return last = c;
  }
};
