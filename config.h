#pragma once
// ---- Edit to taste ----
#define WIFI_SSID ""                           // optional: sets the clock by NTP at boot
#define WIFI_PASS ""
#define TIMEZONE  "EST5EDT,M3.2.0,M11.1.0"     // Toronto

const int      VOLUME        = 50;             // starting volume, 0-100
const int      QUIET_FROM    = 22, QUIET_TO = 7;  // no sound between these hours
const uint32_t FRAME_MS      = 50;             // animation speed
const uint8_t  BRIGHT_AWAKE  = 0x90;           // full (0-0xFF)
const uint8_t  BRIGHT_MID    = 0x50;           // middle button, one double tap
const uint8_t  BRIGHT_SLEEP  = 0x50;           // while asleep

const uint32_t TAP_WAIT_MS   = 500;            // pause after the last screen tap before reacting

// Side buttons: left = BOOT, middle = PWR, right = KEY. Swap the pins if yours differ.
const uint8_t BTN_LEFT = 9, BTN_MID = 18, BTN_RIGHT = 10;

// Motion: flip these if a reaction is reversed on your unit
const bool  TILT_SWAP_XY   = false;
const int   TILT_SIGN_X    = 1, TILT_SIGN_Y = 1;
// Dizzy: raise any of these to make it harder to trigger
const float SHAKE_G = 0.9f, SHAKE_DPS = 320;   // force beyond gravity, rotation speed
const int   SHAKE_COUNT = 8;                   // strong samples in a row

const float FACE_DOWN_SIGN = 1.0f;             // accel Z (g) sign when screen faces down

// ---- Idle routine ----
const uint32_t BLINK_EVERY_MS      = 5000;
const int      LOOK_EVERY_BLINKS   = 5;
const uint32_t EXPRESSION_EVERY_MS = 30000;
const uint32_t TIRED_AFTER_MS      = 5 * 60000UL;   // without any interaction
const uint32_t TIRED_FOR_MS        = 30000;
const uint32_t SLEEP_FOR_MS        = 10 * 60000UL;
const int      SLEEP_ROUNDS        = 3;             // then the screen turns off

// Burn-in protection: the whole face drifts around a small oval
const uint32_t DRIFT_EVERY_MS = 20000;          // one small step this often
const int      DRIFT_X = 12, DRIFT_Y = 8;       // how far from centre, in pixels
