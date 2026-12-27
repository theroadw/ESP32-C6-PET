// Expressions: keyframe scripts with time-based easing
#pragma once
#include "board.h"
#include "eyedraw.h"
#include "clockdraw.h"
#include "frames.h"
#include "config.h"

const int A_SCARED = 100, A_BORED = 101,     // vector-only expressions
          A_LOOK_L = 102, A_LOOK_R = 103, A_LOOK_U = 104, A_LOOK_D = 105,
          A_SUSPECT = 106, A_CUTE = 107,
          A_YAWN = 108, A_SLOWBLINK = 109,
          A_AROUND = 110;                       // three looks in a row

enum Look : uint8_t { L_NORMAL, L_SHUT, L_HALF, L_HAPPY, L_UP, L_DOWN, L_WINK, L_SPARK, L_WIDE,
                      L_SAD, L_ANGRY, L_SLEEP, L_BLUSH, L_LU, L_LD, L_RU, L_RD, L_BIG, L_SMALL,
                      L_LEFT, L_RIGHT, L_TOP, L_BOTTOM, L_SUSPECT, L_CUTE, L_DROWSY, L_YAWN, L_DIZZY, L_SHADES, L_SWIM, L_READ_L, L_READ_R, L_FIRE, L_SCARED, L_BORED };
struct Key { Look look; uint16_t ms; };

inline FaceState faceFor(Look l) {
  FaceState f;
  auto lids = [&](float lid, float tilt) { f.lid[0] = f.lid[1] = lid; f.tilt[0] = f.tilt[1] = tilt; };
  auto style = [&](EyeStyle s) { f.style[0] = f.style[1] = s; };
  auto prop = [&](Prop p) { f.prop = p; f.drop = 1; };
  switch (l) {
    case L_SHUT:   lids(1, 0); break;
    case L_HALF:   lids(0.55f, 0); f.brow[0] = f.brow[1] = 52; break;
    case L_HAPPY:  style(EYE_HAPPY); lids(1, 0); break;
    case L_UP:     style(EYE_HAPPY); lids(1, 0); f.gy = -10; break;
    case L_DOWN:   style(EYE_HAPPY); lids(1, 0); f.gy = 10; break;
    case L_WINK:   f.style[1] = EYE_HAPPY; f.lid[1] = 1; f.brow[1] = 18; f.browRot[0] = 20; break;
    case L_SUSPECT: f.lid[1] = 0.5f; f.brow[0] = -24; f.brow[1] = 54; f.browRot[0] = 20; f.lx = 14; f.spec = 0.6f; break;
    case L_DROWSY: lids(0.4f, 0); f.brow[0] = f.brow[1] = 40; break;
    case L_YAWN:   style(EYE_CLOSED); lids(1, 0); f.brow[0] = f.brow[1] = -20; f.gy = -10; prop(P_YAWN); break;
    case L_CUTE:   f.zoom = 1.07f; f.rot = 8; f.shimmer = true; f.brow[0] = f.brow[1] = -8; break;
    case L_SPARK:  style(EYE_SPARKLE); f.raise = -10; break;
    case L_WIDE:   f.raise = -18; break;
    case L_SAD:    lids(0.24f, -34); f.gy = 8; prop(P_TEAR); break;
    case L_ANGRY:  lids(0.28f, 42); break;
    case L_SLEEP:  style(EYE_CLOSED); lids(1, 0); prop(P_ZZZ); break;
    case L_BLUSH:  style(EYE_HAPPY); lids(1, 0); f.blush = true; break;
    case L_LU:     f.lx = -15; f.ly = -10; break;
    case L_LD:     f.lx = -15; f.ly = 10;  break;
    case L_RU:     f.lx = 15;  f.ly = -10; f.gx = 5;  break;
    case L_RD:     f.lx = 15;  f.ly = 10;  f.gx = 5;  break;
    case L_LEFT:   f.lx = -20; break;
    case L_RIGHT:  f.lx = 20;  break;
    case L_TOP:    f.ly = -14; break;
    case L_BOTTOM: f.ly = 13;  break;
    case L_BIG:    f.gy = -5; f.raise = -5; break;
    case L_SMALL:  f.gy = 5; break;
    case L_DIZZY:  style(EYE_SPIRAL); break;
    case L_SHADES: prop(P_SHADES); break;
    case L_SWIM:   prop(P_GOGGLES); break;
    case L_READ_L: prop(P_BOOK); f.lx = -16; f.ly = 10; break;
    case L_READ_R: prop(P_BOOK); f.lx = 16; f.ly = 10; break;
    case L_FIRE:   style(EYE_SPARKLE); prop(P_FIREWORKS); break;
    case L_SCARED: lids(0.1f, -24); f.raise = -12; prop(P_SWEAT); break;
    case L_BORED:  lids(0.45f, 0); f.lx = 16; f.brow[0] = f.brow[1] = 48; break;
    default: break;
  }
  return f;
}

// filled with three random directions just before it is played
static Key aroundKeys[] = {{L_LEFT, 800}, {L_RIGHT, 800}, {L_TOP, 800}, {L_NORMAL, 250}};
inline void shuffleLooks() {
  Look dirs[] = {L_LEFT, L_RIGHT, L_TOP, L_BOTTOM, L_LU, L_LD, L_RU, L_RD};
  for (int i = 0; i < 3; i++) {                   // three different ones
    int j = i + random(8 - i);
    Look t = dirs[i]; dirs[i] = dirs[j]; dirs[j] = t;
    aroundKeys[i].look = dirs[i];
  }
}

inline const Key *scriptFor(int anim, int &n) {
  #define SCRIPT(id, ...) case id: { static const Key k[] = {__VA_ARGS__}; n = sizeof(k) / sizeof(Key); return k; }
  switch (anim) {
    SCRIPT(A_BLINK,   {L_SHUT,60}, {L_NORMAL,50})
    SCRIPT(A_LOOK_LU, {L_LU,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_LD, {L_LD,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_RU, {L_RU,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_RD, {L_RD,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_L,  {L_LEFT,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_R,  {L_RIGHT,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_U,  {L_TOP,1100}, {L_NORMAL,250})
    SCRIPT(A_LOOK_D,  {L_BOTTOM,1100}, {L_NORMAL,250})
    SCRIPT(A_SUSPECT, {L_SUSPECT,2000}, {L_NORMAL,250})
    SCRIPT(A_CUTE,    {L_CUTE,2600}, {L_NORMAL,250})
    SCRIPT(A_YAWN,    {L_DROWSY,500}, {L_YAWN,1700}, {L_DROWSY,700}, {L_SHUT,350}, {L_DROWSY,500})
    SCRIPT(A_SLOWBLINK, {L_DROWSY,400}, {L_SHUT,550}, {L_DROWSY,400}, {L_NORMAL,200})
    SCRIPT(A_HAPPY,   {L_HAPPY,1400}, {L_NORMAL,200})
    SCRIPT(A_WINK,    {L_WINK,800}, {L_NORMAL,200})
    SCRIPT(A_SHOCK,   {L_WIDE,1000}, {L_NORMAL,200})
    SCRIPT(A_SAD,     {L_SAD,2600})
    SCRIPT(A_ANGRY,   {L_ANGRY,2500})
    SCRIPT(A_SLEEP,   {L_SLEEP,4000})
    SCRIPT(A_BLUSH,   {L_BLUSH,1800}, {L_NORMAL,200})
    SCRIPT(A_BREATHE, {L_SMALL,700}, {L_BIG,700}, {L_NORMAL,300})
    SCRIPT(A_STARTLE, {L_WIDE,600}, {L_NORMAL,150}, {L_SHUT,110}, {L_NORMAL,200})
    SCRIPT(A_WAKE,    {L_SHUT,250}, {L_HALF,350}, {L_SHUT,120}, {L_NORMAL,500})
    SCRIPT(A_GIGGLE,  {L_UP,160}, {L_DOWN,160}, {L_UP,160}, {L_DOWN,160}, {L_UP,160}, {L_NORMAL,200})
    SCRIPT(A_CHEER,   {L_SPARK,1600}, {L_NORMAL,200})
    SCRIPT(A_DIZZY,   {L_DIZZY,1600})
    SCRIPT(A_SUNGLASSES, {L_SHADES,3200}, {L_NORMAL,500})
    SCRIPT(A_SWIM,    {L_SWIM,4000}, {L_NORMAL,500})
    SCRIPT(A_READING, {L_READ_L,700}, {L_READ_R,900}, {L_READ_L,900}, {L_READ_R,900}, {L_READ_L,700}, {L_NORMAL,500})
    SCRIPT(A_FIREWORKS, {L_FIRE,3000}, {L_NORMAL,200})
    SCRIPT(A_SCARED,  {L_SCARED,1800}, {L_NORMAL,200})
    SCRIPT(A_BORED,   {L_BORED,2500}, {L_NORMAL,200})
    case A_AROUND: n = 4; return aroundKeys;
    default: n = 0; return nullptr;
  }
  #undef SCRIPT
}

struct Eyes {
  FaceState now, rest;
  Scene scene[2];
  int cur = 0, count = 0, index = 0;
  const Key *key = nullptr;
  uint32_t keyStart = 0, last = 0, renderMs = 0, pixels = 0, worstMs = 0;
  bool shown = false, dirty = true, wrap = false, snapLids = false;
  int clockHour = -1, clockMin = 0;              // shown while asleep
  int driftX = 0, driftY = 0;                    // current burn-in offset

  void start(int anim) { key = scriptFor(anim, count); index = 0; wrap = false; keyStart = millis(); snapLids = anim == A_BLINK; }
  void settle(Look l) { key = nullptr; rest = faceFor(l); }

  static void ease(float &v, float to, float k) {
    v += (to - v) * k;
    if (fabsf(to - v) < 0.02f) v = to;
  }

  // advance and repaint what changed; returns true when the script has finished
  bool update(Amoled &d, int dx) {
    uint32_t t = millis();
    float dt = min((uint32_t)90, t - last);
    float k = 1 - expf(-dt / 45.0f);
    last = t;
    bool done = false;
    if (wrap) { index = 0; wrap = false; keyStart = t; }        // looping scripts restart one frame later
    bool arrived = true;                       // e.g. a blink must really close before it reopens
    if (key) {
      FaceState want = faceFor(key[index].look);
      for (int i = 0; i < 2; i++) arrived &= fabsf(now.lid[i] - want.lid[i]) < 0.06f;
    }
    if (key && t - keyStart >= key[index].ms && (arrived || t - keyStart > key[index].ms + 800u)) {
      keyStart = t;
      // hold the last step on the finishing frame, never flash the first one again
      if (index + 1 >= count) { done = true; wrap = true; } else index++;
    }
    FaceState to = key ? faceFor(key[index].look) : rest;

    ease(now.gx, to.gx + dx, dx ? 1 : k); ease(now.lx, to.lx, k); ease(now.ly, to.ly, k); ease(now.gy, to.gy, k); ease(now.raise, to.raise, k); ease(now.rot, to.rot, k);
    for (int i = 0; i < 2; i++) { ease(now.brow[i], to.brow[i], k); ease(now.browRot[i], to.browRot[i], k); }
    now.shimmer = to.shimmer;
    ease(now.spec, to.spec, k); ease(now.zoom, to.zoom, k);
    for (int i = 0; i < 2; i++) {
      ease(now.lid[i], to.lid[i], snapLids ? 1 : k); ease(now.tilt[i], to.tilt[i], k);
      now.style[i] = to.style[i];
    }
    now.blush = to.blush;
    if (now.prop != to.prop && to.prop != P_NONE) { now.prop = to.prop; now.drop = 0; }
    ease(now.drop, to.drop, k * 0.6f);
    if (to.prop == P_NONE && (now.prop == P_ZZZ || now.prop == P_TEAR || now.prop == P_SWEAT ||
                              now.prop == P_FIREWORKS || now.drop < 0.03f)) now.prop = P_NONE;

    buildLut(d.eyeColor);
    Scene &s = scene[cur], &old = scene[cur ^ 1];
    buildScene(s, now, t);
    if (now.prop == P_ZZZ && clockHour >= 0) addSleepClock(s, clockHour, clockMin, lut[5][31], 0);
    float turn = (t / DRIFT_EVERY_MS % 16) * (TWO_PI / 16);
    driftX = lroundf(sinf(turn) * DRIFT_X); driftY = lroundf((1 - cosf(turn)) * DRIFT_Y) - DRIFT_Y;
    shiftScene(s, driftX, driftY);
    Dirty area;
    if (dirty || !shown) area.add(0, FACE_Y0, 480, FACE_Y1);
    else area.diff(s, old);
    if (area.n) {
      if (!shown) d.clearFace();
      pixels = 0;
      d.paintUs = 0;
      for (int i = 0; i < area.n; i++) {
        Rect &r = area.r[i];
        pixels += (r.x1 - r.x0) * (r.y1 - r.y0);
        d.renderRect(r.x0, r.y0, r.x1, r.y1, [&](uint16_t *line, int y) { renderRow(line, y, r.x0, r.x1, s); });
      }
      renderMs = millis() - t;
      worstMs = max(worstMs, renderMs);
      cur ^= 1;
    }
    shown = true; dirty = false;
    return done;
  }
};
