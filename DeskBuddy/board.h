// The parts of the Freenove 2.8" ESP32-S3 touch screen (FNK0104B):
// screen, touch, speaker and the small colour light.
// Pin numbers come from the maker's own examples and wiring diagram.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <LovyanGFX.hpp>

// ---- Screen ----
struct BuddyPanel : public lgfx::Panel_ILI9341_Base {
  const uint8_t *getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
        0xCF, 3, 0x00, 0xC1, 0x30,
        0xED, 4, 0x64, 0x03, 0x12, 0x81,
        0xE8, 3, 0x85, 0x00, 0x78,
        0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
        0xF7, 1, 0x20,
        0xEA, 2, 0x00, 0x00,
        0xC0, 1, 0x10,
        0xC1, 1, 0x00,
        0xC5, 2, 0x30, 0x30,
        0xC7, 1, 0xB7,
        0xB1, 2, 0x00, 0x1A,
        0xB6, 3, 0x08, 0x82, 0x27,
        0xF2, 1, 0x00,
        0x26, 1, 0x01,
        0xE0, 15, 0x0F, 0x2A, 0x28, 0x08, 0x0E, 0x08, 0x54, 0xA9, 0x43, 0x0A, 0x0F, 0x00, 0x00, 0x00, 0x00,
        0xE1, 15, 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2B, 0x56, 0x3C, 0x05, 0x10, 0x0F, 0x3F, 0x3F, 0x0F,
        0x11, 0 + CMD_INIT_DELAY, 120,
        0x29, 0 + CMD_INIT_DELAY, 20,
        0xFF, 0xFF};
    return listno == 0 ? list0 : nullptr;
  }
};

class BuddyScreen : public lgfx::LGFX_Device {
  BuddyPanel panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;

 public:
  BuddyScreen() {
    auto b = bus_.config();
    b.spi_host = SPI2_HOST;
    b.freq_write = 40000000;
    b.freq_read = 16000000;
    b.pin_sclk = 12;
    b.pin_mosi = 11;
    b.pin_miso = 13;
    b.pin_dc = 46;
    b.dma_channel = SPI_DMA_CH_AUTO;
    bus_.config(b);
    panel_.setBus(&bus_);

    auto p = panel_.config();
    p.pin_cs = 10;
    p.pin_rst = -1;
    p.offset_rotation = 4;  // same direction as the maker's examples
    p.invert = true;
    p.rgb_order = false;
    p.bus_shared = false;
    panel_.config(p);

    auto l = light_.config();
    l.pin_bl = 45;
    l.freq = 12000;
    l.pwm_channel = 7;
    light_.config(l);
    panel_.setLight(&light_);
    setPanel(&panel_);
  }
};

// ---- Touch ----
class BuddyTouch {
  static const uint8_t ADDRESS = 0x38;

 public:
  bool found = false;

  // Call Wire.begin first.
  void begin() {
    pinMode(18, OUTPUT);
    digitalWrite(18, LOW);
    delay(10);
    digitalWrite(18, HIGH);
    delay(400);
    Wire.beginTransmission(ADDRESS);
    found = Wire.endTransmission() == 0;
  }

  // True while a finger is on the glass. x is 0 to 319, y is 0 to 239.
  bool read(int &x, int &y) {
    if (!found) return false;
    Wire.beginTransmission(ADDRESS);
    Wire.write(0x02);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(ADDRESS, (uint8_t)5) != 5) return false;
    uint8_t d[5];
    for (uint8_t &v : d) v = Wire.read();
    uint8_t fingers = d[0] & 0x0F;
    if (fingers == 0 || fingers > 2) return false;
    int px = (d[1] & 0x0F) << 8 | d[2], py = (d[3] & 0x0F) << 8 | d[4];
    x = constrain(py, 0, 319);
    y = constrain(239 - px, 0, 239);
    return true;
  }
};

// ---- Sound: tunes and recordings play by themselves while the rest keeps running ----
struct Note { uint16_t hz, ms; };

class BuddySound {
  static const uint8_t CODEC = 0x18;
  static const int RATE = 16000;
  static const int AMP_OFF = 1;  // the amplifier sleeps while this pin is high
  I2SClass i2s_;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
  const Note *tune_ = nullptr;
  uint8_t length_ = 0;
  bool loops_ = false;
  const int16_t *recording_ = nullptr;
  uint32_t samples_ = 0, limit_ = 0;
  uint32_t order_ = 0;  // goes up each time something starts or stops
  volatile bool busy_ = false;

  bool set(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(CODEC);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
  }

  static void taskEntry(void *me) { static_cast<BuddySound *>(me)->run(); }

  void run() {
    static int16_t buffer[2 * 160];  // 10 ms, left and right
    const Note *tune = nullptr;
    uint8_t length = 0, position = 0;
    bool loops = false, ampOn = false;
    uint32_t seen = 0, sample = 0, quiet = 0;
    float phase = 0;
    const int16_t *recording = nullptr;
    uint32_t samples = 0, limit = 0, at = 0, played = 0;
    for (;;) {
      portENTER_CRITICAL(&lock_);
      if (order_ != seen) {
        seen = order_;
        tune = tune_;
        length = length_;
        loops = loops_;
        position = 0;
        sample = 0;
        recording = recording_;
        samples = samples_;
        limit = limit_;
        at = played = 0;
      }
      busy_ = tune || recording;
      portEXIT_CRITICAL(&lock_);
      if ((tune || recording) && !ampOn) { digitalWrite(AMP_OFF, LOW); ampOn = true; }
      for (int i = 0; i < 160; i++) {
        float v = 0;
        if (recording) {
          v = recording[at] / 22000.0f;
          if (limit) v *= min(1.0f, (limit - played) / 3200.0f);  // a soft end
          if (++at >= samples) at = 0;  // back to the start, without a gap
          if (limit && ++played >= limit) recording = nullptr;
        } else if (tune) {
          const Note &n = tune[position];
          uint32_t total = (uint32_t)n.ms * RATE / 1000;
          if (n.hz) {
            phase += 2 * PI * n.hz / RATE;
            if (phase > 2 * PI) phase -= 2 * PI;
            // Soft start and end, so the notes do not click.
            float edge = min(1.0f, min(sample, total - sample) / 80.0f);
            v = (sinf(phase) + 0.35f * sinf(3 * phase)) * edge * 0.6f;
          }
          if (++sample >= total) {
            sample = 0;
            if (++position >= length) {
              position = 0;
              if (!loops) tune = nullptr;
            }
          }
        }
        buffer[2 * i] = buffer[2 * i + 1] = (int16_t)(v * 22000);
      }
      quiet = tune || recording ? 0 : quiet + 1;
      if (ampOn && quiet > 20) { digitalWrite(AMP_OFF, HIGH); ampOn = false; }
      if (i2s_.write((uint8_t *)buffer, sizeof buffer) == 0) vTaskDelay(1);
    }
  }

 public:
  bool found = false;

  // Call Wire.begin first.
  void begin() {
    pinMode(AMP_OFF, OUTPUT);
    digitalWrite(AMP_OFF, HIGH);
    i2s_.setPins(5, 7, 8, 6, 4);  // bit clock, left/right, out, in, main clock
    if (!i2s_.begin(I2S_MODE_STD, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return;
    found = set(0x00, 0x1F);  // restart the sound chip (ES8311)
    delay(20);
    static const uint8_t setup[][2] = {
        {0x00, 0x00}, {0x00, 0x80}, {0x01, 0x3F}, {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10},
        {0x05, 0x00}, {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xFF}, {0x09, 0x0C}, {0x0A, 0x0C},
        {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10}, {0x1C, 0x6A}, {0x37, 0x08}};
    for (auto &r : setup) found &= set(r[0], r[1]);
    volume(80);
    if (found) xTaskCreatePinnedToCore(taskEntry, "sound", 4096, this, 5, nullptr, 0);
  }

  // The sound chip counts in steps of half a decibel; 191 is the recording as it is.
  void volume(uint8_t percent) { set(0x32, percent == 0 ? 0 : 197 - (100 - min<int>(percent, 100)) * 3 / 5); }

  bool playing() const { return busy_; }

  // Recordings have 16000 numbers for each second. limit is how many to play
  // in all, starting again when needed; 0 repeats until something else plays.
  void playRecording(const int16_t *data, uint32_t samples, uint32_t limit) {
    portENTER_CRITICAL(&lock_);
    tune_ = nullptr;
    recording_ = samples ? data : nullptr;
    samples_ = samples;
    limit_ = limit;
    busy_ = recording_;
    order_++;
    portEXIT_CRITICAL(&lock_);
  }

  void play(const Note *tune, uint8_t length, bool loops) {
    portENTER_CRITICAL(&lock_);
    recording_ = nullptr;
    busy_ = tune;
    tune_ = tune;
    length_ = length;
    loops_ = loops;
    order_++;
    portEXIT_CRITICAL(&lock_);
  }

  void stop() { play(nullptr, 0, false); }
};

// ---- The small colour light ----
inline void buddyLight(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(42, r, g, b); }
