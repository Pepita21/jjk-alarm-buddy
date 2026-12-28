// First test for the Freenove 2.8" ESP32-S3 touch screen (FNK0104B).
// It checks the colours, touch, speaker, WiFi and settings, one page at a time.
//
// Board:   Tools > Board > esp32 > "ESP32S3 Dev Module"
// Library: "LovyanGFX" (Tools > Manage Libraries)
//
// Tap the buttons on the screen. If touch does not work, press BOOT instead.

#include <WiFi.h>
#include "board.h"

BuddyScreen screen;
BuddyTouch touch;
BuddySound sound;

const Note TUNE[] = {{523, 150}, {659, 150}, {784, 150}, {1047, 300}, {0, 100}, {784, 150}, {1047, 400}};
const int BOOT_BUTTON = 0;
bool colourOk, touchOk, soundOk;

void title(const char *text) {
  screen.fillScreen(TFT_BLACK);
  screen.setTextDatum(top_center);
  screen.setFont(&fonts::FreeSansBold12pt7b);
  screen.setTextColor(TFT_WHITE);
  screen.drawString(text, 160, 10);
}

void line(const char *text, int y, uint16_t colour = TFT_LIGHTGREY) {
  screen.setTextDatum(top_center);
  screen.setFont(&fonts::FreeSans9pt7b);
  screen.setTextColor(colour);
  screen.drawString(text, 160, y);
}

void button(const char *text, int x, int w, uint16_t colour) {
  screen.fillRoundRect(x, 188, w, 44, 10, colour);
  screen.setTextDatum(middle_center);
  screen.setFont(&fonts::FreeSansBold12pt7b);
  screen.setTextColor(TFT_BLACK);
  screen.drawString(text, x + w / 2, 209);
}

void waitForRelease() {
  int x, y;
  while (touch.read(x, y) || digitalRead(BOOT_BUTTON) == LOW) delay(20);
  delay(60);
}

// Shows two buttons. True for the green one (right) or the BOOT button.
bool ask(const char *no, const char *yes) {
  button(no, 10, 145, TFT_ORANGE);
  button(yes, 165, 145, TFT_GREEN);
  waitForRelease();
  for (;;) {
    int x, y;
    bool boot = digitalRead(BOOT_BUTTON) == LOW;
    if (boot || (touch.read(x, y) && y > 175)) {
      bool answer = boot || x >= 160;
      waitForRelease();
      return answer;
    }
    delay(15);
  }
}

bool testColours() {
  title("1. Colours");
  const uint16_t colours[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE};
  const char *names[] = {"red", "green", "blue", "white"};
  screen.setFont(&fonts::FreeSansBold12pt7b);
  screen.setTextDatum(middle_center);
  for (int i = 0; i < 4; i++) {
    screen.fillRect(i * 80, 46, 80, 90, colours[i]);
    screen.setTextColor(i == 0 || i == 2 ? TFT_WHITE : TFT_BLACK);
    screen.drawString(names[i], i * 80 + 40, 90);
  }
  line("Does each word match its colour?", 150);
  return ask("No", "Yes");
}

bool testTouch() {
  title("2. Touch");
  if (!touch.found) {
    line("The touch part did not answer.", 80, TFT_ORANGE);
    line("Press the BOOT button to go on.", 110);
    waitForRelease();
    while (digitalRead(BOOT_BUTTON) == HIGH) delay(20);
    return false;
  }
  line("Tap every circle until it is green", 45);
  const int cx[] = {30, 290, 160, 30, 290}, cy[] = {30, 30, 120, 210, 210};
  bool hit[5] = {};
  int left = 5;
  for (int i = 0; i < 5; i++) screen.drawCircle(cx[i], cy[i], 24, TFT_WHITE);
  waitForRelease();
  while (left) {
    int x, y;
    if (digitalRead(BOOT_BUTTON) == LOW) return false;
    if (touch.read(x, y)) {
      screen.fillCircle(x, y, 2, TFT_YELLOW);
      for (int i = 0; i < 5; i++) {
        if (!hit[i] && hypot(x - cx[i], y - cy[i]) < 30) {
          hit[i] = true;
          left--;
          screen.fillCircle(cx[i], cy[i], 24, TFT_GREEN);
          sound.play(TUNE, 1, false);
        }
      }
    }
    delay(15);
  }
  delay(500);
  return true;
}

bool testSound() {
  for (;;) {
    title("3. Speaker");
    if (!sound.found) line("The sound chip did not answer.", 55, TFT_ORANGE);
    line("You should hear a short tune", 85);
    line("and see the small light change colour.", 110);
    sound.play(TUNE, 7, false);
    buddyLight(40, 0, 0);
    delay(450);
    buddyLight(0, 40, 0);
    delay(450);
    buddyLight(0, 0, 40);
    delay(450);
    buddyLight(0, 0, 0);
    line("Did you hear it?", 150, TFT_WHITE);
    if (ask("Again", "Yes")) return true;
    title("3. Speaker");
    line("Still nothing? Check that the small plug", 75);
    line("of the speaker is pushed in all the way.", 100);
    line("Unplug the USB cable before you touch it.", 125);
    if (!ask("No sound", "Try again")) return false;
  }
}

void result(const char *name, bool ok, const char *help, int y) {
  screen.setTextDatum(top_left);
  screen.setFont(&fonts::FreeSans9pt7b);
  screen.setTextColor(ok ? TFT_GREEN : TFT_ORANGE);
  screen.drawString(ok ? "OK" : "!!", 14, y);
  screen.setTextColor(TFT_WHITE);
  screen.drawString(name, 50, y);
  screen.setTextColor(TFT_LIGHTGREY);
  screen.drawString(help, 125, y);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  buddyLight(0, 0, 0);
  screen.init();
  screen.setRotation(1);
  screen.setBrightness(200);
  title("Hello!");
  line("Starting the test...", 110);
  Wire.begin(16, 15, 400000);
  touch.begin();
  sound.begin();
  delay(800);
}

void loop() {
  colourOk = testColours();
  touchOk = testTouch();
  soundOk = testSound();

  title("Looking for WiFi...");
  WiFi.mode(WIFI_STA);
  int networks = WiFi.scanNetworks();
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  uint32_t flashMb = ESP.getFlashChipSize() >> 20;
  bool memoryOk = ESP.getPsramSize() > 7000000, flashOk = flashMb >= 16;

  char text[40];
  bool all = colourOk && touchOk && soundOk && networks > 0 && memoryOk && flashOk;
  title(all ? "Everything works!" : "Test finished");
  result("Colours", colourOk, colourOk ? "" : "not right", 44);
  result("Touch", touchOk, touchOk ? "" : "not working", 67);
  result("Sound", soundOk, soundOk ? "" : "not heard", 90);
  snprintf(text, sizeof text, "%d found", max(networks, 0));
  result("WiFi", networks > 0, text, 113);
  result("PSRAM", memoryOk, memoryOk ? "8 MB" : "set to OPI PSRAM", 136);
  result("Flash", flashOk, flashOk ? "16 MB" : "set Flash Size to 16MB", 159);
  Serial.printf("colours %d, touch %d, sound %d, networks %d, psram %d, flash %lu MB\n", colourOk, touchOk,
                soundOk, networks, memoryOk, (unsigned long)flashMb);
  if (all) sound.play(TUNE, 7, false);
  button("Test again", 60, 200, TFT_CYAN);
  waitForRelease();
  int x, y;
  while (!(touch.read(x, y) && y > 175) && digitalRead(BOOT_BUTTON) == HIGH) delay(20);
}
