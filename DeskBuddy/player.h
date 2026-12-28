// Shows clips. One half of the chip unpacks the next picture while the other
// half draws, so the animation stays smooth and the touch keeps working.
#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <atomic>
#include "clips.h"

class ClipPlayer {
  enum State : int { Free, Asked, Ready };
  LGFX_Sprite a_, b_;
  LGFX_Sprite *show_ = &a_, *next_ = &b_;
  const Clip *shown_ = nullptr, *asked_ = nullptr;
  int shownFrame_ = -1, askedFrame_ = -1;
  std::atomic<int> state_{Free};
  TaskHandle_t task_ = nullptr;
  bool ok_ = false, good_ = false;

  static void taskEntry(void *me) { static_cast<ClipPlayer *>(me)->run(); }
  void run() {
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      if (state_ != Asked) continue;
      uint32_t from = millis();
      const Clip &c = *asked_;
      good_ = next_->drawJpg(c.data + c.at[askedFrame_], c.at[askedFrame_ + 1] - c.at[askedFrame_]);
      unpackMs = millis() - from;
      state_ = Ready;
    }
  }

 public:
  volatile uint32_t unpackMs = 0;  // how long the last picture took

  bool begin() {
    for (LGFX_Sprite *s : {&a_, &b_}) {
      s->setPsram(true);
      s->setColorDepth(16);
      if (!s->createSprite(320, 240)) return false;
    }
    ok_ = xTaskCreatePinnedToCore(taskEntry, "clips", 8192, this, 1, &task_, 0) == pdPASS;
    return ok_;
  }

  // Asks for a picture and returns the newest one of this clip that is ready,
  // or nullptr when there is none yet.
  const uint8_t *frame(const Clip &clip, int wanted) {
    if (!ok_ || wanted < 0) return nullptr;
    if (state_ == Ready) {
      if (good_) {
        std::swap(show_, next_);
        shown_ = asked_;
        shownFrame_ = askedFrame_;
      }
      state_ = Free;
    }
    if (state_ == Free && (shown_ != &clip || shownFrame_ != wanted)) {
      asked_ = &clip;
      askedFrame_ = wanted;
      state_ = Asked;
      xTaskNotifyGive(task_);
    }
    return shown_ == &clip ? (const uint8_t *)show_->getBuffer() : nullptr;
  }

  // Forget the last picture, so a new start does not flash it.
  void restart() { shown_ = nullptr; }

  // Unpacks one JPG and waits for it. Only for the start of the program.
  bool unpack(const uint8_t *jpg, uint32_t bytes, uint8_t *to, size_t size) {
    if (!a_.getBuffer() || !a_.drawJpg(jpg, bytes)) return false;
    memcpy(to, a_.getBuffer(), size);
    return true;
  }
};
