// Desk Buddy: the timer, study, alarm and pat rules.
// Nothing here touches the hardware, so it can also be tested on a computer.
#pragma once
#include <stdint.h>

enum class Mode : uint8_t { Clock, Study, Exercise, Own, Pats };  // Pats is only a screen, never a timer
enum class Cover : uint8_t { None, Clock, Pats };
enum class Run : uint8_t { Idle, Running, Paused, Ringing };
enum class Pat : uint8_t { None, Single, Hold };

const uint32_t RING_LIMIT_MS = 60000;  // stop ringing by itself after a minute
const uint32_t SNOOZE_MS = 5UL * 60000;

// What an alarm is for. Exercise and Study open that timer when you stop them.
enum class Kind : uint8_t { Alarm, Exercise, Study };

struct Alarm {
  uint16_t at;   // minutes after midnight
  bool on;
  uint8_t days;  // one bit for each day, Sunday first; 0 means only once
  Kind kind;

  // weekday is 0 for Sunday.
  bool rings(int weekday) const { return on && (!days || (days >> weekday & 1)); }
};
const uint8_t MAX_ALARMS = 12;

const char *const TIMER_NAMES[] = {"Timer", "Homework", "Reading", "Music", "Drawing",
                                   "Game", "Cooking", "Nap", "Tidy up", "Bedtime"};
const uint8_t TIMER_NAME_COUNT = sizeof TIMER_NAMES / sizeof *TIMER_NAMES;
struct OwnTimer {
  uint8_t name;  // place in the list above
  uint16_t minutes;
};
const uint8_t MAX_TIMERS = 8;

// The touch glass can flicker for a moment while a finger is on it. This makes
// one calm touch out of it: a finger counts after two looks in a row, and it is
// gone only after nothing was seen for a while.
class CalmTouch {
 public:
  bool update(bool seen, uint32_t now) {
    if (seen) {
      seenAt_ = now;
      if (looks_ < 2) looks_++;
      if (looks_ == 2) down_ = true;
    } else {
      if (!down_ || now - seenAt_ >= 90) looks_ = 0;
      if (now - seenAt_ >= 90) down_ = false;
    }
    return down_;
  }

 private:
  bool down_ = false;
  uint8_t looks_ = 0;
  uint32_t seenAt_ = 0;
};

// Turns a touch into a pat or a hold.
class PatReader {
 public:
  // Forget a touch that was already used for something else, like a button.
  void ignore() { down_ = held_ = false; }

  Pat update(bool touched, uint32_t now) {
    if (touched != down_) {
      down_ = touched;
      if (down_) {
        pressedAt_ = now;
        held_ = false;
      } else if (!held_) return Pat::Single;
    }
    if (down_ && !held_ && now - pressedAt_ >= 900) {
      held_ = true;
      return Pat::Hold;
    }
    return Pat::None;
  }

 private:
  bool down_ = false, held_ = false;
  uint32_t pressedAt_ = 0;
};

class Buddy {
 public:
  // Settings, changed in the menu and saved by the main program.
  uint16_t studyMin = 45, breakMin = 10, exerciseMin = 30;
  Alarm alarms[MAX_ALARMS] = {};
  uint8_t alarmCount = 0;
  OwnTimer timers[MAX_TIMERS] = {};
  uint8_t timerCount = 0;

  Mode mode = Mode::Clock;
  uint8_t own = 0;  // which own timer is on the screen
  Run run = Run::Idle;
  Cover cover = Cover::None;  // a screen in front of the timer, which goes on behind it
  bool onBreak = false;
  bool alarmRinging = false;
  Kind ringingKind = Kind::Alarm;
  uint16_t studyDone = 0;
  bool changed = false;  // a setting changed by itself and needs saving

  uint16_t &minutes() {
    return mode == Mode::Own ? timers[own].minutes : mode == Mode::Exercise ? exerciseMin : onBreak ? breakMin : studyMin;
  }
  uint32_t fullMs() const { return const_cast<Buddy *>(this)->minutes() * 60000UL; }
  const char *name() const {
    return mode == Mode::Clock      ? "Clock"
           : mode == Mode::Exercise ? "Exercise"
           : mode == Mode::Own      ? TIMER_NAMES[timers[own].name]
           : onBreak                ? "Break"
                                    : "Study";
  }

  uint32_t leftMs(uint32_t now) const {
    if (run == Run::Idle) return fullMs();
    if (run == Run::Paused) return left_;
    if (run == Run::Ringing) return 0;
    int32_t d = (int32_t)(endAt_ - now);
    return d > 0 ? d : 0;
  }

  void setMode(Mode m, uint8_t ownTimer = 0) {
    if (m == Mode::Own && ownTimer >= timerCount) m = Mode::Clock;
    mode = m;
    own = ownTimer;
    onBreak = false;
    run = Run::Idle;
    cover = Cover::None;
  }

  // The clock is home. A countdown goes on behind it.
  void goHome() {
    if (run == Run::Idle) setMode(Mode::Clock);
    else cover = Cover::Clock;
  }
  Mode shown() const { return cover == Cover::Clock ? Mode::Clock : cover == Cover::Pats ? Mode::Pats : mode; }

  // Clock, pats, then the timers. While one counts, only that timer.
  void next() {
    if (shown() == Mode::Clock) cover = Cover::Pats;
    else if (cover == Cover::Pats) {
      if (mode == Mode::Clock) setMode(Mode::Study);
      else cover = Cover::None;
    }
    else if (run == Run::Idle) nextMode();
    else cover = Cover::Clock;
  }

  void nextMode() {
    if (mode == Mode::Clock) setMode(Mode::Study);
    else if (mode == Mode::Study) setMode(Mode::Exercise);
    else if (mode == Mode::Exercise) setMode(Mode::Own, 0);
    else setMode(Mode::Own, own + 1);  // after the last one comes the clock
  }

  void startPause(uint32_t now) {
    if (mode == Mode::Clock) return;
    if (run == Run::Running) {
      left_ = leftMs(now);
      run = Run::Paused;
    } else {
      if (run != Run::Paused) left_ = length_ = fullMs();
      endAt_ = now + left_;
      run = Run::Running;
    }
  }

  void reset() {
    run = Run::Idle;
    onBreak = false;
  }

  // The - and + buttons show only while nothing is running.
  bool canAdjust() const { return mode != Mode::Clock && run == Run::Idle; }
  void adjust(int direction) { step(minutes(), direction); }

  static void step(uint16_t &m, int direction) {
    int by = (direction > 0 ? m >= 5 : m > 5) ? 5 : 1;
    int v = m + direction * by;
    m = v < 1 ? 1 : v > 180 ? 180 : v;
  }

  void pat(Pat p, uint32_t now) {
    if (p == Pat::None) return;
    if (noisy()) { quiet(p == Pat::Hold, now); return; }
    if (p == Pat::Single && cover == Cover::None) startPause(now);
    if (p == Pat::Hold && cover != Cover::Pats) {
      if (shown() == Mode::Clock) alarmOff();  // ends a snooze
      else reset();
    }
  }

  // Stops the noise. For an alarm: off for today, or again in five minutes.
  void quiet(bool off, uint32_t now) {
    if (alarmRinging) {
      if (off) {
        alarmOff();
        if (run == Run::Idle && ringingKind != Kind::Alarm)
          setMode(ringingKind == Kind::Exercise ? Mode::Exercise : Mode::Study);
      } else {
        alarmRinging = false;
        missed_ = 0;
        snoozing_ = true;
        snoozeUntil_ = now + SNOOZE_MS;
      }
    } else if (run == Run::Ringing) stopRing();
  }

  void deleteAlarm(uint8_t i) {
    if (i >= alarmCount) return;
    for (alarmCount--; i < alarmCount; i++) alarms[i] = alarms[i + 1];
  }

  void deleteTimer(uint8_t i) {
    if (i >= timerCount) return;
    if (mode == Mode::Own && own == i) setMode(Mode::Clock);
    else if (mode == Mode::Own && own > i) own--;
    for (timerCount--; i < timerCount; i++) timers[i] = timers[i + 1];
  }

  // Call often. minuteOfDay is -1 while the time is not known yet.
  // weekday is 0 for Sunday. dayNumber is any number that changes each day.
  void tick(uint32_t now, int minuteOfDay, int weekday, int dayNumber) {
    if (run == Run::Running && leftMs(now) == 0) {
      run = Run::Ringing;
      cover = Cover::None;
      ringFrom_ = now;
      if (mode == Mode::Study && !onBreak) studyDone++;
    }
    if (run == Run::Ringing && now - ringFrom_ >= RING_LIMIT_MS) stopRing();

    bool due = false;
    if (minuteOfDay >= 0) {
      int32_t stamp = (int32_t)dayNumber * 1440 + minuteOfDay;
      if (stamp != lastAlarm_) {
        for (uint8_t i = 0; i < alarmCount; i++) {
          Alarm &a = alarms[i];
          if (a.at != minuteOfDay || !a.rings(weekday)) continue;
          due = true;
          ringingKind = a.kind;
          if (!a.days) { a.on = false; changed = true; }
        }
        if (due) lastAlarm_ = stamp;
      }
    }
    if (snoozing_ && (int32_t)(now - snoozeUntil_) >= 0) due = true;
    if (due) {
      snoozing_ = false;
      alarmRinging = true;
      alarmFrom_ = now;
    }
    if (alarmRinging && now - alarmFrom_ >= RING_LIMIT_MS) {
      // Nobody answered, so try again in five minutes, up to three times.
      alarmRinging = false;
      if (++missed_ < 3) { snoozing_ = true; snoozeUntil_ = now + SNOOZE_MS; }
      else missed_ = 0;
    }
  }

  // The alarm that rings next, as minutes after midnight, or -1 for none.
  int nextAlarm(int minuteOfDay, int weekday) const {
    int best = -1, wait = 8 * 1440;
    for (uint8_t i = 0; i < alarmCount; i++) {
      for (int day = 0; day <= 7; day++) {
        int w = day * 1440 + alarms[i].at - minuteOfDay;
        if (w <= 0 || !alarms[i].rings((weekday + day) % 7)) continue;
        if (w < wait) { wait = w; best = alarms[i].at; }
        break;
      }
    }
    return best;
  }

  void alarmOff() { alarmRinging = false; snoozing_ = false; missed_ = 0; }
  bool snoozing() const { return snoozing_; }
  bool noisy() const { return alarmRinging || run == Run::Ringing; }
  uint32_t lengthMs() const { return run == Run::Idle ? fullMs() : length_; }

 private:
  void stopRing() {
    run = Run::Idle;
    if (mode == Mode::Study) onBreak = !onBreak;  // work, break, work, ...
  }
  uint32_t endAt_ = 0, left_ = 0, length_ = 0, ringFrom_ = 0, alarmFrom_ = 0, snoozeUntil_ = 0;
  int32_t lastAlarm_ = -1;
  uint8_t missed_ = 0;
  bool snoozing_ = false;
};
