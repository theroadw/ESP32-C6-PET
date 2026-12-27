// Clock page drawn with rounded strokes (plain C++)
#pragma once
#include <stdio.h>
#include "eyedraw.h"

// glyphs on a 100 x 160 grid: strokes of x,y pairs, -1 ends a stroke, -2 ends the glyph
static const int16_t G0[] = {50,0, 82,9, 97,40, 100,80, 97,120, 82,151, 50,160, 18,151, 3,120, 0,80, 3,40, 18,9, 50,0, -2};
static const int16_t G1[] = {20,30, 58,0, 58,160, -2};
static const int16_t G2[] = {5,36, 20,9, 52,0, 84,10, 97,38, 88,68, 60,95, 5,160, 98,160, -2};
static const int16_t G3[] = {8,18, 42,0, 80,7, 94,36, 82,64, 45,77, 83,89, 98,118, 85,147, 50,160, 8,143, -2};
static const int16_t G4[] = {74,160, 74,0, 0,112, 100,112, -2};
static const int16_t G5[] = {92,0, 14,0, 8,74, 45,62, 82,70, 98,108, 87,143, 52,160, 8,146, -2};
static const int16_t G6[] = {80,5, 46,12, 18,42, 3,88, 6,128, 26,153, 52,160, 82,150, 97,116, 84,84, 52,72, 22,81, 5,104, -2};
static const int16_t G7[] = {2,0, 98,0, 40,160, -2};
static const int16_t G8[] = {50,0, 80,9, 91,37, 78,65, 50,76, 22,65, 9,37, 20,9, 50,0, -1, 50,76, 84,88, 99,118, 85,149, 50,160, 15,149, 1,118, 16,88, 50,76, -2};
static const int16_t G9[] = {95,56, 78,79, 48,88, 18,76, 3,44, 18,10, 48,0, 74,7, 94,32, 97,72, 82,118, 54,148, 20,155, -2};
static const int16_t GA[] = {0,160, 50,0, 100,160, -1, 19,104, 81,104, -2};
static const int16_t GP[] = {5,160, 5,0, 64,0, 90,14, 99,42, 90,70, 64,84, 5,84, -2};
static const int16_t GM[] = {0,160, 0,0, 50,90, 100,0, 100,160, -2};
static const int16_t GD[] = {15,80, 85,80, -2};
static const int16_t GC[] = {100,0, 0,160, -1, 12,10, 30,28, -1, 70,132, 88,150, -2};   // percent

static void glyph(Scene &s, char c, int x, int y, int w, int h, int th, uint16_t col) {
  static const int16_t *const D[] = {G0, G1, G2, G3, G4, G5, G6, G7, G8, G9};
  const int16_t *p = c >= '0' && c <= '9' ? D[c - '0'] : c == 'A' ? GA : c == 'P' ? GP : c == 'M' ? GM
                     : c == '-' ? GD : c == '%' ? GC : nullptr;
  if (!p) return;
  int px = -1, py = 0;
  while (*p != -2) {
    if (*p == -1) { px = -1; p++; continue; }
    int nx = x + p[0] * w / 100, ny = y + p[1] * h / 160;
    if (px >= 0) s.cap(px, py, nx, ny, th, col);
    px = nx; py = ny;
    p += 2;
  }
}
static void words(Scene &s, const char *t, int x, int y, int w, int h, int th, int gap, uint16_t col) {
  for (; *t; t++, x += w + gap) glyph(s, *t, x, y, w, h, th, col);
}

// small time shown under the closed eyes
static void addSleepClock(Scene &s, int hour, int min, uint16_t col, int dx) {
  char h[4], m[4];
  int h12 = hour % 12 ? hour % 12 : 12;
  snprintf(h, sizeof(h), "%d", h12);
  snprintf(m, sizeof(m), "%02d", min);
  int x = 240 - (h12 >= 10 ? 103 : 87) + dx;
  words(s, h, x, 392, 24, 40, 7, 9, col);
  x += (h12 >= 10 ? 2 : 1) * 33;
  s.cap(x + 2, 404, x + 2, 404, 8, col); s.cap(x + 2, 422, x + 2, 422, 8, col);
  words(s, m, x + 15, 392, 24, 40, 7, 9, col);
  words(s, hour < 12 ? "AM" : "PM", x + 87, 412, 13, 20, 4, 7, col);
}

// dx, dy: small shift against burn-in
static void buildClockScene(Scene &s, int hour, int min, bool colon, int year, int month, int day,
                            int pct, bool charging, uint16_t col, int dx, int dy, int crash = 0) {
  s.n = 0;
  char b[16];
  int h12 = hour % 12 ? hour % 12 : 12;
  if (crash) {                                   // "-N": the last restart was a fault, reason N
    snprintf(b, sizeof(b), "-%d", crash);
    words(s, b, 218, 60, 20, 34, 6, 9, col);
  }
  if (h12 >= 10) glyph(s, '1', 26 + dx, 112 + dy, 62, 120, 18, col);
  glyph(s, '0' + h12 % 10, 104 + dx, 112 + dy, 70, 120, 18, col);
  if (colon) { s.cap(208 + dx, 148 + dy, 208 + dx, 148 + dy, 22, col); s.cap(208 + dx, 200 + dy, 208 + dx, 200 + dy, 22, col); }
  glyph(s, '0' + min / 10, 240 + dx, 112 + dy, 70, 120, 18, col);
  glyph(s, '0' + min % 10, 332 + dx, 112 + dy, 70, 120, 18, col);
  words(s, hour < 12 ? "AM" : "PM", 420 + dx, 204 + dy, 18, 28, 6, 9, col);
  snprintf(b, sizeof(b), "%04d-%02d-%02d", year, month, day);
  words(s, b, 101 + dx, 264 + dy, 20, 34, 6, 9, col);
  if (pct >= 0) {
    int len = snprintf(b, sizeof(b), "%d%%", pct);
    words(s, b, 240 - (len * 23 - 8) / 2 + dx, 322 + dy, 15, 24, 5, 8, col);
    if (charging) s.cap(140 + dx, 360 + dy, 140 + dx + 2 * pct, 360 + dy, 6, col);
  }
}
