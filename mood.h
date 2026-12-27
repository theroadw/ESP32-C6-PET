// Mood system: four hidden values -> one visible mood, saved to flash
#pragma once
#include <Preferences.h>
#include "devices.h"

enum Mood { M_IDLE, M_HAPPY, M_ECSTATIC, M_BORED, M_SAD, M_ANGRY, M_SCARED };
const char *const MOOD_NAMES[] = {"idle", "happy", "ecstatic", "bored", "sad", "angry", "scared"};

struct MoodState {
  float happy = 0, energy = 80, stress = 0, attention = 60;
  uint32_t seed = 0;
  Mood mood = M_IDLE;
  bool tired = false;
  float speed = 1;                       // test time-lapse

  // personality, derived from the seed
  float sensitivity() const { return 0.7f + (seed % 61) / 100.0f; }
  float sleepiness()  const { return 0.7f + (seed / 61 % 61) / 100.0f; }
  int   favourite()   const { return seed / 3721 % 4; }

  void clamp() {
    happy = constrain(happy, -100.0f, 100.0f);
    energy = constrain(energy, 0.0f, 100.0f);
    stress = constrain(stress, 0.0f, 100.0f);
    attention = constrain(attention, 0.0f, 100.0f);
  }
  static float toward0(float v, float step) { return v > 0 ? max(0.0f, v - step) : min(0.0f, v + step); }

  void tick(float seconds, bool asleep, bool night) {
    float m = seconds * speed / 60.0f;   // minutes
    happy  = toward0(happy, 0.5f * m);
    stress = toward0(stress, 20 * m);
    energy += asleep ? 2 * m : -0.2f * sleepiness() * (night ? 2 : 1) * m;
    attention -= (asleep ? 0.5f : 10) * m;
    if (!asleep && attention < 5) happy -= 1.5f * m;
    clamp();
    if (energy < 15) tired = true;
    if (energy > 40) tired = false;
  }

  void event(float h, float s, float a) {
    float k = sensitivity();
    happy += h * k; stress += s * k; attention += a;
    clamp();
  }
  void woken() { energy = max(energy, 30.0f); tired = false; }

  // separate enter / stay thresholds stop flickering
  Mood evaluate() const {
    if (stress > (mood == M_SCARED ? 50 : 70)) return M_SCARED;
    if (mood == M_ANGRY ? (stress > 25 && happy < 10) : (stress > 40 && happy < 0)) return M_ANGRY;
    if (happy < (mood == M_SAD ? -25 : -40)) return M_SAD;
    if (attention < (mood == M_BORED ? 35 : 20)) return M_BORED;
    bool e = mood == M_ECSTATIC;
    if (happy > (e ? 60 : 75) && energy > (e ? 40 : 50)) return M_ECSTATIC;
    if (happy > (mood == M_HAPPY || e ? 20 : 30)) return M_HAPPY;
    return M_IDLE;
  }

  static uint32_t stamp() {              // minutes, only for measuring time spent off
    DateTime t = rtcRead();
    if (!t.valid) return 0;
    struct tm tm = {};
    tm.tm_year = t.year - 1900; tm.tm_mon = t.month - 1; tm.tm_mday = t.day;
    tm.tm_hour = t.hour; tm.tm_min = t.min;
    return mktime(&tm) / 60;
  }
  void load() {
    Preferences p;
    p.begin("mood", false);
    seed = p.getUInt("seed", 0);
    if (!seed) { seed = esp_random() | 1; p.putUInt("seed", seed); }
    happy = p.getFloat("h", 0); energy = p.getFloat("e", 80); attention = p.getFloat("a", 60);
    uint32_t then = p.getUInt("t", 0), now = stamp();
    if (then && now > then) {            // rested while switched off
      float m = min(now - then, (uint32_t)10080);
      energy += 2 * m;
      happy = toward0(happy, 0.5f * m);
    }
    attention = max(attention, 40.0f);
    stress = 0;
    clamp();
    p.end();
  }
  void save() {
    Preferences p;
    p.begin("mood", false);
    p.putFloat("h", happy); p.putFloat("e", energy); p.putFloat("a", attention);
    p.putUInt("t", stamp());
    p.end();
  }
};
