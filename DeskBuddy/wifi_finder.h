// Finds the WiFi networks around the buddy and joins the one you choose.
#pragma once
#include <WiFi.h>
#include "menu.h"

class WifiFinder {
  static const int MOST = 18;
  struct Found { char name[33]; int8_t bars; bool locked; };
  Found found_[MOST];
  int count_ = -1;  // -1 while it is still looking
  bool wantsScan_ = false;
  uint32_t scanAt_ = 0, joinAt_ = 0, againAt_ = 0;
  int tries_ = 0;
  Joining state_ = Joining::Busy;
  volatile uint8_t trouble_ = 0;  // why the last try failed, as the WiFi chip says it

  static bool wrongPassword(uint8_t reason) {
    return reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_HANDSHAKE_TIMEOUT ||
           reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_MIC_FAILURE;
  }

  void begin() {
    trouble_ = 0;
    againAt_ = 0;
    WiFi.begin(name.c_str(), pass.length() ? pass.c_str() : nullptr);
  }

  void collect(int n) {
    count_ = 0;
    for (int i = 0; i < n && count_ < MOST; i++) {  // the strongest come first
      String s = WiFi.SSID(i);
      wifi_auth_mode_t lock = WiFi.encryptionType(i);
      // Networks of companies and schools need more than a password.
      if (!s.length() || lock == WIFI_AUTH_WPA2_ENTERPRISE || lock == WIFI_AUTH_WPA3_ENTERPRISE) continue;
      bool known = false;
      for (int k = 0; k < count_; k++) known |= s == found_[k].name;
      if (known) continue;
      Found &f = found_[count_++];
      strlcpy(f.name, s.c_str(), sizeof f.name);
      int power = WiFi.RSSI(i);
      f.bars = power > -60 ? 3 : power > -75 ? 2 : 1;
      f.locked = lock != WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
  }

 public:
  String name, pass;  // the network it is joining

  void listenForTrouble() {
    WiFi.onEvent([this](arduino_event_id_t, arduino_event_info_t info) {
      uint8_t why = info.wifi_sta_disconnected.reason;
      if (why != WIFI_REASON_ASSOC_LEAVE) trouble_ = why;  // leaving on purpose is no trouble
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }

  void look() {
    count_ = -1;
    wantsScan_ = true;
    scanAt_ = millis();
    if (WiFi.status() != WL_CONNECTED) {  // a try to connect would block the search
      WiFi.setAutoReconnect(false);
      WiFi.disconnect();
    }
  }

  void join(const char *n, const char *p) {
    name = n;
    pass = p;
    state_ = Joining::Busy;
    tries_ = 1;
    joinAt_ = millis();
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    begin();
  }

  // Call often. Returns true once, when the buddy has just joined.
  bool tick(uint32_t now) {
    if (count_ < 0) {
      if (wantsScan_) {
        static uint32_t askedAt = 0;
        if (now - askedAt > 400) {
          askedAt = now;
          wantsScan_ = WiFi.scanNetworks(true) == WIFI_SCAN_FAILED;
        }
        if (wantsScan_ && now - scanAt_ > 8000) { wantsScan_ = false; count_ = 0; }
      } else {
        int n = WiFi.scanComplete();
        if (n != WIFI_SCAN_RUNNING) collect(n);
        else if (now - scanAt_ > 20000) count_ = 0;
      }
    }
    if (!tries_) return false;
    uint32_t spent = now - joinAt_;
    if (spent > 800 && WiFi.status() == WL_CONNECTED && WiFi.SSID() == name) {
      tries_ = 0;
      state_ = Joining::Done;
      WiFi.setAutoReconnect(true);
      return true;
    }
    if (trouble_ && !againAt_) againAt_ = now + 1500;  // the chip tries once more by itself
    bool again = againAt_ && (int32_t)(now - againAt_) > 0;
    if (spent > 25000 || (again && tries_ >= 3)) {
      state_ = wrongPassword(trouble_) ? Joining::WrongPassword : trouble_ == WIFI_REASON_NO_AP_FOUND ? Joining::NotFound : Joining::NoAnswer;
      tries_ = 0;
      WiFi.disconnect();
    } else if (again) {
      tries_++;
      begin();
    }
    return false;
  }

  int count() const { return count_; }
  const char *nameOf(int i) const { return found_[i].name; }
  int bars(int i) const { return found_[i].bars; }
  bool locked(int i) const { return found_[i].locked; }
  Joining state() const { return state_; }
};
