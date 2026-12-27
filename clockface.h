// Clock page, drawn into a 128x64 1-bit canvas so it reuses the face renderer
#pragma once
#include "devices.h"

static uint8_t canvas[1024];

inline void box(int x, int y, int w, int h) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++)
      if (i >= 0 && i < 128 && j >= 0 && j < 64) canvas[j * 16 + i / 8] |= 0x80 >> (i & 7);
}
// 3x5 font: digits, '-', '%', A, P, M
inline void glyph(int x, int y, char c, int s) {
  static const uint16_t F[] = {075557,026227,071747,071717,055711,074717,074757,071111,075757,075717,000700,051245,025755,065644,057755};
  int i = c >= '0' && c <= '9' ? c - '0' : c == '-' ? 10 : c == '%' ? 11 : c == 'A' ? 12 : c == 'P' ? 13 : c == 'M' ? 14 : -1;
  if (i < 0) return;
  for (int r = 0; r < 5; r++)
    for (int k = 0; k < 3; k++)
      if (F[i] >> (14 - r * 3 - k) & 1) box(x + k * s, y + r * s, s, s);
}
inline void text(int x, int y, const char *t, int s) {
  for (; *t; t++, x += 4 * s) glyph(x, y, *t, s);
}

inline void drawClock(const DateTime &t, int pct, bool chg) {
  memset(canvas, 0, sizeof(canvas));
  char b[16];
  snprintf(b, sizeof(b), "%2d", t.hour % 12 ? t.hour % 12 : 12); text(4, 10, b, 6);
  snprintf(b, sizeof(b), "%02d", t.min);  text(55, 10, b, 6);
  if (t.sec % 2 == 0) { box(49, 19, 4, 4); box(49, 29, 4, 4); }
  text(103, 25, t.hour < 12 ? "AM" : "PM", 3);
  snprintf(b, sizeof(b), "%04d-%02d-%02d", t.year, t.month, t.day); text(8, 52, b, 2);
  if (pct >= 0) {
    // right-aligned with a 6 px margin: the burn-in shift in show() moves the
    // canvas up to +2 px right, so text flush to column 127 gets clipped
    snprintf(b, sizeof(b), "%d%%", pct); text(124 - strlen(b) * 8, 52, b, 2);
    if (chg) box(8, 64 - 1, 112 * pct / 100, 1);
  }
}
