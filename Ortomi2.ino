#include <esp_sleep.h>
#include "config.h"
#include "board.h"
#include "devices.h"
#include "sound.h"
#include "frames.h"
#include "mood.h"
#include "net.h"
#include "buttons.h"
#include "overlay.h"
#include "eyes.h"
#include "clockdraw.h"
#include "story.h"

Story story;
RTC_NOINIT_ATTR uint8_t crumb;                   // survives a restart
const char *const CRUMBS[] = {"buttons", "wifi", "touch", "motion", "power", "serial", "mood", "drawing", "idle", "sleep"};
int thisFault = 0, lastFault = 0, faultCount = 0;
const char *lastWhere = "-";   // ESP reset reasons: 4 crash, 5-7 watchdog, 9 brownout
bool userReaction = false;                       // a reaction you asked for is playing

Eyes eyes;
Scene clockScene[2];
int clockCur = 0;
bool clockFull = true;                           // repaint the whole clock page

MoodState mood;
Mood shownMood = M_IDLE;

Button btnLeft{BTN_LEFT, LOW}, btnMid{BTN_MID, HIGH}, btnRight{BTN_RIGHT, LOW};
const uint16_t COLORS[10] = {0xFFFF, 0x07FF, 0x3D9F, 0x435F, 0x9A1F,
                             0xF81F, 0xF9A6, 0xFC40, 0xFFE0, 0x47E8};
int colorIndex = 0, volume = VOLUME, dimLevel = 0;   // 0 full, 1 half, 2 off
bool muted = false;
uint32_t overlayUntil = 0;
float faceDownSign = FACE_DOWN_SIGN;

Amoled display;

enum Mode { FACE, CLOCK, ASLEEP, OFF };
Mode mode = FACE;

int anim = -1, frameNo = 0, loopsLeft = 0;      // anim -1 = neutral face
uint32_t nextFrame = 0, nextIdle = 0, lastActive = 0, clockShownAt = 0;
float baseX = 0, baseY = 0;

// ---------------- prototypes ----------------
void show(const uint8_t *bmp, int dx, int dy);
bool quietHours();
void sfx(const Sfx &s);
void play(int id, int loops);
void react(int id, const Sfx &s, int loops);
void wake(bool shock);
void restFace();
void expression();
void handleMood();
void fallAsleep();
void screenOff();
void showClock();
void animate();
void idleBehaviour();
bool userBusy();
void touchSample();
void saveOrientation();
void recordFault();
int faceByName(const char *n);
void handleTouch();
void handleMotion();
void handlePower();
void handleSerial();
void applyBrightness();
void showOverlay(bool speaker);
void saveSettings();
void setBuildTime();
void handleButtons();
void setup();
void loop();

// ---------------- helpers ----------------
void show(const uint8_t *bmp, int dx, int dy) {
  if (eyes.shown) { display.clearFace(); eyes.shown = false; }
  display.clearDisplay();
  display.drawBitmap(dx, dy, bmp, SCREEN_WIDTH, SCREEN_HEIGHT, WHITE);
  display.display();
}

void applyBrightness() {
  display.brightness(mode == ASLEEP ? BRIGHT_SLEEP : dimLevel ? BRIGHT_MID : BRIGHT_AWAKE);
}

bool quietHours() {
  DateTime t = rtcRead();
  return t.valid && (t.hour >= QUIET_FROM || t.hour < QUIET_TO);
}
void sfx(const Sfx &s) { if (!quietHours()) soundPlay(s); }

#include "events.h"

void wake(bool shock) {
  lastActive = millis();
  if (dimLevel == 2 || mode == FACE || mode == CLOCK) return;
  if (mode == OFF) { display.sleep(false); speakerAmp(true); }
  mode = FACE;
  applyBrightness();
  mood.woken();
  Prio was = source; source = P_SYSTEM;
  if (shock) { mood.event(-10, 45, 10); react(A_STARTLE, S_SHOCK, 1); }
  else       { react(A_WAKE, S_WAKE, 1); }
  source = was;
}
void fallAsleep() {
  mode = ASLEEP;
  applyBrightness();
  Prio was = source; source = P_SYSTEM;
  react(A_SLEEP, S_SLEEP, -1);                   // -1 = loop forever
  source = was;
}
void screenOff() {
  mood.save();
  mode = OFF;
  eyes.dirty = true;
  speakerAmp(false);
  display.sleep(true);
}

void showClock() {
  mode = CLOCK; anim = -1; clockShownAt = millis(); nextFrame = 0; clockFull = true;
}

// ---------------- animation ----------------
void animate() {
  if (mode == OFF || (int32_t)(millis() - nextFrame) < 0) return;
  if (mode != CLOCK) { display.fillRect(0, 358, 480, 26, 0); }

  if (mode == CLOCK) {
    DateTime t = rtcRead();
    Scene &s = clockScene[clockCur];
    uint16_t col = display.eyeColor == 0xFFFF ? 0xEC89 : display.eyeColor;   // same as the irises
    buildClockScene(s, t.hour, t.min, t.sec % 2 == 0, t.year, t.month, t.day,
                    hasBattery() ? batteryPct() : -1, charging(), col, t.min % 5 - 2, t.min % 3 - 1, thisFault);
    Dirty area;
    if (clockFull) { display.clearFace(); area.add(0, FACE_Y0, 480, FACE_Y1); }
    else area.diff(s, clockScene[clockCur ^ 1]);
    for (int i = 0; i < area.n; i++) {
      Rect &r = area.r[i];
      display.renderRect(r.x0, r.y0, r.x1, r.y1, [&](uint16_t *line, int y) { renderRow(line, y, r.x0, r.x1, s); });
    }
    if (area.n) { clockCur ^= 1;}
    clockFull = false;
    eyes.shown = false;                          // the face repaints fully afterwards
    nextFrame = millis() + 200;
    return;
  }
  int n;
  if (mode == ASLEEP) {                          // time under the closed eyes
    static uint32_t readAt = 0;
    if (eyes.clockHour < 0 || millis() - readAt > 1000) {
      readAt = millis();
      DateTime t = rtcRead();
      eyes.clockHour = t.valid ? t.hour : -1; eyes.clockMin = t.min;
    }
  }
  if (anim < 0 || scriptFor(anim, n)) {          // vector eyes
    uint32_t now = millis();
    int jitter = mode == FACE && mood.mood == M_SCARED ? (int)random(-4, 5) : 0;   // shiver
    bool finished = eyes.update(display, jitter);
    if (anim >= 0 && finished && loopsLeft > 0 && --loopsLeft == 0) {
      restFace();
      nextIdle = millis() + random(2000, 7000);
    }
    nextFrame = now + 20;                        // steady pace, up to 50 fps
    return;
  }

  const Anim &a = ANIMS[anim];
  if (frameNo >= a.len) {
    frameNo = 0;
    if (loopsLeft > 0 && --loopsLeft == 0) {
      anim = -1;
      restFace();
      nextIdle = millis() + random(2000, 7000);
      return;
    }
  }
  int jitter = mode == FACE && mood.mood == M_SCARED ? (int)random(-1, 2) : 0;   // shiver
  show(FRAMES[a.seq[frameNo++]], jitter, 0);
  nextFrame = millis() + (mode == ASLEEP ? FRAME_MS * 4 : FRAME_MS);
}

void restFace() {
  anim = -1;
  userReaction = false;
  eyes.settle(mood.mood == M_SAD ? L_SAD : mood.mood == M_ANGRY ? L_ANGRY
              : story.phase == Story::TIRED ? L_DROWSY : L_NORMAL);
}

// one mood-flavoured expression
void expression() {
  const int calm[]  = {A_HAPPY, A_WINK, A_CUTE, A_SUSPECT, A_SUNGLASSES, A_SWIM, A_READING, A_FIREWORKS, A_BREATHE};
  const int glad[]  = {A_HAPPY, A_CUTE, A_GIGGLE, A_CHEER, A_WINK, A_FIREWORKS, A_SUNGLASSES};
  const int down[]  = {A_SAD, A_SLOWBLINK, A_BORED};
  const int cross[] = {A_ANGRY, A_SUSPECT, A_BORED};
  const int bored[] = {A_BORED, A_SUSPECT, A_READING, A_SWIM, A_SUNGLASSES};
  const int afraid[] = {A_SCARED, A_STARTLE};
  int a = mood.mood == M_HAPPY || mood.mood == M_ECSTATIC ? story.pick(glad)
        : mood.mood == M_SAD ? story.pick(down) : mood.mood == M_ANGRY ? story.pick(cross)
        : mood.mood == M_BORED ? story.pick(bored) : mood.mood == M_SCARED ? story.pick(afraid) : story.pick(calm);
  const Sfx *snd = a == A_WINK ? &S_WINK : a == A_SWIM ? &S_BUBBLE : a == A_FIREWORKS ? &S_POP : a == A_GIGGLE ? &S_HAPPY : nullptr;
  if (snd) react(a, *snd, 1); else play(a, 1);
}

void idleBehaviour() {
  if (dimLevel == 2 || userBusy()) return;
  float speed = mood.speed;                      // "speed 20" in Serial Monitor to test
  switch (story.phase) {
    case Story::AWAKE:
      if (mode != FACE || anim >= 0) return;
      if (Story::passed(story.phaseStart, TIRED_AFTER_MS, speed)) {
        story.enter(Story::TIRED);
        react(A_YAWN, S_YAWN, 1);
      } else if (Story::passed(story.lastExpression, EXPRESSION_EVERY_MS, speed)) {
        story.lastExpression = story.lastBlink = millis();
        expression();
      } else if (Story::passed(story.lastBlink, BLINK_EVERY_MS, speed)) {
        story.lastBlink = millis();
        if (++story.blinks % LOOK_EVERY_BLINKS == 0) { shuffleLooks(); play(A_AROUND, 1); }
        else play(A_BLINK, 1);
      }
      break;
    case Story::TIRED:
      if (mode != FACE || anim >= 0) return;
      if (Story::passed(story.phaseStart, TIRED_FOR_MS, speed)) {
        story.enter(Story::SLEEPING);
        fallAsleep();
      } else if (!story.yawnedAgain && Story::passed(story.phaseStart, TIRED_FOR_MS / 2, speed)) {
        story.yawnedAgain = true;
        react(A_YAWN, S_YAWN, 1);
      } else if (Story::passed(story.lastBlink, BLINK_EVERY_MS, speed)) {
        story.lastBlink = millis();
        play(A_SLOWBLINK, 1);
      }
      break;
    case Story::SLEEPING:
      if (mode == FACE) story.enter(Story::AWAKE);
      else if (mode == ASLEEP && Story::passed(story.phaseStart, SLEEP_FOR_MS, speed)) {
        if (++story.cycle < SLEEP_ROUNDS) { story.enter(Story::AWAKE); wake(false); }
        else { story.enter(Story::FINISHED); screenOff(); }
      }
      break;
    default: break;                              // stays off until you do something
  }
}

// play a one-off animation when the mood changes
void handleMood() {
  static uint32_t last = 0, saved = 0;
  uint32_t now = millis();
  if (now - last >= 1000) {
    DateTime t = rtcRead();
    bool night = t.valid && (t.hour >= QUIET_FROM || t.hour < QUIET_TO);
    mood.tick((now - last) / 1000.0f, mode == ASLEEP || mode == OFF, night);
    last = now;
    mood.mood = mood.evaluate();
  }
  if (now - saved > 300000) { saved = now; mood.save(); }

  if (mode != FACE || anim >= 0 || userBusy() || mood.mood == shownMood) return;
  shownMood = mood.mood;
  restFace();
}

// ---------------- touch ----------------
// tap = happy, double = wink, triple = sad, 5+ = shock, hold = blush, swipe = clock
// Touch is only recorded here (it also runs mid-frame), and acted on in handleTouch()
struct TouchState {
  bool down, held, moved, wakeReq, holdReq, swipeReq;
  uint32_t start, seen, lastUp;
  int x0, y0, taps;
  bool activity, tickReq;
  uint32_t lastTouch;
} tp;
volatile uint32_t touchWorstMs = 0;
uint32_t touchLogUntil = 0;

// fingers on the glass (or just lifted): nothing else may butt in
bool userBusy() { return tp.down || tp.taps || (tp.lastTouch && millis() - tp.lastTouch < 1500); }

void touchSample() {
  static uint32_t lastPoll = 0;
  uint32_t now = millis();
  if (dimLevel == 2 || now - lastPoll < 8) return;
  lastPoll = now;
  int x = 0, y = 0;
  int r = touchRead(x, y);
  if (millis() - now > touchWorstMs) touchWorstMs = millis() - now;

  if ((int32_t)(touchLogUntil - now) > 0) {      // "touch" command: show raw reports when they change
    static int was = 2;
    static uint32_t at = 0;
    if (r != was) { Serial.printf("t+%lu ms  state %d  raw %02X %02X %02X  x %d y %d\n", now - at, r, touchRaw[0], touchRaw[5], touchRaw[6], x, y); was = r; at = now; }
  }

  if (r == 1) {
    tp.lastTouch = tp.seen = now;
    lastActive = now;
    if (!tp.down) {
      tp.down = true; tp.held = tp.moved = false; tp.start = now; tp.x0 = x; tp.y0 = y;
      tp.activity = true;
      if (mode == ASLEEP || mode == OFF) { tp.wakeReq = true; tp.held = true; }   // this touch only wakes
    }
    if (abs(x - tp.x0) + abs(y - tp.y0) > 120) tp.moved = true;
  }
  if (!tp.down) return;
  if (!tp.held && !tp.moved && now - tp.start > 600) { tp.held = tp.holdReq = true; tp.taps = 0; }

  // lifted: the chip said so, or it has been quiet for a while (or a stuck report)
  if ((r == 0 && now - tp.seen > 15) || now - tp.seen > 120 || now - tp.start > 8000) {
    tp.down = false;
    if (tp.held) return;
    if (tp.moved) { tp.taps = 0; tp.swipeReq = true; }
    else { tp.taps++; tp.lastUp = now; tp.tickReq = true; }
  }
}

void handleTouch() {
  touchSample();                                 // every loop, not only while drawing
  if (tp.activity) { tp.activity = false; story.reset(); }
  if (tp.tickReq) { tp.tickReq = false; if (!quietHours()) soundPlay(S_TICK); }   // "got that tap"
  if (tp.wakeReq) { tp.wakeReq = false; wake(false); }
  if (tp.holdReq) {                              // petting
    tp.holdReq = false;
    mood.event(15, -30, 25);
    if (mood.mood == M_ANGRY) react(A_SAD, S_SAD, 1); else react(A_BLUSH, S_PURR, 1);
    userReaction = true;
  }
  if (tp.swipeReq) {
    tp.swipeReq = false;
    if (mode == CLOCK) { mode = FACE; play(A_BLINK, 1); } else showClock();
  }

  // wait for more taps; five is the most, so it acts at once
  if (!tp.down && tp.taps && (tp.taps >= 5 || millis() - tp.lastUp > TAP_WAIT_MS)) {
    int taps = tp.taps;
    tp.taps = 0;
    Serial.printf("taps: %d\n", taps);
    if (mode == CLOCK) { mode = FACE; play(A_BLINK, 1); }
    else {
      mood.event(taps < 3 ? 4 : -6 * taps, taps < 3 ? 0 : 12 * taps, 15);
      if (taps >= 5)                  react(A_ANGRY, S_SHOCK, 1);
      else if (mood.mood == M_SCARED) react(A_STARTLE, S_SHOCK, 1);
      else if (mood.mood == M_ANGRY)  react(random(2) ? A_LOOK_LD : A_SUSPECT, S_SAD, 1);   // turns away or side-eyes
      else if (taps >= 3)             react(A_SAD, S_SAD, 1);
      else if (taps == 2)             react(A_WINK, S_WINK, 1);
      else if (mood.mood == M_SAD)    react(A_BLINK, S_SAD, 1);
      else if (mood.mood == M_HAPPY)  react(random(2) ? A_GIGGLE : A_CUTE, S_HAPPY, 1);
      else if (mood.mood == M_ECSTATIC || mood.mood == M_BORED) react(A_CHEER, S_HAPPY, 1);
      else                            react(A_HAPPY, S_HAPPY, 1);
    }
    userReaction = true;
  }
}

// ---------------- motion ----------------
void handleMotion() {
  static uint32_t last = 0, cooldown = 0, shakeAt = 0, movedAt = 0;
  static float px, py, pz;
  static int shakes = 0;
  uint32_t now = millis();
  if (now - last < 40 || dimLevel == 2) return;
  last = now;

  Motion m;
  if (!imuRead(m)) return;
  float mag = sqrtf(m.ax * m.ax + m.ay * m.ay + m.az * m.az);
  float delta = fabsf(m.ax - px) + fabsf(m.ay - py) + fabsf(m.az - pz);
  px = m.ax; py = m.ay; pz = m.az;

  uint32_t still = now - movedAt;                // how long it had been resting
  if (delta > 0.12f) { movedAt = now; lastActive = now; }

  // Orientation while at rest:
  // + = screen down, - = screen up. "settled" = barely moving and no touch or
  // motion for 1.5 s, so handling/petting never triggers a transition.
  float tilt = m.az * faceDownSign;
  bool settled = delta < 0.08f && now - lastActive > 1500;
  if (settled && tilt > 0.85f) {                 // face down: screen is hidden -> power it off
    if (mode != OFF) screenOff();
    return;
  }
  if (settled && tilt < -0.85f && (mode == FACE || mode == CLOCK)) fallAsleep();   // face up: show the sleeping eyes

  if (delta > 0.3f && (mode == OFF || mode == ASLEEP)) {
    story.reset();
    wake(fabsf(mag - 1) > 0.6f);
    cooldown = now + 1500;
    return;
  }
  if (mode != FACE) return;

  if (now - shakeAt > 400) shakes = 0;
  if (fabsf(mag - 1) > SHAKE_G || m.gyro > SHAKE_DPS) { shakes++; shakeAt = now; }

  if (shakes >= SHAKE_COUNT && anim != A_DIZZY) {          // shaking interrupts anything else
    mood.event(-25, 50, 10);
    story.reset();
    react(A_DIZZY, S_DIZZY, 2); shakes = 0; cooldown = now + 3000;
    return;
  }
  if ((int32_t)(now - cooldown) < 0) return;
  if (userBusy() || (userReaction && anim >= 0)) return;   // tapping shakes the board too

  if (mag > 2.4f) {
    mood.event(-15, 55, 5);
    story.reset();
    react(A_STARTLE, S_SHOCK, 1); cooldown = now + 2000;
  } else if (delta > 0.25f && still > 1500) {    // picked up after resting
    mood.event(2, 0, 10);
    story.reset();
    react(A_CHEER, S_WAKE, 1); cooldown = now + 2000;
  } else if (anim < 0 || anim == A_BLINK) {      // eyes follow the tilt
    float tx = m.ax - baseX, ty = m.ay - baseY;
    if (TILT_SWAP_XY) { float t = tx; tx = ty; ty = t; }
    tx *= TILT_SIGN_X; ty *= TILT_SIGN_Y;
    int h = tx < -0.3f ? 0 : tx > 0.3f ? 2 : 1, v = ty < -0.3f ? 0 : ty > 0.3f ? 2 : 1;
    const int dirs[3][3] = {{A_LOOK_LU, A_LOOK_U, A_LOOK_RU}, {A_LOOK_L, -1, A_LOOK_R}, {A_LOOK_LD, A_LOOK_D, A_LOOK_RD}};
    static int lastDir = -1;                      // look once per new tilt, not over and over
    if (dirs[v][h] != lastDir) {
      lastDir = dirs[v][h];
      if (lastDir >= 0) { play(lastDir, 1); cooldown = now + 2500; }
    }
  }
}

// ---------------- buttons ----------------
void saveOrientation() {
  Preferences p;
  p.begin("ui", false);
  p.putFloat("down", faceDownSign);
  p.end();
}

void recordFault() {
  int r = esp_reset_reason();
  Preferences p;
  p.begin("fault", false);
  if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT) {
    thisFault = r;
    Serial.printf("restarted after fault %d while in: %s\n", r, crumb < 10 ? CRUMBS[crumb] : "?");
    p.putInt("where", crumb);
    p.putInt("last", r);
    p.putInt("count", p.getInt("count", 0) + 1);
  }
  int w = p.getInt("where", 255);
  lastWhere = w < 10 ? CRUMBS[w] : "-";
  lastFault = p.getInt("last", 0); faultCount = p.getInt("count", 0);
  p.end();
}

void saveSettings() {
  Preferences p;
  p.begin("ui", false);
  p.putInt("vol", volume); p.putBool("mute", muted); p.putInt("col", colorIndex);
  p.end();
}

void showOverlay(bool speaker) {
  if (speaker) overlayDraw(display, true, volume / 10, muted);
  else         overlayDraw(display, false, dimLevel == 0 ? 10 : dimLevel == 1 ? 5 : 0, false);
  overlayUntil = millis() + 1500;
}

void handleButtons() {
  int left = btnLeft.poll(), mid = btnMid.poll(), right = btnRight.poll();

  if (overlayUntil && (int32_t)(millis() - overlayUntil) >= 0) {
    overlayUntil = 0;
    overlayClear(display);
    if (dimLevel == 2) screenOff();              // the empty bar was shown first
  }

  // switched off: only a double tap on the middle button does anything
  if (dimLevel == 2 && mode == OFF) {
    if (mid == 2) {
      dimLevel = 0;
      display.sleep(false); speakerAmp(true);
      mode = FACE; lastActive = millis();
      applyBrightness(); restFace(); showOverlay(false);
    }
    return;
  }
  if (!left && !mid && !right) return;
  story.reset();
  lastActive = millis();
  if (mode == ASLEEP || mode == OFF) {
    wake(false);
    if (mid) return;
  }
  mood.event(0, 0, 5);

  if (mid == 1) {                                // clock on/off
    if (mode == CLOCK) { mode = FACE; play(A_BLINK, 1); } else showClock();
  } else if (mid == 2) {                         // full -> half -> off -> full
    dimLevel = (dimLevel + 1) % 3;
    if (dimLevel < 2) applyBrightness();
    showOverlay(false);
  }

  if (left) {
    if (left == 1)      { volume = min(100, volume + 10); muted = false; }
    else if (left == 2) { volume = max(0, volume - 10);   muted = false; }
    else                muted = !muted;
    soundVolume(muted ? 0 : volume);
    soundPlay(S_WINK);
    showOverlay(true);
    saveSettings();
  }

  if (right == 1 || right == 2) {
    colorIndex = right == 1 ? (colorIndex + 1) % 10 : 0;
    display.eyeColor = COLORS[colorIndex];
    eyes.dirty = true;                             // repaint (the clock notices by itself)
    saveSettings();
  }
}

// ---------------- power, time ----------------
void handlePower() {
  uint32_t idle = millis() - lastActive;
  static uint32_t lastCheck = 0, lastWarn = 0;

  if (dimLevel == 2) return;
  if (mode == CLOCK && millis() - clockShownAt > 30000) { mode = FACE; play(A_BLINK, 1); }

  if (millis() - lastCheck < 1000) return;
  lastCheck = millis();

  if (hasBattery() && !onUsb()) {
    int pct = batteryPct();
    if (pct <= 3) { mood.save(); powerOff(); }
    else if (pct <= 15 && mode == FACE && !userBusy() && millis() - lastWarn > 120000) { lastWarn = millis(); react(A_SAD, S_SAD, 1); }
  }

  static int chimed = -1;
  DateTime t = rtcRead();
  if (t.valid && t.min == 0 && t.hour != chimed && (mode == FACE || mode == CLOCK)) {
    chimed = t.hour;
    if (t.month == 1 && t.day == 1 && t.hour == 0) { mode = FACE; lastActive = millis(); play(A_FIREWORKS, 4); soundPlay(S_POP); }
    else sfx(S_CHIME);
  }
}

// Serial:  T2026-12-23 14:05:00
int faceByName(const char *n) {
  const struct { const char *name; int id; } f[] = {{"cute", A_CUTE}, {"sus", A_SUSPECT}, {"wink", A_WINK},
    {"glasses", A_SUNGLASSES}, {"swim", A_SWIM}, {"read", A_READING}, {"fire", A_FIREWORKS}, {"yawn", A_YAWN}};
  for (auto &e : f) if (!strcmp(n, e.name)) return e.id;
  return -1;
}

void handleSerial() {
  static char line[100];
  char key; float val;
  static int n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (n < 99) line[n++] = c; continue; }
    line[n] = 0; n = 0;
    int y, mo, d, h, mi, s;
    if (sscanf(line, "T%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6) {
      rtcWrite(y, mo, d, h, mi, s);
      Serial.println("Clock set");
    } else if (sscanf(line, "set %c %f", &key, &val) == 2) {     // set h|e|s|a value
      if      (key == 'h') mood.happy = val;
      else if (key == 'e') mood.energy = val;
      else if (key == 's') mood.stress = val;
      else if (key == 'a') mood.attention = val;
      mood.clamp(); mood.save();
    } else if (!strncmp(line, "wifi ", 5)) {
      char *comma = strchr(line + 5, ',');
      if (comma) { *comma = 0; netSet(line + 5, comma + 1); }
      else netSet(line + 5, "");
    } else if (!strcmp(line, "touch")) {
      touchLogUntil = millis() + 15000;
      Serial.println("Logging touch for 15 s: tap a few times, then hold");
    } else if (!strcmp(line, "flip")) {
      faceDownSign = -faceDownSign; saveOrientation();
      Serial.println("Face up/down swapped");
    } else if (faceByName(line) >= 0) {          // preview: cute sus wink glasses swim read fire yawn
      if (mode != OFF) {
        mode = FACE; applyBrightness(); lastActive = millis(); story.reset();
        source = P_USER; play(faceByName(line), 1); source = P_IDLE;
      }
    } else if (!strcmp(line, "perf")) {
      Serial.printf("last frame: %lu ms, %lu pixels, worst %lu ms, slowest touch read %lu ms\n",
                    eyes.renderMs, eyes.pixels, eyes.worstMs, (uint32_t)touchWorstMs);
      Serial.printf("drawing took %lu ms of the last total; faults so far: %d (last reason %d, in %s)\n",
                    display.paintUs / 1000, faultCount, lastFault, lastWhere);
      eyes.worstMs = 0; touchWorstMs = 0;
    } else if (!strcmp(line, "imu")) {
      Motion m;
      if (imuRead(m)) Serial.printf("accel %.2f %.2f %.2f  gyro %.0f\n", m.ax, m.ay, m.az, m.gyro);
      else Serial.println("Motion sensor not responding");
    } else if (sscanf(line, "speed %f", &val) == 1) {
      mood.speed = constrain(val, 1.0f, 600.0f);
    }
    if (!strcmp(line, "mood") || line[0] == 's')
      Serial.printf("%s  happy %.0f  energy %.0f  stress %.0f  attention %.0f\n",
                    MOOD_NAMES[mood.evaluate()], mood.happy, mood.energy, mood.stress, mood.attention);
  }
}

// used only until the clock is set by NTP or Serial
void setBuildTime() {
  if (rtcRead().valid) return;
  const char *names = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4]; int d, y, h, mi, sec;
  sscanf(__DATE__, "%3s %d %d", mon, &d, &y);
  sscanf(__TIME__, "%d:%d:%d", &h, &mi, &sec);
  rtcWrite(y, (strstr(names, mon) - names) / 3 + 1, d, h, mi, sec);
}

// ---------------- main ----------------
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(5);                      // give up quickly; 0 would wrap and hang
#endif
  recordFault();
  Wire.begin(8, 7, 400000);
  randomSeed(esp_random());
  pmicBegin();
  touchBegin();
  if (!display.begin()) { Serial.println("Display init failed"); for (;;) delay(1000); }
  display.fillRect(0, 0, 480, 480, 0);
  delay(2000);
  imuBegin();
  speakerAmp(true);
  if (!soundBegin()) Serial.println("Audio init failed");
  Serial.println(imuAddr ? "Motion sensor OK" : "Motion sensor NOT found");
  setBuildTime();
  mood.load();
  netBegin();

  Preferences p;
  p.begin("ui", false);
  faceDownSign = p.getFloat("down", FACE_DOWN_SIGN);
  volume = p.getInt("vol", VOLUME); muted = p.getBool("mute", false); colorIndex = p.getInt("col", 1) % 10;
  p.end();
  soundVolume(muted ? 0 : volume);
  display.eyeColor = COLORS[colorIndex];
  btnLeft.begin(); btnMid.begin(); btnRight.begin();
  display.between = touchSample;
  esp_sleep_enable_gpio_wakeup();

  delay(100);
  Motion m;
  if (imuRead(m)) {
    baseX = m.ax; baseY = m.ay;                  // resting pose = "level"
  }

  lastActive = millis();
  story.reset();
  source = P_SYSTEM; react(A_WAKE, S_BOOT, 1); source = P_IDLE;
  enableLoopWDT();                               // a freeze restarts the board and gets recorded
}

void loop() {
  crumb = 0; source = P_USER;   handleButtons();
  crumb = 1; netLoop();
  crumb = 2;                    handleTouch();
  crumb = 3; source = P_MOTION; handleMotion();
  crumb = 4; source = P_MOOD;   handlePower();
  crumb = 5; handleSerial();
  crumb = 6; handleMood();
  crumb = 7; animate();
  crumb = 8; source = P_IDLE;   idleBehaviour();
  crumb = 9;

  // Screen off on battery: nap between sensor polls (USB would drop, so not when plugged in)
  if (mode == OFF && !onUsb() && !netBusy() && !soundBusy() && !tp.down) {
    esp_sleep_enable_timer_wakeup(150000);
    esp_light_sleep_start();
    touchSample();                               // read at once after waking
  } else {
    delay(5);
  }
}
