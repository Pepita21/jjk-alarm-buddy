// The menu on the touch screen: alarms, timers, pictures, sounds and settings.
#pragma once
#include <LovyanGFX.hpp>
#include <stdio.h>
#include <string.h>
#include "buddy_logic.h"

// How it goes with the WiFi network you chose.
enum class Joining : uint8_t { Busy, Done, WrongPassword, NotFound, NoAnswer };

// What the menu asks the rest of the program to do.
struct Helper {
  int volume = 90, light = 80;  // percent
  bool dimAtNight = true;
  bool voice = true;  // speaks on the pat screen, and only there
  // Pictures and sounds are lists. Place 0 is always there and cannot be deleted.
  virtual int pictures() = 0;
  virtual const char *pictureName(int i) = 0;
  virtual int pictureNow() = 0;
  virtual void usePicture(int i) = 0;
  virtual bool canDeletePicture(int i) = 0;
  virtual void deletePicture(int i) = 0;
  virtual int sounds() = 0;
  virtual const char *soundName(int i) = 0;
  virtual int soundNow(bool alarm) = 0;  // one sound for alarms, one for timers
  virtual void useSound(bool alarm, int i) = 0;
  virtual bool canDeleteSound(int i) = 0;
  virtual void deleteSound(int i) = 0;
  virtual void listen(int i) = 0;  // -1 stops
  virtual bool listening() = 0;
  virtual void changeVolume() = 0;
  virtual void changeLight() = 0;
  virtual const char *wifiState() = 0;
  virtual void openWifiSetup() = 0;  // with a phone
  virtual void lookForWifi() = 0;
  virtual int wifis() = 0;           // -1 while it is still looking
  virtual const char *wifiNameOf(int i) = 0;
  virtual int wifiBars(int i) = 0;   // 1 to 3
  virtual bool wifiLocked(int i) = 0;
  virtual void joinWifi(const char *name, const char *pass) = 0;
  virtual Joining joining() = 0;
  virtual void clockNow(int &minuteOfDay, int &weekday) = 0;
  virtual void setClock(int minuteOfDay, int weekday) = 0;
  virtual void save() = 0;
};

class Menu {
 public:
  enum Page : uint8_t { Closed, Home, Alarms, EditAlarm, Timers, EditTimer, Pictures, Sounds, Settings, SetClock, Networks, Password, Join };

  Menu(LGFX_Sprite &canvas, Buddy &buddy, Helper &helper) : c_(canvas), b_(buddy), h_(helper) {}

  bool open() const { return page_ != Closed; }
  bool showsPicture() const { return page_ == Pictures; }
  Page page() const { return page_; }
  void show(uint32_t now) { touchedAt_ = now; go(Home); }
  void showSetClock(uint32_t now) { touchedAt_ = now; openSetClock(); }

  void showWifi(uint32_t now) { touchedAt_ = now; fromClock_ = true; openWifi(); }
  bool choosingWifi() const { return page_ == Networks || page_ == Password || page_ == Join; }

  void close() {
    if (page_ == Closed) return;
    h_.listen(-1);
    h_.save();
    page_ = Closed;
  }

  // A finger lands on the screen.
  void press(int x, int y, uint32_t now) {
    touchedAt_ = pressedAt_ = repeatedAt_ = now;
    held_ = None;
    typeKey();  // two quick taps: the first one counts too
    for (int i = hits_ - 1; i >= 0; i--) {
      const Hit &h = hit_[i];
      if (x < h.x || y < h.y || x >= h.x + h.w || y >= h.y + h.h) continue;
      if (h.what >= FirstRepeat) { held_ = h.what; heldArg_ = h.arg; }
      act(h.what, h.arg);
      return;
    }
    if (page_ == Password) key_ = keyAt(x, y);
  }

  // Call often: + and - keep counting while a finger stays on them.
  // On the keyboard the finger can slide to another key: the letter is typed
  // when the finger leaves the glass.
  void tick(bool down, uint32_t now, int x = -1, int y = -1) {
    if (!open()) return;
    if (!down) held_ = None;
    if (down) touchedAt_ = now;
    if (held_ != None && now - pressedAt_ > 500 && now - repeatedAt_ > 130) {
      repeatedAt_ = now;
      act(held_, heldArg_, now - pressedAt_ > 2500 ? 5 : 1);
    }
    if (key_ >= 0) {
      if (!down) typeKey();
      else if (keys_[key_].code == BACK) {
        if (now - pressedAt_ > 500 && now - repeatedAt_ > 130) { repeatedAt_ = now; rubOut(); rubbed_ = true; }
      } else if (x >= 0) {
        int k = keyAt(x, y);
        if (k >= 0 && keys_[k].code != BACK) key_ = k;
      }
    }
    if (page_ == Join) {
      Joining j = h_.joining();
      if (j == Joining::Busy) touchedAt_ = doneAt_ = now;
      else if (j == Joining::Done && now - doneAt_ > 4000) { b_.goHome(); close(); return; }
    }
    // Finding the password of a WiFi box can take a while.
    if (now - touchedAt_ > (choosingWifi() ? 300000 : 60000) && !h_.listening()) close();
  }

  void draw() {
    hits_ = 0;
    switch (page_) {
      case Home: drawHome(); break;
      case Alarms: drawAlarms(); break;
      case EditAlarm: drawEditAlarm(); break;
      case Timers: drawTimers(); break;
      case EditTimer: drawEditTimer(); break;
      case Pictures: drawPictures(); break;
      case Sounds: drawSounds(); break;
      case Settings: drawSettings(); break;
      case SetClock: drawSetClock(); break;
      case Networks: drawNetworks(); break;
      case Password: drawPassword(); break;
      case Join: drawJoin(); break;
      case Closed: break;
    }
  }

 private:
  enum What : uint8_t {
    None, Close, GoTo, Add, Open, Edit, Switch, Up, Down, Save, Delete, Day, SetKind, PictureStep, ForAlarm, SoundStep,
    Listen, Dim, Voice, Wifi, ToClock, ByHand,
    LookAgain, PickWifi, WithPhone, Show, Connect, Retype, LeaveWifi,
    FirstRepeat, Hour = FirstRepeat, Minute, Length, Break, Name, Volume, Light
  };
  struct Hit { int16_t x, y, w, h; What what; int8_t arg; };

  LGFX_Sprite &c_;
  Buddy &b_;
  Helper &h_;
  Page page_ = Closed;
  Hit hit_[24];
  int hits_ = 0;
  uint32_t touchedAt_ = 0, pressedAt_ = 0, repeatedAt_ = 0;
  What held_ = None;
  int heldArg_ = 0;
  int first_ = 0;         // first row of a list on the screen
  int editing_ = -1;      // -1 is a new one; timers: 0 study, 1 exercise, 2 and up own
  bool sure_ = false;     // Delete was pressed once
  bool forAlarm_ = true;  // which sound is being chosen
  Alarm alarm_ = {};
  OwnTimer timer_ = {};
  uint16_t break_ = 10;
  int weekday_ = 1;

  // The keyboard
  enum : char { SHIFT = 1, BACK, LAYOUT, SWAP };
  struct Key { int16_t x, y, w; char code; };
  static const int KEYS_TOP = 84, KEY_H = 39;
  Key keys_[40];
  int keyCount_ = 0, key_ = -1;  // the key under the finger, or -1
  char ssid_[33] = "", pass_[64] = "";
  bool locked_ = true, caps_ = false, azerty_ = true, shown_ = false, rubbed_ = false, fromClock_ = false;
  uint8_t layout_ = 0;  // 0 letters, 1 numbers and signs, 2 more signs
  uint32_t doneAt_ = 0;

  static const uint32_t CARD = 0x262A40, BUTTON = 0x3A4060, ACCENT = 0xE8365Cu, GOOD = 0x23A06Bu, INK = 0xFFFFFFu,
                        SOFT = 0xB9BED2u;
  static const int ROWS = 3;

  void go(Page p) {
    page_ = p;
    sure_ = false;
    first_ = 0;
    hits_ = 0;  // the old buttons are gone
    held_ = None;
    key_ = -1;
  }

  void act(What what, int arg, int times = 1) {
    if (what != Delete) sure_ = false;
    switch (what) {
      case Close: close(); break;
      case GoTo:
        if (page_ == Sounds) h_.listen(-1);
        if (page_ == Pictures || page_ == Sounds || page_ == Settings) h_.save();
        go((Page)arg);
        break;
      case Up: first_ = first_ > ROWS ? first_ - ROWS : 0; break;
      case Down: first_ += ROWS; break;
      case Add:
        editing_ = -1;
        if (page_ == Alarms) {
          alarm_ = {7 * 60, true, 0x7F, Kind::Alarm};
          go(EditAlarm);
        } else {
          timer_ = {0, 15};
          go(EditTimer);
        }
        break;
      case Switch: b_.alarms[arg].on = !b_.alarms[arg].on; h_.save(); break;
      case Edit:
        editing_ = arg;
        if (page_ == Alarms) {
          alarm_ = b_.alarms[arg];
          go(EditAlarm);
        } else {
          break_ = b_.breakMin;
          timer_ = arg == 0 ? OwnTimer{0, b_.studyMin} : arg == 1 ? OwnTimer{0, b_.exerciseMin} : b_.timers[arg - 2];
          go(EditTimer);
        }
        break;
      case Open: {
        Mode m = arg == 0 ? Mode::Study : arg == 1 ? Mode::Exercise : Mode::Own;
        int own = arg < 2 ? 0 : arg - 2;
        if (b_.mode != m || (m == Mode::Own && b_.own != own)) b_.setMode(m, own);
        b_.cover = Cover::None;
        close();
        break;
      }
      case Hour: alarm_.at = (alarm_.at + arg * 60 + 1440) % 1440; break;
      case Minute: {
        int m = (alarm_.at % 60 + arg * times + 60) % 60;
        alarm_.at = alarm_.at / 60 * 60 + m;
        break;
      }
      case Day:
        if (page_ == SetClock) weekday_ = arg;
        else alarm_.days ^= 1 << arg;
        break;
      case SetKind: alarm_.kind = (Kind)arg; break;
      case Length: timer_.minutes = clamp(timer_.minutes + arg * times, 1, 180); break;
      case Break: break_ = clamp(break_ + arg * times, 1, 180); break;
      case Name: timer_.name = (timer_.name + arg + TIMER_NAME_COUNT) % TIMER_NAME_COUNT; break;
      case Save: keep(); break;
      case Delete: remove(); break;
      case PictureStep: h_.usePicture((h_.pictureNow() + arg + h_.pictures()) % h_.pictures()); break;
      case ForAlarm: h_.listen(-1); forAlarm_ = arg; break;
      case SoundStep: {
        bool on = h_.listening();
        h_.useSound(forAlarm_, (h_.soundNow(forAlarm_) + arg + h_.sounds()) % h_.sounds());
        if (on) h_.listen(h_.soundNow(forAlarm_));
        break;
      }
      case Listen: h_.listen(h_.listening() ? -1 : h_.soundNow(forAlarm_)); break;
      case Volume: h_.volume = clamp(h_.volume + arg * 10, 10, 100); h_.changeVolume(); break;
      case Light: h_.light = clamp(h_.light + arg * 10, 10, 100); h_.changeLight(); break;
      case Dim: h_.dimAtNight = !h_.dimAtNight; break;
      case Voice:
        h_.voice = !h_.voice;
        if (h_.voice) h_.changeVolume();
        break;
      case ToClock: b_.goHome(); close(); break;
      case ByHand: openSetClock(); break;
      case Wifi: fromClock_ = false; openWifi(); break;
      case WithPhone: h_.openWifiSetup(); close(); break;
      case LookAgain: h_.lookForWifi(); first_ = 0; break;
      case LeaveWifi:
        if (fromClock_) close();
        else go(Settings);
        break;
      case PickWifi:
        if (arg >= h_.wifis()) break;
        if (strcmp(ssid_, h_.wifiNameOf(arg))) pass_[0] = 0;  // another network, another password
        snprintf(ssid_, sizeof ssid_, "%s", h_.wifiNameOf(arg));
        locked_ = h_.wifiLocked(arg);
        if (locked_) typePassword();
        else connect();
        break;
      case Show: shown_ = !shown_; break;
      case Retype: typePassword(); break;
      case Connect: connect(); break;
      case None: break;
    }
  }

  static int clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

  void openWifi() {
    h_.lookForWifi();
    go(Networks);
  }

  void typePassword() {
    layout_ = 0;
    caps_ = shown_ = false;
    go(Password);
  }

  void connect() {
    h_.joinWifi(ssid_, locked_ ? pass_ : "");
    go(Join);
  }

  // ---- The keyboard ----
  void addKeys(const char *row, int line, int x, int w) {
    for (; *row; row++, x += w) keys_[keyCount_++] = {(int16_t)x, (int16_t)(KEYS_TOP + line * KEY_H), (int16_t)w, *row};
  }

  void layKeys() {
    static const char *rows[4][3] = {{"azertyuiop", "qsdfghjklm", "wxcvbn"},
                                     {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
                                     {"1234567890", "-_.@!?#$&*", "+=/:;,"},
                                     {"\"'()[]{}<>", "%^~`|\\", ""}};
    const char *const *r = rows[layout_ ? layout_ + 1 : azerty_ ? 0 : 1];
    keyCount_ = 0;
    for (int line = 0; line < 3; line++) {
      int n = strlen(r[line]), w = line == 2 ? (n > 6 ? 32 : 38) : 32;
      addKeys(r[line], line, (320 - n * w) / 2, w);
    }
    const int16_t third = KEYS_TOP + 2 * KEY_H, last = KEYS_TOP + 3 * KEY_H;
    keys_[keyCount_++] = {0, third, 46, SHIFT};
    keys_[keyCount_++] = {274, third, 46, BACK};
    keys_[keyCount_++] = {0, last, 60, LAYOUT};
    if (!layout_) keys_[keyCount_++] = {60, last, 88, SWAP};
    int16_t from = layout_ ? 60 : 148;
    keys_[keyCount_++] = {from, last, (int16_t)(320 - from), ' '};
  }

  char typed(char code) const { return caps_ && !layout_ && code >= 'a' && code <= 'z' ? code - 32 : code; }

  int keyAt(int x, int y) {
    layKeys();
    for (int i = 0; i < keyCount_; i++) {
      const Key &k = keys_[i];
      if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + KEY_H) return i;
    }
    return -1;
  }

  void rubOut() {
    size_t n = strlen(pass_);
    if (n) pass_[n - 1] = 0;
  }

  void typeKey() {
    if (key_ < 0) return;
    char code = keys_[key_].code;
    key_ = -1;
    size_t n = strlen(pass_);
    if (code == BACK) {
      if (!rubbed_) rubOut();
    } else if (code == SHIFT) {
      if (layout_) layout_ = 3 - layout_;
      else caps_ = !caps_;
    } else if (code == LAYOUT) layout_ = !layout_;
    else if (code == SWAP) azerty_ = !azerty_;
    else if (n < sizeof pass_ - 1) {
      pass_[n] = typed(code);
      pass_[n + 1] = 0;
    }
    rubbed_ = false;
  }

  void openSetClock() {
    int at = 12 * 60;
    h_.clockNow(at, weekday_);
    alarm_.at = at;
    go(SetClock);
  }

  void keep() {
    if (page_ == SetClock) { h_.setClock(alarm_.at, weekday_); b_.goHome(); close(); return; }
    if (page_ == EditAlarm) {
      alarm_.on = true;
      if (editing_ >= 0) b_.alarms[editing_] = alarm_;
      else if (b_.alarmCount < MAX_ALARMS) b_.alarms[b_.alarmCount++] = alarm_;
      go(Alarms);
    } else {
      if (editing_ == 0) { b_.studyMin = timer_.minutes; b_.breakMin = break_; }
      else if (editing_ == 1) b_.exerciseMin = timer_.minutes;
      else if (editing_ > 1) b_.timers[editing_ - 2] = timer_;
      else if (b_.timerCount < MAX_TIMERS) b_.timers[b_.timerCount++] = timer_;
      go(Timers);
    }
    h_.save();
  }

  void remove() {
    if (!sure_) { sure_ = true; return; }  // ask once more
    sure_ = false;
    if (page_ == EditAlarm) { b_.deleteAlarm(editing_); go(Alarms); }
    else if (page_ == EditTimer) { b_.deleteTimer(editing_ - 2); go(Timers); }
    else if (page_ == Pictures) h_.deletePicture(h_.pictureNow());
    else if (page_ == Sounds) { h_.listen(-1); h_.deleteSound(h_.soundNow(forAlarm_)); }
    h_.save();
  }

  // ---- Drawing. Each button is drawn and made touchable in one go. ----
  uint32_t ink(uint32_t rgb) { return c_.color888(rgb >> 16, rgb >> 8 & 255, rgb & 255); }

  void text(const char *s, int x, int y, textdatum_t datum = middle_center, uint32_t colour = INK) {
    c_.setTextDatum(datum);
    c_.setTextColor(colour);
    c_.drawString(s, x, y);
  }

  void small() { c_.setFont(&fonts::FreeSansBold9pt7b); }
  void medium() { c_.setFont(&fonts::FreeSansBold12pt7b); }
  void large() { c_.setFont(&fonts::FreeSansBold18pt7b); }

  void touch(int x, int y, int w, int h, What what, int arg = 0) {
    if (hits_ < (int)(sizeof hit_ / sizeof *hit_)) hit_[hits_++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, what, (int8_t)arg};
  }

  void button(int x, int y, int w, int h, const char *label, What what, int arg = 0, uint32_t colour = BUTTON) {
    c_.fillRoundRect(x, y, w, h, 8, ink(colour));
    text(label, x + w / 2, y + h / 2);
    touch(x, y, w, h, what, arg);
  }

  // A round - or +, or an arrow, drawn with lines so it is sharp.
  void sign(int x, int y, int w, int h, char s, What what, int arg) {
    c_.fillRoundRect(x, y, w, h, 8, ink(BUTTON));
    drawSign(x + w / 2, y + h / 2, s);
    touch(x, y, w, h, what, arg);
  }

  void drawSign(int cx, int cy, char s) {
    uint32_t k = ink(INK);
    if (s == '-' || s == '+') c_.fillRect(cx - 9, cy - 1, 19, 3, k);
    if (s == '+') c_.fillRect(cx - 1, cy - 9, 3, 19, k);
    if (s == '<') c_.fillTriangle(cx + 6, cy - 9, cx + 6, cy + 9, cx - 7, cy, k);
    if (s == '>') c_.fillTriangle(cx - 6, cy - 9, cx - 6, cy + 9, cx + 7, cy, k);
    if (s == '^') c_.fillTriangle(cx - 9, cy + 6, cx + 9, cy + 6, cx, cy - 7, k);
    if (s == 'v') c_.fillTriangle(cx - 9, cy - 6, cx + 9, cy - 6, cx, cy + 7, k);
  }

  void header(const char *title, Page back) {
    small();
    button(4, 4, 68, 38, "Back", GoTo, back);
    medium();
    text(title, 160, 23);
    small();
  }

  void deleteButton(int x, int y, int w, int h) {
    button(x, y, w, h, sure_ ? "Sure?" : "Delete", Delete, 0, sure_ ? ACCENT : BUTTON);
  }

  void drawHome() {
    medium();
    text("Menu", 160, 23);
    small();
    button(4, 4, 68, 38, "Clock", ToClock);
    button(248, 4, 68, 38, "Close", Close);
    medium();
    static const char *names[] = {"Alarms", "Timers", "Pictures", "Sounds", "Settings"};
    static const Page pages[] = {Alarms, Timers, Pictures, Sounds, Settings};
    for (int i = 0; i < 5; i++)
      button(i == 4 ? 6 : 6 + i % 2 * 156, 50 + i / 2 * 63, i == 4 ? 308 : 152, 57, names[i], GoTo, pages[i], CARD);
  }

  int rows(int count) {
    if (first_ >= count) first_ = count ? (count - 1) / ROWS * ROWS : 0;
    if (count > ROWS) {
      if (first_ > 0) sign(276, 50, 40, 86, '^', Up, 0);
      if (first_ + ROWS < count) sign(276, 142, 40, 86, 'v', Down, 0);
    }
    return count > ROWS ? 268 : 312;
  }

  static void daysText(char *out, size_t size, uint8_t days) {
    if (days == 0) snprintf(out, size, "Once");
    else if (days == 0x7F) snprintf(out, size, "Every day");
    else if (days == 0x3E) snprintf(out, size, "Mon to Fri");
    else if (days == 0x41) snprintf(out, size, "Weekend");
    else {
      static const char *two[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
      out[0] = 0;
      for (int i = 1; i <= 7; i++)
        if (days >> i % 7 & 1) {
          if (*out) strncat(out, " ", size - strlen(out) - 1);
          strncat(out, two[i % 7], size - strlen(out) - 1);
        }
    }
  }

  void drawAlarms() {
    header("Alarms", Home);
    if (b_.alarmCount < MAX_ALARMS) button(248, 4, 68, 38, "+ Add", Add, 0, ACCENT);
    if (!b_.alarmCount) text("No alarms yet. Tap + Add.", 160, 130, middle_center, SOFT);
    int w = rows(b_.alarmCount);
    for (int i = first_; i < b_.alarmCount && i < first_ + ROWS; i++) {
      const Alarm &a = b_.alarms[i];
      int y = 50 + (i - first_) * 62;
      c_.fillRoundRect(4, y, w, 56, 8, ink(CARD));
      touch(4, y, w - 78, 56, Edit, i);
      char s[32];
      snprintf(s, sizeof s, "%02u:%02u", a.at / 60, a.at % 60);
      large();
      text(s, 12, y + 21, middle_left, a.on ? INK : SOFT);
      small();
      static const char *kinds[] = {"", "Exercise", "Study"};
      text(kinds[(int)a.kind], 106, y + 20, middle_left, SOFT);
      daysText(s, sizeof s, a.days);
      c_.setFont(&fonts::FreeSans9pt7b);
      text(s, 12, y + 45, middle_left, SOFT);
      small();
      int x = 4 + w - 70;  // the on and off switch
      c_.fillRoundRect(x, y + 13, 58, 30, 15, ink(a.on ? GOOD : BUTTON));
      c_.fillCircle(a.on ? x + 43 : x + 15, y + 28, 11, ink(INK));
      touch(x - 8, y, 78, 56, Switch, i);
    }
  }

  void drawEditAlarm() {
    small();
    button(4, 4, 68, 38, "Back", GoTo, Alarms);
    button(248, 4, 68, 38, "Save", Save, 0, GOOD);
    medium();
    text(editing_ < 0 ? "New alarm" : "Alarm", 160, 23);
    timeButtons();
    static const char *kinds[] = {"Alarm", "Exercise", "Study"};
    for (int i = 0; i < 3; i++) button(4 + i * 105, 156, 102, 36, kinds[i], SetKind, i, (int)alarm_.kind == i ? ACCENT : BUTTON);
    if (editing_ >= 0) deleteButton(4, 200, 102, 36);
    char list[32];
    daysText(list, sizeof list, alarm_.days);
    c_.setFont(&fonts::FreeSans9pt7b);
    text(list, 312, 218, middle_right, SOFT);
  }

  void drawSetClock() {
    small();
    button(4, 4, 68, 38, "Back", Close);
    button(248, 4, 68, 38, "Save", Save, 0, GOOD);
    medium();
    text("Set clock", 160, 23);
    timeButtons();
    c_.setFont(&fonts::FreeSans9pt7b);
    text("With WiFi, the clock sets itself.", 160, 176, middle_center, SOFT);
    text("By hand, set it again after unplugging.", 160, 200, middle_center, SOFT);
  }

  // The hour, the minutes and the seven days.
  void timeButtons() {
    char s[8];
    c_.setFont(&fonts::FreeSansBold24pt7b);
    snprintf(s, sizeof s, "%02u", alarm_.at / 60);
    text(s, 81, 74);
    text(":", 160, 71);
    snprintf(s, sizeof s, "%02u", alarm_.at % 60);
    text(s, 239, 74);
    sign(4, 50, 46, 50, '-', Hour, -1);
    sign(110, 50, 42, 50, '+', Hour, 1);
    sign(168, 50, 42, 50, '-', Minute, -1);
    sign(270, 50, 46, 50, '+', Minute, 1);
    small();
    static const char *days[] = {"S", "M", "T", "W", "T", "F", "S"};
    for (int i = 0; i < 7; i++) {
      int d = (i + 1) % 7;  // Monday first
      bool on = page_ == SetClock ? d == weekday_ : alarm_.days >> d & 1;
      button(4 + i * 45, 108, 42, 40, days[d], Day, d, on ? GOOD : BUTTON);
    }
  }

  void drawTimers() {
    header("Timers", Home);
    if (b_.timerCount < MAX_TIMERS) button(248, 4, 68, 38, "+ Add", Add, 0, ACCENT);
    int count = 2 + b_.timerCount, w = rows(count);
    for (int i = first_; i < count && i < first_ + ROWS; i++) {
      int y = 50 + (i - first_) * 62;
      c_.fillRoundRect(4, y, w, 56, 8, ink(CARD));
      touch(4, y, w - 74, 56, Open, i);
      char s[32];
      medium();
      text(i == 0 ? "Study" : i == 1 ? "Exercise" : TIMER_NAMES[b_.timers[i - 2].name], 12, y + 19, middle_left);
      if (i == 0) snprintf(s, sizeof s, "%u min, break %u min", b_.studyMin, b_.breakMin);
      else snprintf(s, sizeof s, "%u min", i == 1 ? b_.exerciseMin : b_.timers[i - 2].minutes);
      c_.setFont(&fonts::FreeSans9pt7b);
      text(s, 12, y + 43, middle_left, SOFT);
      small();
      button(4 + w - 66, y + 6, 60, 44, "Edit", Edit, i);
    }
  }

  void amount(int y, const char *what, int v, What act, const char *unit) {
    char s[16];
    small();
    text(what, 8, y + 25, middle_left, SOFT);
    sign(100, y, 52, 50, '-', act, -1);
    sign(264, y, 52, 50, '+', act, 1);
    snprintf(s, sizeof s, "%d%s", v, unit);
    large();
    text(s, 208, y + 25);
    small();
  }

  void drawEditTimer() {
    small();
    button(4, 4, 68, 38, "Back", GoTo, Timers);
    button(248, 4, 68, 38, "Save", Save, 0, GOOD);
    medium();
    text(editing_ == 0 ? "Study" : editing_ == 1 ? "Exercise" : editing_ < 0 ? "New timer" : "Timer", 160, 23);
    int y = 58;
    if (editing_ < 0 || editing_ > 1) {
      sign(4, y, 52, 50, '<', Name, -1);
      sign(264, y, 52, 50, '>', Name, 1);
      medium();
      text(TIMER_NAMES[timer_.name], 160, y + 25);
      y += 62;
    }
    amount(y, "Minutes", timer_.minutes, Length, "");
    if (editing_ == 0) amount(y + 62, "Break", break_, Break, "");
    if (editing_ > 1) deleteButton(4, 196, 102, 40);
  }

  void drawPictures() {
    // The picture itself is the background here.
    small();
    button(4, 4, 68, 38, "Back", GoTo, Home);
    int now = h_.pictureNow();
    if (h_.pictures() > 1) {
      sign(4, 90, 44, 60, '<', PictureStep, -1);
      sign(272, 90, 44, 60, '>', PictureStep, 1);
    }
    if (h_.canDeletePicture(now)) deleteButton(236, 4, 80, 38);
    c_.fillRoundRect(60, 204, 200, 30, 8, ink(CARD));
    char s[40];
    snprintf(s, sizeof s, "%s  %d/%d", h_.pictureName(now), now + 1, h_.pictures());
    text(s, 160, 219);
  }

  void drawSounds() {
    header("Sounds", Home);
    button(4, 52, 154, 40, "Alarm", ForAlarm, 1, forAlarm_ ? ACCENT : BUTTON);
    button(162, 52, 154, 40, "Timer end", ForAlarm, 0, forAlarm_ ? BUTTON : ACCENT);
    int now = h_.soundNow(forAlarm_);
    c_.fillRoundRect(4, 102, 312, 62, 8, ink(CARD));
    sign(8, 107, 52, 52, '<', SoundStep, -1);
    sign(260, 107, 52, 52, '>', SoundStep, 1);
    medium();
    if (c_.textWidth(h_.soundName(now)) > 190) small();
    text(h_.soundName(now), 160, 133);
    small();
    button(4, 176, 154, 52, h_.listening() ? "Stop" : "Listen", Listen, 0, GOOD);
    if (h_.canDeleteSound(now)) deleteButton(162, 176, 154, 52);
  }

  void drawSettings() {
    header("Settings", Home);
    amount(48, "Volume", h_.volume, Volume, "%");
    amount(104, "Light", h_.light, Light, "%");
    button(4, 162, 176, 34, h_.dimAtNight ? "Dark at night: on" : "Dark at night: off", Dim, 0, h_.dimAtNight ? GOOD : BUTTON);
    button(186, 162, 130, 34, h_.voice ? "Voice: on" : "Voice: off", Voice, 0, h_.voice ? GOOD : BUTTON);
    button(186, 202, 60, 34, "WiFi", Wifi);
    button(250, 202, 66, 34, "Clock", ByHand);
    c_.setFont(&fonts::FreeSans9pt7b);
    text(h_.wifiState(), 8, 219, middle_left, SOFT);
  }

  // ---- WiFi without a phone ----
  // Shows a name that may be long, or have letters this font does not know.
  void name(const char *s, int x, int y, int room, textdatum_t datum, uint32_t colour = INK) {
    char out[36];
    int n = 0;
    for (; *s && n < 32; s++) {
      if ((*s & 0xC0) == 0x80) continue;  // the rest of a letter that takes more bytes
      out[n++] = *s >= 32 && *s < 127 ? *s : '?';
    }
    out[n] = 0;
    while (n > 3 && c_.textWidth(out) > room) strcpy(out + --n - 2, "..");
    text(out, x, y, datum, colour);
  }

  void drawNetworks() {
    small();
    button(4, 4, 68, 38, "Back", LeaveWifi);
    button(248, 4, 68, 38, "Phone", WithPhone);
    medium();
    text("Your WiFi", 160, 23);
    small();
    int count = h_.wifis();
    if (count < 0) { text("Looking for WiFi...", 160, 130, middle_center, SOFT); return; }
    if (!count) text("No WiFi found. I only see 2.4 GHz.", 160, 90, middle_center, SOFT);
    int w = rows(count + 1);  // the last row looks again
    for (int i = first_; i <= count && i < first_ + ROWS; i++) {
      int y = 50 + (i - first_) * 62;
      if (!count) y += 62;
      if (i == count) { button(4, y, w, 56, "Look again", LookAgain); break; }
      c_.fillRoundRect(4, y, w, 56, 8, ink(CARD));
      touch(4, y, w, 56, PickWifi, i);
      name(h_.wifiNameOf(i), 14, y + 20, w - 66, middle_left);
      c_.setFont(&fonts::FreeSans9pt7b);
      text(h_.wifiLocked(i) ? "Password" : "Open", 14, y + 42, middle_left, SOFT);
      small();
      for (int b = 0; b < 3; b++) c_.fillRect(w - 36 + b * 11, y + 32 - b * 8, 7, 10 + b * 8, ink(b < h_.wifiBars(i) ? GOOD : BUTTON));
    }
  }

  void drawPassword() {
    small();
    button(4, 4, 68, 38, "Back", GoTo, Networks);
    size_t n = strlen(pass_);
    if (n >= 8) button(236, 4, 80, 38, "Connect", Connect, 0, GOOD);  // no WiFi password is shorter
    name(ssid_, 154, 23, 154, middle_center);

    c_.fillRoundRect(4, 46, 244, 34, 6, ink(INK));
    button(252, 46, 64, 34, shown_ ? "Hide" : "Show", Show);
    if (!n) {
      c_.setFont(&fonts::FreeSans9pt7b);
      text("Type its password", 12, 63, middle_left, 0x6A7088);
    } else {
      // In this font 0 and O, and 1, l and I, look different.
      c_.setFont(&fonts::FreeMonoBold12pt7b);
      char out[17];
      size_t from = n > 16 ? n - 16 : 0;
      for (size_t i = from; i <= n; i++) out[i - from] = !pass_[i] || shown_ || i + 1 == n ? pass_[i] : '*';
      text(out, 10, 63, middle_left, 0x12162A);
    }

    layKeys();
    for (int i = 0; i < keyCount_; i++) {
      const Key &k = keys_[i];
      int cx = k.x + k.w / 2, cy = k.y + KEY_H / 2;
      bool special = k.code < ' ';
      uint32_t colour = i == key_ || (k.code == SHIFT && caps_ && !layout_) ? ACCENT : special ? CARD : BUTTON;
      c_.fillRoundRect(k.x + 1, k.y + 1, k.w - 2, KEY_H - 3, 5, ink(colour));
      small();
      if (k.code == SHIFT && !layout_) drawSign(cx, cy, '^');
      else if (k.code == SHIFT) text(layout_ == 1 ? "#%" : "12", cx, cy);
      else if (k.code == BACK) drawSign(cx, cy, '<');
      else if (k.code == LAYOUT) text(layout_ ? "ABC" : "123", cx, cy);
      else if (k.code == SWAP) text(azerty_ ? "AZERTY" : "QWERTY", cx, cy);
      else if (k.code == ' ') text("Space", cx, cy);
      else {
        char s[2] = {typed(k.code), 0};
        c_.setFont(&fonts::FreeMonoBold12pt7b);
        text(s, cx, cy);
      }
    }
    // A finger hides its key, so show the letter above it.
    if (key_ >= 0 && keys_[key_].code > ' ') {
      const Key &k = keys_[key_];
      int x = clamp(k.x + k.w / 2 - 24, 0, 272);
      c_.fillRoundRect(x, k.y - 52, 48, 48, 8, ink(ACCENT));
      char s[2] = {typed(k.code), 0};
      c_.setFont(&fonts::FreeMonoBold24pt7b);
      text(s, x + 24, k.y - 28);
    }
  }

  void drawJoin() {
    Joining j = h_.joining();
    medium();
    name(ssid_, 160, 60, 300, middle_center);
    if (j == Joining::Busy) { text("Connecting...", 160, 110, middle_center, SOFT); return; }
    small();
    if (j == Joining::Done) {
      medium();
      text("Connected!", 160, 105, middle_center, 0x7BE8A8);
      small();
      text("The clock sets itself now.", 160, 140, middle_center);
      button(90, 180, 140, 48, "Clock", ToClock, 0, GOOD);
      return;
    }
    if (j == Joining::WrongPassword) {
      text("That password does not work.", 160, 105);
      text("Check capitals, 0 and O, 1 and l.", 160, 130, middle_center, SOFT);
    } else if (j == Joining::NotFound) text("I cannot find this WiFi any more.", 160, 115);
    else {
      text("It does not answer.", 160, 105);
      text("Check the password or come closer.", 160, 130, middle_center, SOFT);
    }
    button(10, 180, 146, 48, "Other WiFi", GoTo, Networks);
    if (locked_) button(164, 180, 146, 48, "Password", Retype, 0, GOOD);
    else button(164, 180, 146, 48, "Try again", Connect, 0, GOOD);
  }
};
