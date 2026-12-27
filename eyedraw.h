// Face renderer (plain C++, integer only): a display list drawn row by row
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "art.h"
#ifdef ARDUINO
#include <esp_attr.h>
#define HOT IRAM_ATTR __attribute__((optimize("O2")))   // run from RAM: no flash cache misses
#else
#define HOT
#endif

enum EyeStyle : uint8_t { EYE_OPEN, EYE_HAPPY, EYE_CLOSED, EYE_SPARKLE, EYE_SPIRAL };
enum Prop : uint8_t { P_NONE, P_SHADES, P_GOGGLES, P_BOOK, P_FIREWORKS, P_TEAR, P_SWEAT, P_ZZZ, P_YAWN };

struct FaceState {
  float lid[2] = {0, 0};       // 0 open .. 1 shut (left, right)
  float tilt[2] = {0, 0};      // lid slope in px: + angry, - sad
  EyeStyle style[2] = {EYE_OPEN, EYE_OPEN};
  float gx = 0, gy = 0, raise = 0;
  float lx = 0, ly = 0;        // where the irises look, in px
  float brow[2] = {0, 0};      // extra brow height, + is lower
  float browRot[2] = {0, 0};   // tilt: px the screen-edge end rises (and the inner end drops)
  float rot = 0;               // degrees the eyes tip outwards at the top
  bool shimmer = false;        // trembling highlights
  float spec = 1, zoom = 1;    // highlight size, eye size
  float drop = 0;              // prop position: 0 above the screen .. 1 in place
  bool blush = false;
  Prop prop = P_NONE;
};

// ---- colours ----
static HOT uint16_t mix565(uint16_t a, uint16_t b, int k) {   // k: 0..32 towards b
  uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81F, y = (b | (uint32_t)b << 16) & 0x07E0F81F;
  uint32_t r = ((x * (32 - k) + y * k) >> 5) & 0x07E0F81F;
  return r | r >> 16;
}
const uint16_t C_LINE = 0xAD55, C_DIM = 0x528A, C_HI = 0xEF7D, C_PINK = 0xD2F2, C_BLUE = 0x5D9F,
               C_GREY = 0x8410, C_LENS = 0x2146, C_GOLD = 0xFE60;
static uint16_t lut[7][32];
static int32_t lutTint = -1;
static void buildLut(uint16_t tint) {          // 0xFFFF = the artwork's browns
  if (lutTint == tint) return;
  lutTint = tint;
  bool orig = tint == 0xFFFF;
  uint16_t deep = orig ? 0x3020 : mix565(0, tint, 8);          // upper iris
  uint16_t base[7] = {0, deep,
                      orig ? (uint16_t)0x9B48 : mix565(0, tint, 22),
                      orig ? (uint16_t)0xE48B : tint, C_HI, 0, C_DIM};
  base[5] = base[2];                         // shadow and lashes = darker lower iris
  for (int r = 0; r < 7; r++)
    for (int a = 0; a < 32; a++)
      lut[r][a] = r >= 5 ? base[r] : mix565(deep, base[r], a * 32 / 31);
}

// ---- display list ----
enum Kind : uint8_t { K_SPRITE, K_LID, K_OVAL, K_RING, K_STAR, K_LINE, K_BOX, K_CAP };
struct Prim {
  uint8_t kind, part;          // ring: 0 all, 1 top, 2 bottom
  int16_t x, y, a, b, t;       // meaning depends on kind
  uint16_t color;
  const Sprite *spr;
  int16_t cs, sn;              // sprite inverse rotate + scale, Q14
  const Sprite *mask;          // only draw where this sprite is, offset by mx,my
  int16_t mx, my;
  int16_t x0, y0, x1, y1;      // bounding box
};
struct Scene {
  static const int MAX = 200;
  Prim p[MAX];
  int n = 0;
  Prim &add(Kind k, int bx0, int by0, int bx1, int by1) {
    Prim &q = p[n < MAX - 1 ? n++ : n];
    memset(&q, 0, sizeof(q));
    q.kind = k; q.x0 = bx0; q.y0 = by0; q.x1 = bx1; q.y1 = by1;
    return q;
  }
  Prim &sprite(const Sprite &s, int x, int y, int slope, float deg = 0, float zoom = 1) {
    int e = (slope < 0 ? -slope : slope) * s.w / 512 + 1;
    int16_t cs = lroundf(cosf(deg * 0.0174533f) * 16384 / zoom), sn = lroundf(sinf(deg * 0.0174533f) * 16384 / zoom);
    int g = (sn || cs != 16384) ? (s.w + s.h) * (sn < 0 ? -sn : sn) / 32768 + (int)(s.w * fabsf(zoom - 1)) + 2 : 0;
    Prim &q = add(K_SPRITE, x - g, y - e - g, x + s.w + g, y + s.h + e + g);
    q.spr = &s; q.x = x; q.y = y; q.t = slope; q.cs = cs; q.sn = sn;
    return q;
  }
  void lid(int cx, int half, int top, int base, int slope) {
    Prim &q = add(K_LID, cx - half - 4, top - 4, cx + half + 4, top + 180);
    q.x = cx; q.a = half; q.y = base; q.t = slope; q.b = top;
  }
  void oval(int cx, int cy, int rx, int ry, uint16_t c) {
    Prim &q = add(K_OVAL, cx - rx - 1, cy - ry, cx + rx + 1, cy + ry);
    q.x = cx; q.y = cy; q.a = rx; q.b = ry; q.color = c;
  }
  void ring(int cx, int cy, int rx, int ry, int th, uint16_t c, int part = 0) {
    Prim &q = add(K_RING, cx - rx - 1, cy - ry, cx + rx + 1, cy + ry);
    q.x = cx; q.y = cy; q.a = rx; q.b = ry; q.t = th; q.color = c; q.part = part;
  }
  void star(int cx, int cy, int r, uint16_t c) {
    Prim &q = add(K_STAR, cx - r - 1, cy - r, cx + r + 1, cy + r);
    q.x = cx; q.y = cy; q.a = r; q.color = c;
  }
  void line(int ax, int ay, int bx, int by, int th, uint16_t c) {
    int h = th / 2 + 1;
    Prim &q = add(K_LINE, (ax < bx ? ax : bx) - h, (ay < by ? ay : by) - h, (ax > bx ? ax : bx) + h, (ay > by ? ay : by) + h);
    q.x = ax; q.y = ay; q.a = bx; q.b = by; q.t = th; q.color = c;
  }
  void cap(int ax, int ay, int bx, int by, int th, uint16_t c) {   // round-ended stroke
    int h = th / 2 + 1;
    Prim &q = add(K_CAP, (ax < bx ? ax : bx) - h, (ay < by ? ay : by) - h, (ax > bx ? ax : bx) + h, (ay > by ? ay : by) + h);
    q.x = ax; q.y = ay; q.a = bx; q.b = by; q.t = th; q.color = c;
  }
  void box(int x, int y, int w, int h, uint16_t c) { add(K_BOX, x, y, x + w, y + h).color = c; }
};

// ---- scene construction (t = milliseconds) ----
static void buildScene(Scene &s, const FaceState &f, uint32_t t) {
  s.n = 0;
  int gx = lroundf(f.gx), gy = lroundf(f.gy);
  for (int i = 0; i < 2; i++) {
    int side = i ? 1 : -1;
    const Sprite &eye = i ? EYE_R : EYE_L;
    int cx = (i ? 350 : 130) + gx, cy = 250 + gy;
    int slope = lroundf(-side * f.tilt[i] * 256 / (eye.w / 2));
    EyeStyle st = f.style[i];
    if (st == EYE_HAPPY) { s.ring(cx, cy + 40, 72, 68, 18, lut[5][31], 1); continue; }
    if (st == EYE_CLOSED || (st == EYE_OPEN && f.lid[i] > 0.85f)) { s.ring(cx, cy - 8, 78, 48, 14, lut[5][31], 2); continue; }
    if (st == EYE_SPIRAL) {
      float px = cx, py = cy;                              // continuous rotating spiral
      for (int k = 1; k < 30; k++) {
        float ang = side * (k * 0.5f - (t % 900) * 0.006981f), r = k * 2.6f;
        float nx = cx + cosf(ang) * r, ny = cy + sinf(ang) * r;
        s.line(lroundf(px), lroundf(py), lroundf(nx), lroundf(ny), 9, lut[3][31]);
        px = nx; py = ny;
      }
      continue;
    }
    int top = cy - eye.h / 2;
    float deg = side * f.rot, z = f.zoom;
    int left = cx - eye.w / 2;
    int wx = left + lroundf(f.lx * 0.25f), wy = top + lroundf(f.ly * 0.5f);
    int ix = left + lroundf(f.lx * 0.55f), iy = top + lroundf(f.ly * 0.8f);
    const Sprite &white = i ? EYE_RI : EYE_LI;
    s.sprite(white, wx, wy, 0, deg, z);
    Prim &iris = s.sprite(i ? EYE_RI_IRIS : EYE_LI_IRIS, ix, iy, 0, deg, z);
    iris.mask = &white; iris.mx = ix - wx; iris.my = iy - wy;
    // highlights: offsets from the eye centre, scaled and tipped with the eye
    static const int8_t HL[2][4] = {{-6, -24, -9, 37}, {-34, -22, -46, 35}};
    float cs = cosf(deg * 0.0174533f) * z, sn = sinf(deg * 0.0174533f) * z;
    int jx = f.shimmer ? lroundf(sinf(t * 0.008f) * 2.0f) : 0;
    int jy = f.shimmer ? lroundf(cosf(t * 0.008f) * 1.5f) : 0;
    int grow = f.shimmer ? lroundf(sinf(t * 0.005f) * 2) : 0;
    for (int k = 0; k < 2; k++) {
      int ox = HL[i][k * 2], oy = HL[i][k * 2 + 1];
      int hx = cx + lroundf(ox * cs - oy * sn) + (k ? -jx : jx);
      int hy = cy + lroundf(ox * sn + oy * cs) + (k ? -jy : jy);
      float size = f.spec * z;
      if (k) s.oval(hx, hy, lroundf((7 + grow / 2) * size), lroundf((7 + grow / 2) * size), C_HI);
      else s.oval(hx, hy, lroundf((23 + i + grow) * size), lroundf((25 + i + grow) * size), C_HI);
    }
    int brim = f.ly > 0 ? lroundf(f.ly * 0.75f) : 0;   // shadow follows a downward look
    s.sprite(eye, cx - eye.w / 2, top + brim, 0, deg);
    int sag = f.ly > 0 ? lroundf(f.ly * 0.6f) : 0;     // lower lids follow a downward look
    s.sprite(i ? EYE_R_LOW : EYE_L_LOW, cx - eye.w / 2, top + sag, 0, deg);
    if (st == EYE_SPARKLE) {
      int p = (t / 140) % 2 * 5;
      s.star(cx + side * 90, cy - 72, 22 + p, C_GOLD);
      s.star(cx + side * 98, cy + 40, 18 - p, C_GOLD);
    }
    if (f.lid[i] > 0.01f || fabsf(f.tilt[i]) > 0.5f)
      s.lid(cx, eye.w / 2, top, top + lroundf(f.lid[i] * eye.h) + (fabsf(f.tilt[i]) > 0.5f ? 14 : 0), slope);
  }
  for (int i = 0; i < 2; i++) {                          // brows last, so lids never clip them
    const Sprite &brow = i ? BROW_R : BROW_L;
    int slope = lroundf(-(i ? 1 : -1) * f.tilt[i] * 256 / (EYE_L.w / 2));
    int tip = lroundf((i ? -1 : 1) * f.browRot[i] * 256 / (brow.w / 2));
    s.sprite(brow, (i ? 350 : 130) + gx - brow.w / 2, 250 + gy - 133 + lroundf(f.raise + f.brow[i]), slope * 7 / 10 + tip);
  }
  if (f.blush) { s.oval(96, 338, 34, 11, C_PINK); s.oval(384, 338, 34, 11, C_PINK); }

  int y = 250 - lroundf((1 - f.drop) * 330);             // glasses slide in from the top
  switch (f.prop) {
    case P_SHADES:
      for (int cx = 130; cx <= 350; cx += 220) {
        s.oval(cx, y, 98, 70, C_LINE); s.oval(cx, y, 90, 62, C_LENS);
        s.line(cx - 55, y + 5, cx - 20, y - 38, 12, C_HI); s.line(cx - 30, y + 18, cx - 10, y - 6, 6, C_HI);
      }
      s.line(226, y - 18, 254, y - 18, 10, C_LINE);
      s.line(32, y - 14, 6, y - 34, 10, C_LINE); s.line(448, y - 14, 474, y - 34, 10, C_LINE);
      break;
    case P_GOGGLES:
      for (int cx = 130; cx <= 350; cx += 220) s.ring(cx, y, 108, 88, 13, C_BLUE);
      s.line(222, y - 12, 258, y - 12, 12, C_BLUE);
      s.line(463, y - 120, 463, y + 85, 16, C_GOLD); s.line(463, y + 85, 420, y + 115, 16, C_GOLD);
      s.line(420, y + 115, 300, y + 115, 16, C_GOLD);
      for (int k = 0; k < 6; k++) {                      // bubbles
        int by = 378 - (int)((t / 6 + k * 67) % 320), bx = 30 + k * 83 + (int)lroundf(sinf(t / 300.0f + k) * 9);
        s.ring(bx, by, 7 + k % 3 * 3, 7 + k % 3 * 3, 3, C_BLUE);
      }
      break;
    case P_BOOK:
      for (int cx = 130; cx <= 350; cx += 220) s.ring(cx, y, 100, 92, 8, C_LINE);
      s.line(228, y - 20, 252, y - 20, 8, C_LINE);
      s.box(88, 356, 148, 24, C_HI); s.box(244, 356, 148, 24, C_HI);
      for (int k = 0; k < 2; k++) {
        s.box(102, 361 + k * 9, 120, 3, C_GREY); s.box(258, 361 + k * 9, 120, 3, C_GREY);
      }
      break;
    case P_FIREWORKS:
      for (int k = 0; k < 3; k++) {
        uint32_t age = (t + k * 370) % 1100;
        int r = 8 + age / 13, cx = k == 0 ? 90 : k == 1 ? 240 : 390, cy = k == 1 ? 72 : 96;
        uint16_t c = k == 0 ? C_PINK : k == 1 ? C_GOLD : C_BLUE;
        int dot = age < 800 ? 6 : 3;
        for (int j = 0; j < 8; j++) {
          float ang = j * 0.7854f;
          s.oval(cx + lroundf(cosf(ang) * r * 0.75f), cy + lroundf(sinf(ang) * r * 0.55f), dot, dot, c);
        }
      }
      break;
    case P_TEAR: {
      int fall = (t / 7) % 110;
      s.oval(68 + gx, 300 + fall, 11, 15, C_BLUE);
      s.line(68 + gx, 276 + fall, 68 + gx, 296 + fall, 8, C_BLUE);
      break;
    }
    case P_SWEAT:
      s.oval(455, 150 + (int)(t / 18 % 40), 13, 18, C_BLUE);
      s.line(455, 120 + (int)(t / 18 % 40), 455, 145 + (int)(t / 18 % 40), 8, C_BLUE);
      break;
    case P_YAWN: {
      int open = lroundf(f.drop * 24);                   // mouth opens and closes
      if (open > 3) { s.oval(240 + gx, 356, 14 + open / 3, open, lut[5][31]); s.oval(240 + gx, 357, 8 + open / 3, open - 5 > 0 ? open - 5 : 1, 0); }
      s.oval(52 + gx, 292, 6, 9, C_BLUE);                // sleepy tear
      break;
    }
    case P_ZZZ:
      for (int k = 0; k < (int)(t / 700 % 4); k++) {
        int zx = 334 + k * 34, zy = 82 - k * 18, z = 16 + k * 7;
        s.line(zx, zy, zx + z, zy, 4 + k, C_LINE); s.line(zx + z, zy, zx, zy + z, 4 + k, C_LINE);
        s.line(zx, zy + z, zx + z, zy + z, 4 + k, C_LINE);
      }
      break;
    default: break;
  }
}

// move everything together (burn-in protection)
static void shiftScene(Scene &s, int dx, int dy) {
  for (int i = 0; i < s.n; i++) {
    Prim &q = s.p[i];
    q.x += dx; q.y += dy; q.x0 += dx; q.x1 += dx; q.y0 += dy; q.y1 += dy;
    if (q.kind == K_LINE || q.kind == K_CAP) { q.a += dx; q.b += dy; }   // second end point
    if (q.kind == K_LID) q.b += dy;                                     // top of the eye
  }
}

// ---- rasteriser ----
static HOT uint32_t isqrt32(uint32_t v) {
  uint32_t r = 0, bit = 1u << 30;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
    bit >>= 2;
  }
  return r;
}
// span in 1/16 px with anti-aliased ends, clipped to [cl, cr)
static HOT void span16(uint16_t *row, int x0, int x1, uint16_t c, int cl, int cr) {
  if (x0 < cl * 16) x0 = cl * 16;
  if (x1 > cr * 16) x1 = cr * 16;
  if (x1 <= x0) return;
  int a = x0 >> 4, b = x1 >> 4;
  if (a == b) { row[a] = mix565(row[a], c, (x1 - x0) * 2); return; }
  if (x0 & 15) { row[a] = mix565(row[a], c, (16 - (x0 & 15)) * 2); a++; }
  for (int x = a; x < b; x++) row[x] = c;
  if (x1 & 15) row[b] = mix565(row[b], c, (x1 & 15) * 2);
}
static HOT int half16(int dy2, int rx, int ry) {   // dy2 = twice the distance from the centre row
  int v = 4 * ry * ry - dy2 * dy2;
  return v <= 0 ? -1 : (int)(rx * isqrt32((uint32_t)v << 6) / ry);
}

static HOT void drawPrim(uint16_t *row, int y, const Prim &q, int cl, int cr) {
  int dy2 = 2 * (y - q.y) + 1;
  switch (q.kind) {
    case K_SPRITE: {
      const Sprite &s = *q.spr;
      auto put = [&](int x, int sx, int sy) {
        uint16_t v = s.px[sy * s.w + sx];
        int total = v & 31;
        if (q.mask && total) {
          int ax = sx + q.mx, ay = sy + q.my;
          total = (unsigned)ax < (unsigned)q.mask->w && (unsigned)ay < (unsigned)q.mask->h
                    ? total * (q.mask->px[ay * q.mask->w + ax] & 31) / 31 : 0;
        }
        if (!total) return;
        uint16_t c = lut[v >> 10][(v >> 5) & 31];
        row[x] = total == 31 ? c : mix565(row[x], c, total);
      };
      if (q.sn || q.cs != 16384) {                // rotated / scaled about the sprite's centre
        int dy = y - (q.y + s.h / 2), dx = cl - (q.x + s.w / 2);
        int32_t u = dx * q.cs + dy * q.sn + s.w * 8192, v = -dx * q.sn + dy * q.cs + s.h * 8192;
        for (int x = cl; x < cr; x++, u += q.cs, v -= q.sn) {
          int sx = u >> 14, sy = v >> 14;
          if ((unsigned)sx < (unsigned)s.w && (unsigned)sy < (unsigned)s.h) put(x, sx, sy);
        }
        break;
      }
      int from = cl > q.x ? cl - q.x : 0, to = cr - q.x < s.w ? cr - q.x : s.w;
      if (!q.t) {                                 // only the part of this row that has pixels
        int sy = y - q.y;
        if ((unsigned)sy >= (unsigned)s.h) break;
        if (from < s.span[sy * 2]) from = s.span[sy * 2];
        if (to > s.span[sy * 2 + 1]) to = s.span[sy * 2 + 1];
      }
      int acc = q.t * (from - s.w / 2);
      for (int i = from; i < to; i++, acc += q.t) {
        int sy = y - q.y - ((acc + 128) >> 8);
        if ((unsigned)sy >= (unsigned)s.h) continue;
        put(q.x + i, i, sy);
      }
      break;
    }
    case K_LID: {                                 // black above the lid line, then the lash
      int from = q.x - q.a - 4, to = q.x + q.a + 4;
      if (from < cl) from = cl;
      if (to > cr) to = cr;
      int acc = q.t * (from - q.x);
      for (int x = from; x < to; x++, acc += q.t) {
        int line = q.y + (acc >> 8);
        if (y < line) { if (y >= q.b - 4) row[x] = 0; }
        else if (y < line + 9 && x >= q.x - q.a + 8 && x < q.x + q.a - 8) row[x] = lut[5][31];
      }
      break;
    }
    case K_OVAL: {
      int w = half16(dy2, q.a, q.b);
      if (w > 0) span16(row, q.x * 16 - w, q.x * 16 + w, q.color, cl, cr);
      break;
    }
    case K_RING: {
      if (q.part == 1 && y > q.y - q.b * 3 / 10) break;
      if (q.part == 2 && y < q.y + q.b * 3 / 10) break;
      int o = half16(dy2, q.a, q.b);
      if (o <= 0) break;
      int in = half16(dy2, q.a - q.t, q.b - q.t), c = q.x * 16;
      if (in <= 0) span16(row, c - o, c + o, q.color, cl, cr);
      else { span16(row, c - o, c - in, q.color, cl, cr); span16(row, c + in, c + o, q.color, cl, cr); }
      break;
    }
    case K_STAR: {
      int d = dy2 < 0 ? -dy2 : dy2, u = d * 128 / q.a;       // 0..256
      if (u >= 256) break;
      int w = q.a * (u < 64 ? 256 - 3 * u : (256 - u) / 3) / 16;
      span16(row, q.x * 16 - w, q.x * 16 + w, q.color, cl, cr);
      break;
    }
    case K_LINE: {                                // thick segment with square ends
      int h = q.t / 2, dx = q.a - q.x, dy = q.b - q.y;
      if (dy == 0) { if (y >= q.y - h && y < q.y - h + q.t) span16(row, (q.x - h) * 16, (q.a + h) * 16, q.color, cl, cr); break; }
      int lo = dy > 0 ? q.y : q.b, hi = dy > 0 ? q.b : q.y;
      if (y < lo - h || y >= hi + h) break;
      int yc = y < lo ? lo : y > hi ? hi : y;
      int xc = q.x * 16 + (int)((int32_t)(yc - q.y) * dx * 16 / dy);
      int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
      int len = isqrt32(adx * adx + ady * ady);
      int w = q.t * 8 * len / ady;
      if (w > (adx + q.t) * 8) w = (adx + q.t) * 8;
      span16(row, xc - w, xc + w, q.color, cl, cr);
      break;
    }
    case K_CAP: {                                 // convex: one span covering both ends and the body
      int r = q.t * 8, py = y * 16 + 8, lo = 1 << 20, hi = -(1 << 20);
      int ax = q.x * 16, ay = q.y * 16, bx = q.a * 16, by = q.b * 16;
      auto take = [&](int x0, int x1) { if (x0 < lo) lo = x0; if (x1 > hi) hi = x1; };
      for (int e = 0; e < 2; e++) {
        int d = py - (e ? by : ay), v = r * r - d * d;
        if (v > 0) { int w = isqrt32(v); take((e ? bx : ax) - w, (e ? bx : ax) + w); }
      }
      int dx = bx - ax, dy = by - ay, len = isqrt32((uint32_t)(dx / 4) * (dx / 4) + (uint32_t)(dy / 4) * (dy / 4)) * 4;
      if (len) {
        int nx = -dy * r / len, ny = dx * r / len;
        int vx[4] = {ax + nx, bx + nx, bx - nx, ax - nx}, vy[4] = {ay + ny, by + ny, by - ny, ay - ny};
        for (int i = 0; i < 4; i++) {
          int j = (i + 1) & 3;
          if (vy[i] == vy[j] || (py < vy[i] && py < vy[j]) || (py > vy[i] && py > vy[j])) continue;
          int x = vx[i] + (int)((int32_t)(py - vy[i]) * (vx[j] - vx[i]) / (vy[j] - vy[i]));
          take(x, x);
        }
      }
      if (hi > lo) span16(row, lo, hi, q.color, cl, cr);
      break;
    }
    case K_BOX: span16(row, q.x0 * 16, q.x1 * 16, q.color, cl, cr); break;
  }
}

// render columns [x0, x1) of screen row y into line[x0..x1)
static HOT void renderRow(uint16_t *line, int y, int x0, int x1, const Scene &s) {
  memset(line + x0, 0, (x1 - x0) * 2);
  for (int i = 0; i < s.n; i++) {
    const Prim &q = s.p[i];
    if (y < q.y0 || y >= q.y1 || q.x1 <= x0 || q.x0 >= x1) continue;
    drawPrim(line, y, q, x0, x1);
  }
}

// ---- dirty rectangles: only what changed gets sent ----
const int FACE_Y0 = 30, FACE_Y1 = 460;
struct Rect { int x0, y0, x1, y1; };
struct Dirty {
  Rect r[8];
  int n = 0;
  void add(int x0, int y0, int x1, int y1) {
    Rect a = {x0 < 0 ? 0 : x0 & ~1, y0 < FACE_Y0 ? FACE_Y0 : y0 & ~1,
              x1 > 480 ? 480 : (x1 + 1) & ~1, y1 > FACE_Y1 ? FACE_Y1 : (y1 + 1) & ~1};
    if (a.x1 <= a.x0 || a.y1 <= a.y0) return;
    for (int i = 0; i < n;) {                     // absorb overlapping rectangles
      Rect &b = r[i];
      if (a.y0 <= b.y1 && b.y0 <= a.y1) {          // same rows: send together, so eyes move as one
        if (b.x0 < a.x0) a.x0 = b.x0;
        if (b.y0 < a.y0) a.y0 = b.y0;
        if (b.x1 > a.x1) a.x1 = b.x1;
        if (b.y1 > a.y1) a.y1 = b.y1;
        b = r[--n]; i = 0;
      } else i++;
    }
    if (n == 8) { Rect &b = r[0]; b = {0, FACE_Y0, 480, FACE_Y1}; n = 1; return; }
    r[n++] = a;
  }
  void diff(const Scene &now, const Scene &old) {
    for (int i = 0; i < now.n || i < old.n; i++) {
      if (i < now.n && i < old.n && !memcmp(&now.p[i], &old.p[i], sizeof(Prim))) continue;
      if (i < now.n) add(now.p[i].x0, now.p[i].y0, now.p[i].x1, now.p[i].y1);
      if (i < old.n) add(old.p[i].x0, old.p[i].y0, old.p[i].x1, old.p[i].y1);
    }
  }
};
