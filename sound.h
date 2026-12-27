// ES8311 speaker output; effects are synthesised in a background task
#pragma once
#include <ESP_I2S.h>
#include "devices.h"

struct Note { uint16_t from, to, ms; };          // pitch sweep in Hz, 0 = rest
struct Sfx  { const Note *notes; uint8_t n; };
#define SFX(name, ...) const Note name##_N[] = {__VA_ARGS__}; \
  const Sfx name = {name##_N, sizeof(name##_N) / sizeof(Note)};

SFX(S_BOOT,  {523,523,90}, {659,659,90}, {784,784,90}, {1047,1047,180})
SFX(S_HAPPY, {700,1400,90}, {0,0,40}, {900,1700,120})
SFX(S_PURR,  {300,360,120}, {360,300,120}, {300,360,120}, {360,300,160})
SFX(S_WINK,  {1200,1800,80})
SFX(S_SAD,   {600,420,260}, {420,250,400})
SFX(S_SHOCK, {400,2200,140}, {2200,1800,120})
SFX(S_DIZZY, {900,500,150}, {500,900,150}, {900,500,150}, {500,900,150}, {900,300,300})
SFX(S_SLEEP, {600,300,500})
SFX(S_WAKE,  {300,900,250})
SFX(S_YAWN,  {500,800,350}, {800,280,700})
SFX(S_MHM,   {250,285,420}, {0,0,550}, {260,295,420}, {0,0,550}, {240,275,480})
SFX(S_OOO,   {330,520,220}, {520,600,200}, {600,430,300})
SFX(S_TICK,  {1600,1600,25})
SFX(S_CALL,  {900,1300,70}, {0,0,60}, {900,1500,110})
SFX(S_CHIME, {988,988,150}, {784,784,300})
SFX(S_POP,   {1500,600,50}, {0,0,120}, {1800,700,50}, {0,0,90}, {2000,800,60})
SFX(S_BUBBLE,{300,900,70}, {0,0,150}, {350,1000,70}, {0,0,90}, {400,1100,70})

static I2SClass i2s;
static QueueHandle_t sfxQueue = nullptr;
static volatile bool sfxBusy = false, sfxAbort = false;
static volatile uint32_t sfxSince = 0;

inline void codecBegin() {
  static const uint8_t init[][2] = {   // 16 kHz, MCLK 256*fs, after Espressif's es8311 driver
    {0x00,0x80},{0x01,0x3F},{0x02,0x00},{0x03,0x10},{0x04,0x10},{0x05,0x00},{0x06,0x03},
    {0x07,0x00},{0x08,0xFF},{0x09,0x0C},{0x0A,0x0C},{0x0D,0x01},{0x0E,0x02},{0x12,0x00},
    {0x13,0x10},{0x1C,0x6A},{0x37,0x08}};
  regWrite(0x18, 0x00, 0x1F); delay(20); regWrite(0x18, 0x00, 0x00);
  for (auto &r : init) regWrite(0x18, r[0], r[1]);
}
// 0-100 %; 0 is silent, 100 is 0 dB
inline void soundVolume(int pct) {
  regWrite(0x18, 0x32, pct ? 0x7F + pct * 0x40 / 100 : 0);
}

static void soundTask(void *) {
  static int16_t wave[256];
  for (int i = 0; i < 256; i++) wave[i] = sinf(i * TWO_PI / 256) * 11000;
  const Sfx *s;
  int16_t buf[256];                              // 128 stereo frames
  for (;;) {
    if (xQueueReceive(sfxQueue, &s, portMAX_DELAY) != pdTRUE) continue;
    sfxAbort = false;
    memset(buf, 0, sizeof(buf));
    for (int i = 0; i < 4; i++) i2s.write((uint8_t *)buf, sizeof(buf));   // 30 ms lead-in so the start isn't clipped
    float phase = 0;
    for (int i = 0; i < s->n && !sfxAbort; i++) {
      const Note &n = s->notes[i];
      int total = n.ms * 16;
      for (int done = 0; done < total && !sfxAbort; ) {
        int k = min(128, total - done);
        for (int j = 0; j < k; j++, done++) {
          float f = n.from + (n.to - n.from) * (float)done / total;
          float env = min(1.0f, min(done, total - done) / 80.0f);   // no clicks
          phase += f / 16000.0f; if (phase >= 1) phase -= 1;
          buf[2 * j] = buf[2 * j + 1] = n.from ? (int16_t)(wave[(int)(phase * 256) & 255] * env) : 0;
        }
        i2s.write((uint8_t *)buf, k * 4);
      }
    }
    memset(buf, 0, sizeof(buf));
    for (int i = 0; i < 8; i++) i2s.write((uint8_t *)buf, sizeof(buf));
    if (!uxQueueMessagesWaiting(sfxQueue)) sfxBusy = false;
  }
}

inline bool soundBegin() {
  i2s.setPins(20, 22, 23, 21, 19);               // BCLK, LRCK, DOUT, DIN, MCLK
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;
  codecBegin();
  sfxQueue = xQueueCreate(1, sizeof(const Sfx *));
  xTaskCreate(soundTask, "sfx", 4096, nullptr, 3, nullptr);
  return true;
}
inline void soundPlay(const Sfx &s) {
  const Sfx *p = &s;
  if (sfxQueue) { sfxBusy = true; sfxSince = millis(); xQueueOverwrite(sfxQueue, &p); }
}
inline void soundStop() { if (sfxBusy) sfxAbort = true; }
inline bool soundBusy() { return sfxBusy && millis() - sfxSince < 4000; }
