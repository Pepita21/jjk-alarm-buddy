// A clip is a short animation: many small JPG pictures in a row.
#pragma once
#include <stdint.h>

struct Clip {
  const uint8_t *data;    // all pictures, one after the other
  const uint32_t *at;     // where each picture starts, and where the last one ends
  uint16_t frames;
  uint16_t frameMs;       // how long each picture stays
  uint16_t loopFrom;      // the part from here to the end repeats while it rings

  uint32_t lengthMs() const { return (uint32_t)frames * frameMs; }

  // Which picture belongs to this moment. If the board is slow, pictures are
  // skipped, so the animation always has the right speed.
  int once(uint32_t ms) const {
    uint32_t f = ms / frameMs;
    return f < frames ? f : -1;
  }
  // The repeating part runs forwards and backwards, so it never jumps.
  int loop(uint32_t ms) const {
    uint32_t n = frames - loopFrom;
    if (n < 2) return frames - 1;
    uint32_t f = ms / frameMs % (2 * n - 2);
    return loopFrom + (f < n ? f : 2 * n - 2 - f);
  }
};
