// On-screen volume / brightness bar, drawn below the face
#pragma once
#include "board.h"

inline void overlayClear(Amoled &d) { d.fillRect(0, 384, 480, 64, 0); }

// steps: 0-10. speaker=false draws a sun (brightness)
inline void overlayDraw(Amoled &d, bool speaker, int steps, bool muted) {
  overlayClear(d);
  uint16_t c = muted ? 0xF800 : 0xFFFF;
  if (speaker) {
    d.fillRect(100, 408, 10, 16, c);
    for (int i = 0; i < 8; i++) d.fillRect(110 + i * 2, 408 - i * 2, 2, 16 + i * 4, c);
    if (muted) for (int i = 0; i < 10; i++) {          // red X
      d.fillRect(130 + i * 2, 406 + i * 2, 4, 2, c);
      d.fillRect(148 - i * 2, 406 + i * 2, 4, 2, c);
    }
  } else {
    d.fillRect(108, 408, 16, 16, c);
    const int8_t r[8][2] = {{-12,0},{12,0},{0,-12},{0,12},{-8,-8},{8,-8},{-8,8},{8,8}};
    for (auto &p : r) d.fillRect(114 + p[0] + (p[0] > 0 ? 2 : 0), 414 + p[1] + (p[1] > 0 ? 2 : 0), 4, 4, c);
  }
  for (int i = 0; i < 10; i++) {
    bool on = i < steps && !muted;
    d.fillRect(164 + i * 22, on ? 402 : 412, 16, on ? 28 : 8, on ? 0xFFFF : 0x4208);
  }
}
