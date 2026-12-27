// Hardware layer for Waveshare ESP32-C6-Touch-AMOLED-2.16
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define WHITE 1

const uint8_t  BRIGHTNESS = 0xA0;    // 0-255

class Amoled {
  static const int PANEL = 480, BAND = 16, ART_H = 240;   // 3.75x: 480x240
  static const int OY = (PANEL - ART_H) / 2;
  static int scaled(int v) { return v * 15 / 4; }
  esp_lcd_panel_io_handle_t io = nullptr;
  SemaphoreHandle_t done = nullptr;
  uint16_t *buf[2] = {nullptr, nullptr};          // ping-pong band buffers
  const uint8_t *bmp = nullptr;
  int bx = 0, by = 0, lastTop = 0, lastBottom = PANEL;
  // What the panel currently shows, so unchanged rows can be skipped. Compared
  // by content, not pointer: the clock redraws the same canvas every 500 ms.
  uint8_t shown[SCREEN_WIDTH * SCREEN_HEIGHT / 8] = {};
  int shownBx = 0, shownBy = 0;
  uint16_t shownEye = 0;
  bool shownValid = false;                        // false after begin(), sleep(), blank

  static bool onDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *ctx) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &woken);
    return woken == pdTRUE;
  }
  static void pmicWrite(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(0x34); Wire.write(reg); Wire.write(val); Wire.endTransmission();
  }
  static uint8_t pmicRead(uint8_t reg) {
    Wire.beginTransmission(0x34); Wire.write(reg); Wire.endTransmission(false);
    Wire.requestFrom(0x34, 1);
    return Wire.read();
  }
  void cmd(uint8_t c, const void *data = nullptr, size_t len = 0) {
    esp_lcd_panel_io_tx_param(io, 0x02000000 | (c << 8), data, len);
  }
  void cmd1(uint8_t c, uint8_t v) { cmd(c, &v, 1); }
  void window(uint8_t c, int a, int b) {
    uint8_t d[] = {uint8_t(a >> 8), uint8_t(a), uint8_t(b >> 8), uint8_t(b)};
    cmd(c, d, 4);
  }
  // Panel rows [y, y + rows) of the current bitmap into one band buffer.
  // xs/xe: panel x range of each source column for the current bx (3-4 px blocks,
  // the inverse of the px * 4 / 15 mapping), clamped to the panel.
  void fillBand(uint16_t *b, int y, int rows, const int16_t *xs, const int16_t *xe) {
    memset(b, 0, PANEL * rows * 2);
    if (!bmp) return;
    const uint16_t c = __builtin_bswap16(ink);
    for (int r = 0; r < rows; r++) {
      int py = y + r - OY - scaled(by);
      if (py < 0 || py >= ART_H) continue;
      const uint8_t *src = bmp + (py * 4 / 15) * (SCREEN_WIDTH / 8);
      uint16_t *row = b + r * PANEL;
      for (int sx = 0; sx < SCREEN_WIDTH; sx++)
        if (pgm_read_byte(src + sx / 8) & (0x80 >> (sx & 7)))
          for (int x = xs[sx]; x < xe[sx]; x++) row[x] = c;
    }
  }
  // Queue one band; 0x2C opens the RAMWR, 0x3C continues it
  void sendBand(const uint16_t *b, int rows, uint32_t write = 0x3C) {
    esp_lcd_panel_io_tx_color(io, 0x32000000 | (write << 8), b, PANEL * rows * 2);
  }

public:
  void (*between)() = nullptr;                   // same task, runs while a frame is sent
  uint32_t paintUs = 0;                          // drawing time, for "perf"
  uint16_t eyeColor = 0xFFFF;                    // iris tint, 0xFFFF = original
  static const uint16_t ink = 0xDEFB;            // light grey for the clock and pixel art

  // panel coordinates, keep all four even
  void fillRect(int x, int y, int w, int h, uint16_t color) {
    window(0x2A, x, x + w - 1);
    window(0x2B, y, y + h - 1);
    uint32_t write = 0x2C;
    for (int left = w * h; left > 0;) {
      int n = min(left, PANEL * BAND);
      for (int i = 0; i < n; i++) buf[0][i] = __builtin_bswap16(color);
      esp_lcd_panel_io_tx_color(io, 0x32000000 | (write << 8), buf[0], n * 2);
      xSemaphoreTake(done, portMAX_DELAY);
      write = 0x3C; left -= n;
    }
  }

  bool begin() {
    // Panel power/reset is the AXP2101 ALDO3 rail
    pmicWrite(0x94, 28);                         // 3.3 V
    uint8_t en = pmicRead(0x90);
    pmicWrite(0x90, en | 0x04);  delay(100);
    pmicWrite(0x90, en & ~0x04); delay(100);
    pmicWrite(0x90, en | 0x04);  delay(100);

    spi_bus_config_t bus = {};
    bus.sclk_io_num = 0;
    bus.data0_io_num = 1; bus.data1_io_num = 2;
    bus.data2_io_num = 3; bus.data3_io_num = 4;
    bus.max_transfer_sz = PANEL * BAND * 2;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

    done = xSemaphoreCreateBinary();
    buf[0] = (uint16_t *)heap_caps_malloc(PANEL * BAND * 2, MALLOC_CAP_DMA);
    buf[1] = (uint16_t *)heap_caps_malloc(PANEL * BAND * 2, MALLOC_CAP_DMA);
    if (!done || !buf[0] || !buf[1]) return false;

    esp_lcd_panel_io_spi_config_t cfg = {};
    cfg.cs_gpio_num = 15;
    cfg.dc_gpio_num = -1;
    cfg.spi_mode = 0;
    cfg.pclk_hz = 40000000;
    cfg.trans_queue_depth = 1;
    cfg.lcd_cmd_bits = 32;
    cfg.lcd_param_bits = 8;
    cfg.flags.quad_mode = true;
    cfg.on_color_trans_done = onDone;
    cfg.user_ctx = done;
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &cfg, &io) != ESP_OK) return false;

    // Init sequence from Waveshare's example BSP
    cmd(0x11); delay(600);
    cmd1(0xFE, 0x20); cmd1(0x19, 0x10); cmd1(0x1C, 0xA0); cmd1(0xFE, 0x00);
    cmd1(0xC4, 0x80); cmd1(0x3A, 0x55); cmd1(0x35, 0x00);
    cmd1(0x36, 0x30);                            // orientation
    cmd1(0x53, 0x20); cmd1(0x51, BRIGHTNESS); cmd1(0x63, 0xFF);
    cmd(0x29); delay(100);
    return true;
  }

  void brightness(uint8_t v) { cmd1(0x51, v); }
  void sleep(bool on) {
    if (on) { cmd(0x28); cmd(0x10); delay(120); }
    else    { cmd(0x11); delay(120); fillRect(0, 0, PANEL, PANEL, 0); cmd(0x29); }
    shownValid = false;                  // panel RAM may not survive display-off: redraw everything next time
  }

  // wipe the face area when switching between vector eyes and bitmaps
  void clearFace() { fillRect(0, 30, PANEL, 430, 0); shownValid = false; }

  // repaint a rectangle (all coordinates even); paint() fills one 480 px line
  template <class F> void renderRect(int x0, int y0, int x1, int y1, F paint) {
    static uint16_t line[PANEL];
    int w = x1 - x0;
    window(0x2A, x0, x1 - 1);
    window(0x2B, y0, y1 - 1);
    for (int y = y0, k = 0; y < y1; y += BAND, k++) {
      int rows = min(BAND, y1 - y);
      uint16_t *b = buf[k & 1];
      uint32_t start = micros();
      for (int r = 0; r < rows; r++) {
        paint(line, y + r);
        for (int i = 0; i < w; i++) b[r * w + i] = __builtin_bswap16(line[x0 + i]);
      }
      paintUs += micros() - start;
      if (between && (k & 1)) between();
      if (k) xSemaphoreTake(done, portMAX_DELAY);
      esp_lcd_panel_io_tx_color(io, 0x32000000 | ((k ? 0x3C : 0x2C) << 8), b, w * rows * 2);
    }
    xSemaphoreTake(done, portMAX_DELAY);
    shownValid = false;
  }

  void clearDisplay() { bmp = nullptr; }

  // The sketch draws one full-screen bitmap per frame, so just remember it
  void drawBitmap(int x, int y, const uint8_t *b, int, int, int) { bmp = b; bx = x; by = y; }

  void display() {
    int top = bmp ? constrain(OY + scaled(by), 0, PANEL) : 0;
    int bottom = bmp ? constrain(OY + scaled(by) + ART_H, 0, PANEL) : PANEL;

    // Full redraw when geometry, color or validity changed; otherwise only the
    // source rows whose bytes differ from what the panel already shows
    bool full = !shownValid || !bmp || bx != shownBx || by != shownBy || eyeColor != shownEye;
    int y0, y1;
    if (full) {
      y0 = min(top, lastTop) & ~1;
      y1 = (max(bottom, lastBottom) + 1) & ~1;
      lastTop = top; lastBottom = bottom;
    } else {
      int r0 = SCREEN_HEIGHT, r1 = -1;
      for (int r = 0; r < SCREEN_HEIGHT; r++) {
        const uint8_t *a = bmp + r * (SCREEN_WIDTH / 8);
        for (int i = 0; i < SCREEN_WIDTH / 8; i++)
          if (pgm_read_byte(a + i) != shown[r * (SCREEN_WIDTH / 8) + i]) {
            if (r < r0) r0 = r;
            r1 = r;                               // scanning top-down: the last hit wins
            break;
          }
      }
      if (r1 < 0) return;                         // panel already shows this exact frame
      y0 = (OY + (15 * r0 + 3) / 4) & ~1;         // source row r spans panel rows [(15r+3)/4, (15(r+1)+3)/4)
      y1 = (OY + (15 * (r1 + 1) + 3) / 4 + 1) & ~1;
    }
    if (y1 <= y0) return;

    // Panel x range of every source column for this frame's x offset
    int16_t xs[SCREEN_WIDTH], xe[SCREEN_WIDTH];
    for (int sx = 0; sx < SCREEN_WIDTH; sx++) {
      xs[sx] = constrain(scaled(bx) + (15 * sx + 3) / 4, 0, PANEL);
      xe[sx] = constrain(scaled(bx) + (15 * (sx + 1) + 3) / 4, 0, PANEL);
    }

    window(0x2A, 0, PANEL - 1);
    window(0x2B, y0, y1 - 1);

    // Ping-pong: fill band k+1 into the other buffer while band k DMA-transfers
    int h = y1 - y0, nb = (h + BAND - 1) / BAND, rows = min(BAND, h);
    fillBand(buf[0], y0, rows, xs, xe);
    sendBand(buf[0], rows, 0x2C);                 // first band opens the RAMWR
    for (int k = 1; k < nb; k++) {
      rows = min(BAND, h - k * BAND);
      uint16_t *b = buf[k & 1];
      fillBand(b, y0 + k * BAND, rows, xs, xe);
      xSemaphoreTake(done, portMAX_DELAY);        // band k-1 finished, so its buffer is free
      sendBand(b, rows);
    }
    xSemaphoreTake(done, portMAX_DELAY);          // last band: never return with DMA in flight

    if (bmp) memcpy(shown, bmp, sizeof(shown));   // ESP32 maps flash, so PROGMEM sources work too
    shownBx = bx; shownBy = by; shownEye = eyeColor; shownValid = bmp != nullptr;
  }
};

// ---- CST9220 capacitive touch ----
inline void touchBegin() {
  pinMode(11, OUTPUT);
  digitalWrite(11, LOW);  delay(100);
  digitalWrite(11, HIGH); delay(200);
}

// 1 = finger down, 0 = the chip says it lifted, -1 = no news
static uint8_t touchRaw[10];
inline int touchRead(int &x, int &y) {
  uint8_t *d = touchRaw;
  memset(d, 0, 10);
  Wire.beginTransmission(0x5A);
  Wire.write(0xD0); Wire.write(0x00);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x5A, 10) != 10) return -1;
  Wire.readBytes(d, 10);
  if (d[6] != 0xAB) return -1;
  if (!(d[5] & 0x7F) || (d[0] & 0x0F) != 0x06) return 0;
  x = (d[2] << 4) | (d[3] & 0x0F);
  y = (d[1] << 4) | (d[3] >> 4);
  return 1;
}
