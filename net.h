// Non-blocking Wi-Fi + NTP time sync, with diagnostics on Serial
#pragma once
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include <esp_sntp.h>
#include "config.h"
#include "devices.h"

enum NetState { NET_IDLE, NET_CONNECTING, NET_SYNCING, NET_SYNCED, NET_FAILED };
static NetState netState = NET_IDLE;
static String netSsid, netPass;
static uint32_t netSince = 0;
static volatile bool ntpArrived = false;
static void onNtp(struct timeval *) { ntpArrived = true; }

inline bool netBusy() { return netState == NET_CONNECTING || netState == NET_SYNCING; }

inline void netStart() {
  if (!netSsid.length()) { Serial.println("No Wi-Fi set. Send: wifi NAME,PASSWORD"); return; }
  Serial.printf("Wi-Fi: joining '%s'\n", netSsid.c_str());
  ntpArrived = false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(netSsid.c_str(), netPass.c_str());
  netState = NET_CONNECTING; netSince = millis();
}

inline void netBegin() {
  setenv("TZ", TIMEZONE, 1); tzset();
  Preferences p;
  p.begin("wifi", false);
  netSsid = p.getString("ssid", WIFI_SSID);
  netPass = p.getString("pass", WIFI_PASS);
  p.end();
  sntp_set_time_sync_notification_cb(onNtp);
  netStart();
}

inline void netSet(const char *ssid, const char *pass) {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid); p.putString("pass", pass);
  p.end();
  netSsid = ssid; netPass = pass;
  WiFi.disconnect(true);
  netStart();
}

static void netStop(NetState s) {
  esp_sntp_stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  netState = s; netSince = millis();
}

static void netExplain() {
  static bool scanned = false;
  if (scanned) return;
  scanned = true;
  if (netState == NET_SYNCING) { Serial.println("Wi-Fi joined, but no NTP reply (UDP port 123 blocked?)"); return; }
  int status = WiFi.status();
  WiFi.disconnect();
  disableLoopWDT();                              // a scan takes a few seconds
  int n = WiFi.scanNetworks();
  enableLoopWDT();
  bool found = false;
  for (int i = 0; i < n; i++) found |= WiFi.SSID(i) == netSsid;
  Serial.printf("Wi-Fi failed (status %d): %s\n", status,
                found ? "network is visible, check the password and use WPA2/WPA3 personal"
                      : "network not found. This board is 2.4 GHz only");
  WiFi.scanDelete();
}

inline void netLoop() {
  uint32_t age = millis() - netSince;
  if (netState == NET_CONNECTING && WiFi.status() == WL_CONNECTED) {
    Serial.printf("Wi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
    configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    netState = NET_SYNCING; netSince = millis();
  } else if (netState == NET_SYNCING && ntpArrived) {
    struct tm t;
    if (getLocalTime(&t, 100)) {
      rtcWrite(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
      Serial.println("Clock synced by NTP");
      netStop(NET_SYNCED);
    }
  } else if (netBusy() && age > 30000) {
    netExplain();
    netStop(NET_FAILED);
  } else if ((netState == NET_FAILED && age > 600000UL) || (netState == NET_SYNCED && age > 86400000UL)) {
    netStart();
  }
}
