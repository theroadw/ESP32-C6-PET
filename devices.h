// PMIC (AXP2101), RTC (PCF85063), IMU (QMI8658) on the shared I2C bus
#pragma once
#include <Arduino.h>
#include <Wire.h>

inline void regWrite(uint8_t dev, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(dev); Wire.write(reg); Wire.write(val); Wire.endTransmission();
}
inline bool regRead(uint8_t dev, uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(dev); Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(dev, len) != len) return false;
  return Wire.readBytes(buf, len) == len;
}
inline uint8_t reg8(uint8_t dev, uint8_t reg) { uint8_t v = 0; regRead(dev, reg, &v, 1); return v; }

// ---- Power ----
const uint8_t PMIC = 0x34;
inline void pmicBegin() {
  regWrite(PMIC, 0x93, 28);                               // ALDO2 (speaker amp) 3.3 V
  regWrite(PMIC, 0x41, reg8(PMIC, 0x41) | 0x08);          // report short PWR presses
  regWrite(PMIC, 0x49, 0xFF);
}
inline bool onUsb()       { return reg8(PMIC, 0x00) & 0x20; }
inline bool charging()    { return (reg8(PMIC, 0x01) >> 5 & 3) == 1; }
inline bool hasBattery()  { return reg8(PMIC, 0x00) & 0x08; }
inline int  batteryPct()  { return reg8(PMIC, 0xA4); }
inline void powerOff()    { regWrite(PMIC, 0x10, reg8(PMIC, 0x10) | 0x01); }
inline void speakerAmp(bool on) {
  uint8_t v = reg8(PMIC, 0x90);
  regWrite(PMIC, 0x90, on ? v | 0x02 : v & ~0x02);
}
inline bool pwrPressed() {
  if (!(reg8(PMIC, 0x49) & 0x08)) return false;
  regWrite(PMIC, 0x49, 0x08);
  return true;
}

// ---- Clock ----
const uint8_t RTC_ADDR = 0x51;
inline uint8_t bcd(int v)       { return (v / 10) << 4 | (v % 10); }
inline int     unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
struct DateTime { int year, month, day, hour, min, sec; bool valid; };

inline DateTime rtcRead() {
  uint8_t d[7] = {};
  DateTime t = {};
  if (!regRead(RTC_ADDR, 0x04, d, 7)) return t;
  t.sec = unbcd(d[0] & 0x7F); t.min = unbcd(d[1] & 0x7F); t.hour = unbcd(d[2] & 0x3F);
  t.day = unbcd(d[3] & 0x3F); t.month = unbcd(d[5] & 0x1F); t.year = 1970 + unbcd(d[6]);
  t.valid = reg8(RTC_ADDR, 0x03) == 0xA5 && !(d[0] & 0x80) && t.year >= 2026 && t.month >= 1;
  return t;
}
inline void rtcWrite(int y, int mo, int d, int h, int mi, int s) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0x04);
  Wire.write(bcd(s)); Wire.write(bcd(mi)); Wire.write(bcd(h)); Wire.write(bcd(d));
  Wire.write(0); Wire.write(bcd(mo)); Wire.write(bcd(y - 1970));
  Wire.endTransmission();
  regWrite(RTC_ADDR, 0x03, 0xA5);
}

// ---- Motion ----
static uint8_t imuAddr = 0;
struct Motion { float ax, ay, az, gyro; };   // g, and total deg/s
inline void imuBegin() {
  for (uint8_t a : {0x6B, 0x6A}) if (reg8(a, 0x00) == 0x05) imuAddr = a;
  if (!imuAddr) return;
  regWrite(imuAddr, 0x60, 0xB0); delay(30);   // soft reset
  regWrite(imuAddr, 0x02, 0x60);   // same interface setting as Waveshare's driver
  regWrite(imuAddr, 0x03, 0x16);   // accel +-4 g, ~125 Hz
  regWrite(imuAddr, 0x04, 0x56);   // gyro +-512 dps
  regWrite(imuAddr, 0x08, 0x03);   // enable both
}
inline bool imuRead(Motion &m) {
  uint8_t d[12];
  if (!imuAddr || !regRead(imuAddr, 0x35, d, 12)) return false;
  auto v = [&](int i) { return (int16_t)(d[i] | d[i + 1] << 8); };
  m.ax = v(0) / 8192.0f; m.ay = v(2) / 8192.0f; m.az = v(4) / 8192.0f;
  float gx = v(6) / 64.0f, gy = v(8) / 64.0f, gz = v(10) / 64.0f;
  m.gyro = sqrtf(gx * gx + gy * gy + gz * gz);
  return true;
}
