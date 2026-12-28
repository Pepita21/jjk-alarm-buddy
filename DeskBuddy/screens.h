// Everything the buddy shows outside the menu. Your picture or an animation
// fills the screen, and the time, words and effects are drawn on top of it.
#pragma once
#include <LovyanGFX.hpp>
#include <math.h>
#include <string.h>
#include <time.h>
#include "buddy_logic.h"

// The moods on the pat screen.
enum class Mood : uint8_t { Happy, Excited };

// What the screens need to know, collected by the main program.
struct View {
  const Buddy *buddy;
  uint32_t now;
  bool timeKnown;
  bool needsTime;        // show the ways to set the clock
  bool phoneSetup;       // show the code for a phone
  bool byHand;           // the clock was set by hand, so the date is not known
  bool patted;           // the pat animation is playing
  Mood mood;             // which one was chosen
  const uint8_t *frame;  // the animation picture for this moment, or nullptr
  struct tm t;
  const char *wifiName, *wifiPass, *friendName;
  const char *heroSmall, *heroBig;  // the words when it is excited, or nullptr to say hello
};

// Where a finger can press on the main screens.
const int BAR_H = 52;                               // the buttons along the top
const int MENU_W = 51, HOME_W = 102;                // menu, then home (the clock)
const int NEXT_X = 262;                             // next screen, top right
const int ADJUST_TOP = 156, ADJUST_BOTTOM = 210;    // - and + below the time
const int ADJUST_W = 62;                            // each of them
const int MOODS_TOP = 184, MOOD_W = 158;            // two moods on the pat screen
const int ALARM_BUTTONS_TOP = 186;                  // snooze and stop
const int CHOICE_TOP = 54, CHOICE_H = 60;           // three ways to set the clock
const int LEAVE_X = 224, LEAVE_Y = 190;             // back from the code for a phone

class Screens {
  LGFX_Sprite &c_;
  const uint8_t *picture_ = nullptr;

  static const uint32_t WHITE = 0xFFFFFFu;

  uint32_t accent(const Buddy &b) const {
    Mode m = b.shown();
    if (m == Mode::Study) return b.onBreak ? 0x7BE8A8 : 0xFFD35C;
    if (m == Mode::Exercise) return 0xFF8A5C;
    if (m == Mode::Own) return 0xC9A6FF;
    if (m == Mode::Pats) return 0xFF9DB0;
    return 0x7FD8FF;
  }

  uint32_t ink(uint32_t rgb) { return c_.color888(rgb >> 16, rgb >> 8 & 255, rgb & 255); }

  // Words with a dark edge, easy to read on any picture.
  void words(const char *s, int x, int y, textdatum_t datum, uint32_t colour, int edge = 2) {
    c_.setTextDatum(datum);
    c_.setTextColor(0x080A14u);
    for (int dx = -edge; dx <= edge; dx += edge)
      for (int dy = -edge; dy <= edge; dy += edge)
        if (dx || dy) c_.drawString(s, x + dx, y + dy);
    c_.setTextColor(colour);
    c_.drawString(s, x, y);
  }

  // ---- Moods, always around the face and never on it ----
  void star(float x, float y, float r, uint32_t colour) {
    float w = r * 0.28f;
    c_.fillTriangle(x - w, y, x + w, y, x, y - r, colour);
    c_.fillTriangle(x - w, y, x + w, y, x, y + r, colour);
    c_.fillTriangle(x, y - w, x, y + w, x - r, y, colour);
    c_.fillTriangle(x, y - w, x, y + w, x + r, y, colour);
  }

  void sparkles(uint32_t now) {
    static const int16_t at[][2] = {{300, 24}, {140, 20}, {22, 74}, {306, 120}, {126, 66}, {72, 28}, {308, 190}, {30, 226}, {60, 130}, {296, 70}};
    for (int i = 0; i < 10; i++) {
      float r = 13 * (0.35f + 0.65f * fabsf(sinf(now / 420.0f + i * 1.7f)));
      star(at[i][0], at[i][1], r + 2, ink(0x4A3500));
      star(at[i][0], at[i][1], r, ink(i % 3 ? 0xFFD35C : 0xFFFFFF));
    }
  }

  void speedLines(uint32_t now) {
    const int n = 40;
    for (int i = 0; i < n; i++) {
      uint32_t beat = now / 90;
      uint32_t h = (i * 2654435761u) ^ (beat * 40503u + i * 97u);
      h ^= h >> 13;
      float a = (i + (h % 100) / 100.0f) * 6.2832f / n;
      float in = 142 + h / 100 % 34, x = cosf(a), y = sinf(a);
      // A thin wedge that points at the middle.
      c_.fillTriangle(200 + x * in, 104 + y * in * 0.86f, 200 + x * 300 - y * 3, 104 + y * 300 + x * 3,
                      200 + x * 300 + y * 3, 104 + y * 300 - x * 3, ink(i % 4 ? 0xFFFFFF : 0xFF8A5C));
    }
  }

  void confetti(uint32_t now) {
    static const uint32_t colours[] = {0xFFD35C, 0xFF5C7A, 0x7FD8FF, 0x7BE8A8, 0xC9A6FF};
    for (int i = 0; i < 26; i++) {
      // The sides only: the face stays free.
      int x = i % 2 ? 4 + i * 37 % 74 : 288 + i * 23 % 30;
      int y = (now / (9 + i % 5) + i * 61) % 250 - 6;
      x += 4 * sinf(now / 260.0f + i);
      if ((now / 160 + i) & 1) c_.fillRect(x, y, 7, 4, ink(colours[i % 5]));
      else c_.fillRect(x, y, 4, 7, ink(colours[i % 5]));
    }
  }

  void thumbsUp(int x, int y) {
    // One dark shape a little bigger, then the hand on top.
    for (int e = 4; e >= 0; e -= 4) {
      uint32_t hand = ink(e ? 0x20140C : 0xFFCB4D);
      for (int i = 0; i <= 10; i++) c_.fillCircle(x - 4 + i * 0.9f, y - 4 - i * 2.6f, 8 + e, hand);  // thumb
      c_.fillRoundRect(x - 14 - e, y - 8 - e, 34 + 2 * e, 38 + 2 * e, 9, hand);
      for (int i = 0; i < 4; i++) c_.fillRoundRect(x + 2 - e, y - 8 + i * 10 - e, 26 + 2 * e, 9 + 2 * e, 4, hand);
      c_.fillRoundRect(x - 28 - e, y - 6 - e, 13 + 2 * e, 36 + 2 * e, 3, ink(e ? 0x20140C : 0x4D7DFF));  // sleeve
    }
    for (int i = 1; i < 4; i++) c_.fillRect(x + 6, y - 9 + i * 10, 21, 2, ink(0xB97F1C));  // between the fingers
  }

  // ---- The screens ----
  void topBar(const char *name, uint32_t colour, bool home, bool next) {
    c_.fillRoundRect(6, 6, 42, 34, 8, ink(0x12162A));
    for (int i = 0; i < 3; i++) c_.fillRect(16, 14 + i * 8, 22, 3, ink(WHITE));
    if (home) {  // a little house
      c_.fillRoundRect(54, 6, 42, 34, 8, ink(0x12162A));
      c_.fillTriangle(75, 11, 62, 24, 88, 24, ink(WHITE));
      c_.fillRect(66, 24, 18, 11, ink(WHITE));
      c_.fillRect(73, 28, 5, 7, ink(0x12162A));
    }
    if (next) {
      c_.fillRoundRect(272, 6, 42, 34, 8, ink(0x12162A));
      c_.fillTriangle(287, 13, 287, 33, 301, 23, ink(WHITE));
    }
    c_.setFont(&fonts::FreeSansBold9pt7b);
    words(name, home ? 106 : 58, 23, middle_left, colour);
  }

  void bigTime(const char *s, int y) {
    c_.setFont(&fonts::FreeSansBold24pt7b);
    if (c_.textWidth(s) > 134) c_.setFont(&fonts::FreeSansBold18pt7b);
    words(s, 8, y, middle_left, WHITE, 3);
  }

  void clock(const View &v, uint32_t colour) {
    const Buddy &b = *v.buddy;
    char s[32];
    topBar("Clock", colour, false, true);
    snprintf(s, sizeof s, "%02d:%02d", v.t.tm_hour, v.t.tm_min);
    bigTime(s, 112);
    static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    c_.setFont(&fonts::FreeSansBold9pt7b);
    if (v.byHand) snprintf(s, sizeof s, "%s", days[v.t.tm_wday]);
    else snprintf(s, sizeof s, "%s %d %s", days[v.t.tm_wday], v.t.tm_mday, months[v.t.tm_mon]);
    words(s, 10, 148, middle_left, WHITE);
    int next = b.nextAlarm(v.t.tm_hour * 60 + v.t.tm_min, v.t.tm_wday);
    if (b.cover == Cover::Clock) {  // a countdown goes on behind the clock
      char left[16];
      timeLeft(left, sizeof left, b, v.now);
      words(b.name(), 10, 206, middle_left, WHITE);
      snprintf(s, sizeof s, "%s%s", left, b.run == Run::Paused ? " paused" : "");
      words(s, 10, 226, middle_left, 0xFFD35Cu);
    } else if (b.snoozing()) {
      words("Snoozing", 10, 206, middle_left, colour);
      words("hold: off", 10, 226, middle_left, WHITE);
    } else if (next >= 0) {
      words("Next alarm", 10, 206, middle_left, WHITE);
      snprintf(s, sizeof s, "%02d:%02d", next / 60, next % 60);
      words(s, 10, 226, middle_left, colour);
    }
  }

  void timeLeft(char *s, size_t size, const Buddy &b, uint32_t now) {
    uint32_t left = (b.leftMs(now) + 999) / 1000;
    snprintf(s, size, "%02lu:%02lu", (unsigned long)left / 60, (unsigned long)left % 60);
  }

  void timer(const View &v, uint32_t colour) {
    const Buddy &b = *v.buddy;
    char s[40];
    snprintf(s, sizeof s, "%s", b.name());
    topBar(s, colour, true, true);
    timeLeft(s, sizeof s, b, v.now);
    if (b.run != Run::Paused || v.now % 1000 < 650) bigTime(s, 112);
    c_.setFont(&fonts::FreeSansBold9pt7b);
    if (b.canAdjust()) {
      for (int x : {6, 6 + ADJUST_W}) {
        c_.fillRoundRect(x, 160, 54, 46, 10, ink(0x12162A));
        c_.fillRect(x + 17, 181, 20, 4, ink(colour));
      }
      c_.fillRect(6 + ADJUST_W + 25, 173, 4, 20, ink(colour));
      words("Tap to start", 10, 226, middle_left, WHITE);
    } else {
      uint32_t total = b.lengthMs(), left = min(b.leftMs(v.now), total);
      c_.fillRoundRect(8, 142, 124, 10, 5, ink(0x12162A));
      if (total && left) c_.fillRoundRect(10, 144, 6 + (int)(114ULL * left / total), 6, 3, ink(colour));
      words(b.run == Run::Paused ? "Paused" : "Running", 10, 172, middle_left, colour);
      words("Hold: reset", 10, 226, middle_left, WHITE);
    }
    if (b.mode == Mode::Study && b.studyDone && !b.canAdjust()) {
      snprintf(s, sizeof s, "Done: %u", b.studyDone);
      words(s, 10, 194, middle_left, WHITE);
    }
  }

  // The only screen where a tap plays an animation and speaks.
  void pats(const View &v, uint32_t colour) {
    topBar("Pat", colour, true, true);
    c_.setFont(&fonts::FreeSansBold18pt7b);
    words("Pat me!", 8, 100, middle_left, WHITE, 3);
    c_.setFont(&fonts::FreeSansBold9pt7b);
    char s[40];
    if (behind(s, sizeof s, v)) words(s, 10, 136, middle_left, 0xFFD35Cu);
    static const char *names[] = {"Happy", "Excited"};
    for (int i = 0; i < 2; i++) {
      c_.fillRoundRect(4 + i * MOOD_W, MOODS_TOP + 6, MOOD_W - 3, 46, 10, ink(i == (int)v.mood ? 0xD92B50 : 0x2B3150));
      c_.setTextColor(WHITE);
      c_.setTextDatum(middle_center);
      c_.drawString(names[i], 4 + i * MOOD_W + (MOOD_W - 3) / 2, MOODS_TOP + 29);
    }
  }

  // The countdown that goes on behind this screen.
  bool behind(char *s, size_t size, const View &v) {
    const Buddy &b = *v.buddy;
    if (b.mode == Mode::Clock) return false;
    char left[16];
    timeLeft(left, sizeof left, b, v.now);
    snprintf(s, size, "%s %s%s", b.name(), left, b.run == Run::Paused ? ", paused" : "");
    return true;
  }

  void hello(const View &v, uint32_t colour) {
    char s[48];
    snprintf(s, sizeof s, "Hello%s%s!", *v.friendName ? " " : "", v.friendName);
    if (v.mood == Mood::Happy) sparkles(v.now);
    if (v.mood == Mood::Excited) speedLines(v.now);
    bool hero = v.mood == Mood::Excited && v.heroBig;
    if (hero) {
      snprintf(s, sizeof s, "%s", v.heroBig);
      c_.setFont(&fonts::FreeSansBold12pt7b);
      words(v.heroSmall, 160, 171, middle_center, colour);
    }
    c_.setFont(&fonts::FreeSansBold18pt7b);
    if (c_.textWidth(s) > 308) c_.setFont(&fonts::FreeSansBold12pt7b);
    words(s, 160, hero ? 197 : 192, middle_center, WHITE, 3);
    c_.setFont(&fonts::FreeSansBold9pt7b);
    if (!behind(s, sizeof s, v)) {
      if (!v.timeKnown) return;
      snprintf(s, sizeof s, "%02d:%02d", v.t.tm_hour, v.t.tm_min);
    }
    words(s, 160, 224, middle_center, colour);
  }

  void ringing(const View &v) {
    const Buddy &b = *v.buddy;
    const char *what = !b.alarmRinging ? (b.mode == Mode::Study     ? (b.onBreak ? "Back to study!" : "Take a break!")
                                          : b.mode == Mode::Exercise ? "Exercise done!"
                                                                     : "Time is up!")
                       : b.ringingKind == Kind::Exercise ? "Time to exercise!"
                       : b.ringingKind == Kind::Study    ? "Time to study!"
                       : v.t.tm_hour < 12                ? "Good morning!"
                                                         : "It is time!";
    confetti(v.now);
    thumbsUp(42, 74 - (int)(8 * fabsf(sinf(v.now / 190.0f))));
    if (b.alarmRinging) {  // beside the face, because the buttons need the bottom
      c_.setFont(&fonts::FreeSansBold12pt7b);
      words("Victory!", 5, 126, middle_left, 0xFFD35Cu);
      words(what, 160, 175, middle_center, WHITE);
    } else {
      c_.setFont(&fonts::FreeSansBold24pt7b);
      words("Victory!", 160, 179, middle_center, 0xFFD35Cu, 3);
      c_.setFont(&fonts::FreeSansBold12pt7b);
      words(what, 160, 208, middle_center, WHITE);
    }
    c_.setFont(&fonts::FreeSansBold9pt7b);
    if (!b.alarmRinging) { words("Tap me to stop", 160, 229, middle_center, WHITE); return; }
    c_.fillRoundRect(5, 190, 152, 46, 10, ink(0x2B3150));
    c_.fillRoundRect(163, 190, 152, 46, 10, ink(0xD92B50));
    c_.setTextColor(WHITE);
    c_.setTextDatum(middle_center);
    c_.drawString("5 more minutes", 81, 213);
    c_.setFont(&fonts::FreeSansBold12pt7b);
    c_.drawString(b.ringingKind == Kind::Alarm ? "Stop" : "Let's go", 239, 213);
  }

  void choices() {
    dim(9);
    topBar("Set up the clock", WHITE, false, true);
    static const char *names[] = {"Choose my WiFi", "Set the time by hand", "WiFi with a phone"};
    c_.setFont(&fonts::FreeSansBold12pt7b);
    c_.setTextColor(WHITE);
    c_.setTextDatum(middle_center);
    for (int i = 0; i < 3; i++) {
      c_.fillRoundRect(8, CHOICE_TOP + i * CHOICE_H, 304, CHOICE_H - 6, 10, ink(i ? 0x3A4060 : 0x23A06B));
      c_.drawString(names[i], 160, CHOICE_TOP + i * CHOICE_H + 26);
    }
  }

  void setup(const View &v) {
    dim(9);
    topBar("WiFi with a phone", WHITE, false, true);
    char s[64];
    snprintf(s, sizeof s, "WIFI:T:WPA;S:%s;P:%s;;", v.wifiName, v.wifiPass);
    c_.fillRect(10, 56, 116, 116, ink(WHITE));
    c_.qrcode(s, 16, 62, 104, 3);
    c_.setFont(&fonts::FreeSansBold9pt7b);
    words("1. Scan with a phone", 136, 70, middle_left, WHITE);
    words("or join this WiFi:", 136, 92, middle_left, WHITE);
    words(v.wifiName, 136, 120, middle_left, 0x7FD8FFu);
    snprintf(s, sizeof s, "Code: %s", v.wifiPass);
    words(s, 136, 142, middle_left, 0x7FD8FFu);
    words("2. If no page opens:", 12, 196, middle_left, WHITE);
    words("http://192.168.4.1", 12, 220, middle_left, 0x7FD8FFu);
    c_.fillRoundRect(LEAVE_X + 6, LEAVE_Y + 8, 84, 36, 8, ink(0x3A4060));
    c_.setTextColor(WHITE);
    c_.setTextDatum(middle_center);
    c_.drawString("Back", LEAVE_X + 48, LEAVE_Y + 26);
  }

 public:
  explicit Screens(LGFX_Sprite &canvas) : c_(canvas) {}

  // 320 x 240 pixels, two bytes each, or nullptr for a plain background.
  void setPicture(const uint8_t *p) { picture_ = p; }

  void background(const uint8_t *frame = nullptr) {
    if (frame || picture_) { memcpy(c_.getBuffer(), frame ? frame : picture_, 320 * 240 * 2); return; }
    for (int y = 0; y < 240; y++) c_.drawFastHLine(0, y, 320, c_.color888(18 + y / 8, 22 + y / 12, 60 + y / 4));
  }

  // Makes the picture darker. keep: how much of it stays, from 0 to 32.
  void dim(int keep) {
    uint16_t *p = (uint16_t *)c_.getBuffer();
    for (int i = 320 * 240; i > 0; i--, p++) {
      uint16_t v = __builtin_bswap16(*p);
      uint32_t r = (v >> 11) * keep >> 5, g = (v >> 5 & 63) * keep >> 5, b = (v & 31) * keep >> 5;
      *p = __builtin_bswap16(r << 11 | g << 5 | b);
    }
  }

  void draw(const View &v) {
    const Buddy &b = *v.buddy;
    uint32_t colour = accent(b);
    background(v.frame);
    if (b.noisy()) { ringing(v); return; }
    if (v.patted) hello(v, colour);
    else if (b.shown() == Mode::Pats) pats(v, colour);
    else if (b.shown() != Mode::Clock) timer(v, colour);
    else if (v.phoneSetup) setup(v);
    else if (v.needsTime) choices();
    else if (v.timeKnown) clock(v, colour);
    else {
      topBar("Finding the time...", WHITE, false, true);
    }
  }
};
