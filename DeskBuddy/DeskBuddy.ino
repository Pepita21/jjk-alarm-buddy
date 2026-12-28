// Desk Buddy: a clock with alarms, study time, an exercise countdown and your
// own timers, pictures, animations and sounds. Everything is set on its touch
// screen, also the WiFi. A phone or computer is only to send pictures or sounds.
//
// Board:   Freenove 2.8" ESP32-S3 touch screen (FNK0104B)
//          Tools > Board > esp32 > "ESP32S3 Dev Module", with
//          USB CDC On Boot: Enabled, Flash Size: 16MB, PSRAM: OPI PSRAM,
//          Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)
// Library: "LovyanGFX" (Tools > Manage Libraries)
//
// One tap     start or pause; on the pat screen the buddy says hello
// Hold 1 s    reset a countdown; on the clock: end a snooze
// Buttons     top left: the menu, and the house that brings back the clock
//             top right: next screen: clock, pats, study, exercise, your own timers
//
// Your home WiFi name and password are typed on the buddy or your phone and stay inside
// the board. They are never written in this code, so it is safe to share.

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>
#include "board.h"
#include "buddy_logic.h"
#include "clips.h"
#include "library.h"
#include "menu.h"
#include "player.h"
#include "screens.h"
#include "web_page.h"
#include "wifi_finder.h"
#if __has_include("src/my_media.h")
#include "src/my_media.h"  // your own picture, animations, sounds and name
#define HAS_MEDIA 1
#define MY_PICTURE_NAME "My picture"
const Clip *const HELLO = &MY_HELLO_CLIP;  // happy, and when it rings
const Clip *const HERO = &MY_HERO_CLIP;    // excited
const char *const HERO_SMALL = MY_HERO_SMALL, *const HERO_BIG = MY_HERO_BIG;
#else
#include "night_picture.h"
#define HAS_MEDIA 0
#define MY_PICTURE NIGHT_PICTURE
#define MY_PICTURE_BYTES NIGHT_PICTURE_BYTES
#define MY_PICTURE_NAME "Night"
#define MY_NAME ""
const Clip *const HELLO = nullptr, *const HERO = nullptr;
const char *const HERO_SMALL = nullptr, *const HERO_BIG = nullptr;
#endif

// The buddy's own WiFi, used only to set it up. This is not your home WiFi.
const char *SETUP_WIFI = "DeskBuddy";
// Each board makes a password of its own and shows it on its screen.
String setupPass;

BuddyScreen screen;
LGFX_Sprite canvas(&screen);
Screens screens(canvas);
BuddyTouch touch;
BuddySound sound;
ClipPlayer player;
// Browsers often open an extra connection and say nothing on it. The server would
// wait 5 seconds for each, so this one goes on sooner.
class QuickServer : public WebServer {
 public:
  using WebServer::WebServer;
  void handle() {
    if (_currentStatus == HC_WAIT_READ && !_currentClient.available() && millis() - _statusChange > 700)
      _statusChange = millis() - HTTP_MAX_DATA_WAIT - 1;
    handleClient();
  }
};

QuickServer server(80);
DNSServer names;  // sends a phone on the setup WiFi straight to the buddy's page
WifiFinder finder;
Preferences store;
Shelf myPictures, mySounds;
Buddy buddy;
PatReader patReader;

uint8_t *picture = nullptr;   // the picture behind the clock
uint8_t *incoming = nullptr;  // a file on its way in
int16_t *loaded = nullptr;    // the sound that plays from the memory
size_t incomingSize = 0;
String wifiName, wifiPass, zone, friendName;
bool setupWifi = false, online = false;
uint32_t bootAt = 0, restartAt = 0, pattedAt = 0, noisyAt = 0;
bool patted = false, redraw = true;
Mood mood = Mood::Happy;        // the one chosen on the pat screen
bool setupAsked = false;        // the WiFi setup was opened from the menu
volatile bool byHand = false;   // the clock was set by hand, not from the internet

// ---- Tunes ----
const Note TUNE_BELLS[] = {{784, 110}, {988, 110}, {1175, 110}, {1568, 260}, {0, 650}};
const Note TUNE_BEEPS[] = {{1319, 120}, {0, 60}, {1319, 120}, {0, 60}, {1760, 260}, {0, 400}};
const Note TUNE_PAT[] = {{1568, 40}, {2093, 60}};
const uint32_t TIMER_SOUND_MS = 10000;  // the sound after a countdown lasts 10 seconds

// ---- Pictures and sounds, for the menu ----
// Each has a number that never changes: 0 and up are in the program,
// 10 and up are on the shelf in the board's memory.
class Library : public Helper {
  static const int ON_SHELF = 10;
  static const int PROGRAM_PICTURES = 2, PROGRAM_SOUNDS = 2 + 2 * HAS_MEDIA;
  uint8_t pictureIds_[2 + PICTURE_PLACES], soundIds_[4 + SOUND_PLACES];
  int pictures_ = 0, sounds_ = 0;
  uint8_t picture_ = 1, alarmSound_ = HAS_MEDIA ? 2 : 1, timerSound_ = HAS_MEDIA ? 3 : 0;
  uint8_t hiddenPictures_ = 0, hiddenSounds_ = 0;  // one bit for each deleted one in the program
  bool listening_ = false, tune_ = false;
  char wifi_[48];

  void list() {
    pictures_ = sounds_ = 0;
    for (int i = 0; i < PROGRAM_PICTURES; i++) if (!(hiddenPictures_ >> i & 1)) pictureIds_[pictures_++] = i;
    for (int i = 0; i < myPictures.count; i++) if (myPictures.bytes[i]) pictureIds_[pictures_++] = ON_SHELF + i;
    for (int i = 0; i < PROGRAM_SOUNDS; i++) if (!(hiddenSounds_ >> i & 1)) soundIds_[sounds_++] = i;
    for (int i = 0; i < mySounds.count; i++) if (mySounds.bytes[i]) soundIds_[sounds_++] = ON_SHELF + i;
    // Something that was deleted cannot stay in use.
    if (!find(pictureIds_, pictures_, picture_)) picture_ = 0;
    if (!find(soundIds_, sounds_, alarmSound_)) alarmSound_ = 1;
    if (!find(soundIds_, sounds_, timerSound_)) timerSound_ = 0;
  }
  static int find(const uint8_t *ids, int count, uint8_t id) {  // place 0 also means "not found"
    for (int i = 0; i < count; i++) if (ids[i] == id) return i;
    return 0;
  }

 public:
  void begin() {
    picture_ = store.getUChar("picture", picture_);
    alarmSound_ = store.getUChar("alarmSound", alarmSound_);
    timerSound_ = store.getUChar("timerSound", timerSound_);
    hiddenPictures_ = store.getUChar("noPictures", 0);
    hiddenSounds_ = store.getUChar("noSounds", 0);
    volume = store.getUChar("volume", volume);
    light = store.getUChar("light", light);
    dimAtNight = store.getBool("dim", dimAtNight);
    voice = store.getBool("speak", voice);
    int oldAlarm = alarmSound_, oldTimer = timerSound_;
    list();
    if (alarmSound_ != oldAlarm || timerSound_ != oldTimer) save();
    showPicture();
  }

  void showPicture() {
    bool ok = false;
    if (picture_ >= ON_SHELF) ok = myPictures.load(picture_ - ON_SHELF, picture);
    else if (picture_ == 1) ok = player.unpack(MY_PICTURE, MY_PICTURE_BYTES, picture, PICTURE_BYTES);
    screens.setPicture(ok ? picture : nullptr);
    redraw = true;
  }

  // repeat: until something else plays.
  void playSound(uint8_t id, bool repeat) {
    const int16_t *data = nullptr;
    uint32_t samples = 0;
    tune_ = id < 2;
    sound.stop();
#if HAS_MEDIA
    if (id == 2) { data = (const int16_t *)MY_SOUND_1; samples = MY_SOUND_1_SAMPLES; }
    if (id == 3) { data = (const int16_t *)MY_SOUND_2; samples = MY_SOUND_2_SAMPLES; }
#endif
    if (id >= ON_SHELF) {
      delay(30);  // the old sound may still be reading here
      if (mySounds.load(id - ON_SHELF, (uint8_t *)loaded)) {
        data = loaded;
        samples = mySounds.bytes[id - ON_SHELF] / 2;
      }
    }
    // Short sounds start again until 10 seconds are full; longer ones play once.
    if (data) sound.playRecording(data, samples, repeat ? 0 : max(samples, TIMER_SOUND_MS * SOUND_RATE / 1000));
    else if (id == 0) sound.play(TUNE_BELLS, 5, true);
    else sound.play(TUNE_BEEPS, 6, true);
  }
  // Says "Hello" out loud when you pat it. The voice knows only the name it was
  // made for, so with another name there is a short chime.
  // Excited has words of its own.
  void sayHello(Mood m) {
    if (!voice) return;
#if HAS_MEDIA
    if (m == Mood::Excited) {
      sound.playRecording((const int16_t *)MY_HERO_VOICE, MY_HERO_VOICE_SAMPLES, MY_HERO_VOICE_SAMPLES);
      return;
    }
    if (friendName == MY_NAME) {
      sound.playRecording((const int16_t *)MY_VOICE, MY_VOICE_SAMPLES, MY_VOICE_SAMPLES);
      return;
    }
#endif
    sound.play(TUNE_PAT, 2, false);
  }

  // Recordings stop by themselves, but tunes have no end of their own.
  uint32_t longest() const { return tune_ ? TIMER_SOUND_MS : 31000; }

  void ring(bool alarm) {
    listening_ = false;
    playSound(alarm ? alarmSound_ : timerSound_, alarm);
  }

  bool addPicture(const uint8_t *data, const char *name) {
    int place = myPictures.freePlace();
    if (!myPictures.save(place, data, PICTURE_BYTES, name)) return false;
    picture_ = ON_SHELF + place;
    list();
    showPicture();
    save();
    return true;
  }
  bool addSound(const uint8_t *data, uint32_t bytes, const char *name) {
    bool ok = mySounds.save(mySounds.freePlace(), data, bytes, name);
    list();
    return ok;
  }
  // The ones in the program are only hidden, so they can come back.
  void bringBack() { hiddenPictures_ = hiddenSounds_ = 0; list(); save(); }
  bool anyHidden() const { return hiddenPictures_ || hiddenSounds_; }

  int pictures() override { return pictures_; }
  const char *pictureName(int i) override {
    int id = pictureIds_[i];
    return id >= ON_SHELF ? myPictures.names[id - ON_SHELF] : id ? MY_PICTURE_NAME : "Plain";
  }
  int pictureNow() override { return find(pictureIds_, pictures_, picture_); }
  void usePicture(int i) override { picture_ = pictureIds_[i]; showPicture(); }
  bool canDeletePicture(int i) override { return pictureIds_[i] != 0; }
  void deletePicture(int i) override {
    int id = pictureIds_[i];
    if (id >= ON_SHELF) myPictures.forget(id - ON_SHELF);
    else hiddenPictures_ |= 1 << id;
    list();
    showPicture();
  }

  int sounds() override { return sounds_; }
  const char *soundName(int i) override {
    static const char *names[] = {"Bells", "Beeps", "My sound 1", "My sound 2"};
    int id = soundIds_[i];
    return id >= ON_SHELF ? mySounds.names[id - ON_SHELF] : names[id];
  }
  int soundNow(bool alarm) override { return find(soundIds_, sounds_, alarm ? alarmSound_ : timerSound_); }
  void useSound(bool alarm, int i) override { (alarm ? alarmSound_ : timerSound_) = soundIds_[i]; }
  bool canDeleteSound(int i) override { return soundIds_[i] > 1; }
  void deleteSound(int i) override {
    int id = soundIds_[i];
    if (id >= ON_SHELF) mySounds.forget(id - ON_SHELF);
    else hiddenSounds_ |= 1 << id;
    list();
  }
  void listen(int i) override {
    if (i < 0) { if (listening_) sound.stop(); listening_ = false; return; }
    playSound(soundIds_[i], false);
    listening_ = true;
    listenedAt_ = millis();
  }
  bool listening() override { return listening_; }
  void tick() {
    if (!listening_) return;
    if (!sound.playing()) listening_ = false;
    else if (millis() - listenedAt_ > longest()) listen(-1);
    if (!listening_) redraw = true;
  }

  void changeVolume() override {
    sound.volume(volume);
    if (voice) sayHello(Mood::Happy);
    else sound.play(TUNE_PAT, 2, false);
  }
  void changeLight() override {}
  const char *wifiState() override {
    snprintf(wifi_, sizeof wifi_, online ? "WiFi: %.14s" : "WiFi: not yet", wifiName.c_str());
    return wifi_;
  }
  void openWifiSetup() override;
  void lookForWifi() override { finder.look(); }
  int wifis() override { return finder.count(); }
  const char *wifiNameOf(int i) override { return finder.nameOf(i); }
  int wifiBars(int i) override { return finder.bars(i); }
  bool wifiLocked(int i) override { return finder.locked(i); }
  void joinWifi(const char *name, const char *pass) override;
  Joining joining() override { return finder.state(); }
  void clockNow(int &minuteOfDay, int &weekday) override;
  void setClock(int minuteOfDay, int weekday) override;
  void save() override {
    store.putUShort("study", buddy.studyMin);
    store.putUShort("rest", buddy.breakMin);
    store.putUShort("exercise", buddy.exerciseMin);
    if (buddy.alarmCount) store.putBytes("alarms", buddy.alarms, buddy.alarmCount * sizeof(Alarm));
    else store.remove("alarms");
    if (buddy.timerCount) store.putBytes("timers", buddy.timers, buddy.timerCount * sizeof(OwnTimer));
    else store.remove("timers");
    store.putUChar("volume", volume);
    store.putUChar("light", light);
    store.putBool("dim", dimAtNight);
    store.putBool("speak", voice);
    store.putUChar("picture", picture_);
    store.putUChar("alarmSound", alarmSound_);
    store.putUChar("timerSound", timerSound_);
    store.putUChar("noPictures", hiddenPictures_);
    store.putUChar("noSounds", hiddenSounds_);
  }

 private:
  uint32_t listenedAt_ = 0;
};
Library library;
Menu menu(canvas, buddy, library);

// ---- Settings that survive unplugging ----
void loadSettings() {
  store.begin("buddy", false);
  // Version 2 brought new times and more than one alarm. Older saved times are
  // left behind once, so the new ones really start to count.
  if (store.getUChar("version", 1) < 2) {
    if (store.getBool("alarmOn", false)) {
      Alarm old = {store.getUShort("alarmAt", 7 * 60), true, (uint8_t)(store.getBool("weekdays", false) ? 0x3E : 0x7F), Kind::Alarm};
      store.putBytes("alarms", &old, sizeof old);
    }
    for (const char *old : {"focus", "break", "timer", "alarmAt", "alarmOn", "weekdays"}) store.remove(old);
    store.putUChar("version", 2);
  }
  // Version 3 counts the volume in another way, so it starts at its new value once.
  if (store.getUChar("version", 1) < 3) {
    store.remove("volume");
    store.putUChar("version", 3);
  }
  buddy.studyMin = store.getUShort("study", buddy.studyMin);
  buddy.breakMin = store.getUShort("rest", buddy.breakMin);
  buddy.exerciseMin = store.getUShort("exercise", buddy.exerciseMin);
  buddy.alarmCount = store.getBytes("alarms", buddy.alarms, sizeof buddy.alarms) / sizeof(Alarm);
  buddy.timerCount = store.getBytes("timers", buddy.timers, sizeof buddy.timers) / sizeof(OwnTimer);
  wifiName = store.getString("ssid", "");
  wifiPass = store.getString("pass", "");
  setupPass = store.getString("setupPass", "");
  if (setupPass.length() < 8) {  // without letters that look like a number
    setupPass = "";
    for (int i = 0; i < 9; i++) setupPass += "abcdefghjkmnpqrstuvwxyz23456789"[esp_random() % 31];
    store.putString("setupPass", setupPass);
  }
  zone = store.getString("zone", "CET-1CEST,M3.5.0,M10.5.0/3");  // Paris
  friendName = store.getString("friend", MY_NAME);
}

// ---- Sound and light ----
void updateSound(uint32_t now) {
  static int playing = 0;  // 0 nothing, 1 timer, 2 alarm
  static uint32_t from = 0;
  int want = buddy.alarmRinging ? 2 : buddy.run == Run::Ringing ? 1 : 0;
  if (want != playing) {
    if (want) {
      menu.close();
      patted = false;
      from = noisyAt = now;
      library.ring(want == 2);
    } else sound.stop();
    playing = want;
    redraw = true;
  }
  // The victory picture stays until you tap, also when the sound has ended.
  if (playing == 1 && now - from > library.longest()) sound.stop();
}

void updateLight(uint32_t now) {
  static uint32_t shown = 1;
  uint32_t c = 0;
  if (buddy.noisy()) c = now / 350 % 2 ? 0x382000 : 0x200018;
  else if (buddy.run == Run::Running) c = buddy.mode == Mode::Exercise ? 0x140400 : buddy.onBreak ? 0x001004 : 0x100A00;
  if (c == shown) return;
  shown = c;
  buddyLight(c >> 16, c >> 8 & 255, c & 255);
}

// ---- WiFi ----
void joinHome() {
  WiFi.begin(wifiName.c_str(), wifiPass.c_str());
}

void openSetupWifi() {
  if (setupWifi) return;
  setupWifi = true;
  WiFi.setAutoReconnect(false);  // searching all the time would disturb the setup WiFi
  WiFi.disconnect();
  WiFi.mode(wifiName.length() ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(SETUP_WIFI, setupPass.c_str());
  WiFi.AP.enableDhcpCaptivePortal();
  names.start();
}

void closeSetupWifi() {
  names.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  setupWifi = setupAsked = false;
  redraw = true;
}

void Library::openWifiSetup() {
  buddy.goHome();  // the clock screen shows what to do
  setupAsked = true;
  openSetupWifi();
}

// The network that was chosen on the screen. It is kept only once it works.
void Library::joinWifi(const char *name, const char *pass) {
  if (setupWifi) closeSetupWifi();
  online = false;
  finder.join(name, pass);
}

void startWifi() {
  finder.listenForTrouble();
  WiFi.persistent(false);
  WiFi.setHostname("deskbuddy");
  if (!wifiName.length()) { openSetupWifi(); return; }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  joinHome();
}

void updateWifi(uint32_t now) {
  static bool everOnline = false;
  static uint32_t triedAt = 0;
  static bool wasSetup = false, wasChoosing = false;
  if (finder.tick(now)) {
    wifiName = finder.name;
    wifiPass = finder.pass;
    store.putString("ssid", wifiName);
    store.putString("pass", wifiPass);
  }
  if (setupWifi && !wasSetup) triedAt = now;
  wasSetup = setupWifi;
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !online) {
    everOnline = true;
    configTzTime(zone.c_str(), "pool.ntp.org", "time.google.com");
    MDNS.end();
    if (MDNS.begin("deskbuddy")) MDNS.addService("http", "tcp", 80);
    if (setupWifi) closeSetupWifi();
  }
  online = up;
  // While you choose a network on the screen, nothing else may use the WiFi.
  bool choosing = menu.choosingWifi();
  if (wasChoosing && !choosing && !up && !setupWifi && wifiName.length()) {
    WiFi.setAutoReconnect(true);
    joinHome();
  }
  wasChoosing = choosing;
  if (choosing) { triedAt = now; return; }
  // Home WiFi not found within 25 seconds of starting: offer setup again.
  if (!everOnline && !setupWifi && now - bootAt > 25000) openSetupWifi();
  // Meanwhile try home again each minute, unless a phone is busy with the setup.
  if (setupWifi && !up && wifiName.length() && !setupAsked && now - triedAt > 60000) {
    triedAt = now;
    if (WiFi.softAPgetStationNum() == 0) joinHome();
  }
}

bool localClock(struct tm &t) {
  time_t s = time(nullptr);
  if (s < 1700000000) return false;  // not set from the internet yet
  localtime_r(&s, &t);
  return true;
}

void Library::clockNow(int &minuteOfDay, int &weekday) {
  struct tm t;
  if (!localClock(t)) return;
  minuteOfDay = t.tm_hour * 60 + t.tm_min;
  weekday = t.tm_wday;
}

// Without WiFi the date is not known, so this uses a week in January.
void Library::setClock(int minuteOfDay, int weekday) {
  struct tm t = {};
  t.tm_year = 127;
  t.tm_mday = 3 + weekday;  // 3 January 2027 is a Sunday
  t.tm_hour = minuteOfDay / 60;
  t.tm_min = minuteOfDay % 60;
  t.tm_isdst = -1;
  timeval now = {mktime(&t), 0};
  settimeofday(&now, nullptr);
  byHand = true;
  setupAsked = false;
}

// ---- Web page ----
void sendState() {
  struct tm t;
  char clock[6] = "--:--";
  if (localClock(t)) snprintf(clock, sizeof clock, "%02u:%02u", (unsigned)t.tm_hour % 24, (unsigned)t.tm_min % 60);
  // Names are cleaned when they come in, so they are safe between quotes.
  String json = String("{\"clock\":\"") + clock + "\",\"setup\":" + (setupWifi ? "true" : "false") +
                ",\"zone\":\"" + zone + "\",\"friend\":\"" + friendName +
                "\",\"hidden\":" + (library.anyHidden() ? "true" : "false") +
                ",\"pictureRoom\":" + (myPictures.freePlace() >= 0 ? "true" : "false") +
                ",\"soundRoom\":" + (mySounds.freePlace() >= 0 ? "true" : "false") + ",\"pictures\":[";
  for (int i = 0; i < library.pictures(); i++) json += String(i ? ",\"" : "\"") + library.pictureName(i) + "\"";
  json += "],\"sounds\":[";
  for (int i = 0; i < library.sounds(); i++) json += String(i ? ",\"" : "\"") + library.soundName(i) + "\"";
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// Keeps letters, numbers and a few signs, which the screen can show.
String cleanName(const String &in, const char *otherwise) {
  String out;
  for (char ch : in) if ((isalnum((unsigned char)ch) || strchr(" -_.'", ch)) && ch && out.length() < 20) out += ch;
  out.trim();
  return out.length() ? out : String(otherwise);
}

void changeSettings() {
  friendName = cleanName(server.arg("friend"), "");
  store.putString("friend", friendName);
  String z = server.arg("zone");
  bool ok = z.length() > 2 && z.length() < 48;
  for (char ch : z) if (!isalnum((unsigned char)ch) && !strchr("+-,./:<>", ch)) ok = false;
  if (ok) {
    zone = z;
    store.putString("zone", zone);
    setenv("TZ", zone.c_str(), 1);
    tzset();
  }
  redraw = true;
  sendState();
}

void joinWifi() {
  // Only while the buddy shows its own setup WiFi.
  if (!setupWifi) { server.send(403, "text/plain", "Setup is closed"); return; }
  String n = server.arg("ssid"), p = server.arg("pass");
  if (!n.length() || n.length() > 32 || p.length() > 63) {
    server.send(400, "text/plain", "Check the WiFi name and password");
    return;
  }
  store.putString("ssid", n);
  store.putString("pass", p);
  server.send(200, "text/plain", "Saved. The buddy is restarting.");
  restartAt = millis() + 1200;
}

// Files arrive in small pieces.
void receiveFile() {
  HTTPUpload &u = server.upload();
  if (u.status == UPLOAD_FILE_START) incomingSize = 0;
  else if (u.status == UPLOAD_FILE_WRITE) {
    if (incomingSize + u.currentSize <= SOUND_BYTES) memcpy(incoming + incomingSize, u.buf, u.currentSize);
    incomingSize += u.currentSize;
  }
  else if (u.status == UPLOAD_FILE_ABORTED) incomingSize = 0;
}

void addFile(bool isPicture) {
  size_t size = incomingSize;
  incomingSize = 0;
  if (isPicture ? size != PICTURE_BYTES : size < 3200 || size > SOUND_BYTES || size % 2) {
    server.send(400, "text/plain", "This file does not fit");
    return;
  }
  if ((isPicture ? myPictures : mySounds).freePlace() < 0) {
    server.send(507, "text/plain", "No room left. Delete one on the buddy first.");
    return;
  }
  String name = cleanName(server.arg("name"), isPicture ? "Picture" : "Sound");
  bool ok = isPicture ? library.addPicture(incoming, name.c_str()) : library.addSound(incoming, size, name.c_str());
  if (ok) sendState();
  else server.send(500, "text/plain", "It could not be saved");
}

// ---- Touch ----
// A small task of its own watches the glass, so quick taps are never missed
// while the screen is being drawn.
struct Finger { bool down; int16_t x, y; uint32_t at; };
QueueHandle_t fingers;
volatile int fingerX = 0, fingerY = 0;  // where the finger is now

void watchTouch(void *) {
  static CalmTouch calm;
  bool was = false;
  int x = 0, y = 0;  // stays where the finger was last seen
  for (;;) {
    bool down = calm.update(touch.read(x, y), millis());
    fingerX = x;
    fingerY = y;
    if (down != was) {
      was = down;
      Finger f = {down, (int16_t)x, (int16_t)y, millis()};
      xQueueSend(fingers, &f, 0);
    }
    vTaskDelay(pdMS_TO_TICKS(12));
  }
}

// The animation and the voice, only on the pat screen.
void startHello(uint32_t now) {
  player.restart();
  patted = true;
  pattedAt = now;
  library.sayHello(mood);
}

void doPat(Pat p, uint32_t now) {
  if (p == Pat::None) return;
  redraw = true;
  if (buddy.shown() != Mode::Pats) buddy.pat(p, now);  // only start, pause or reset
  else if (p == Pat::Single) startHello(now);
}

// Without the time, the clock screen shows the ways to set it.
bool needsTime() {
  struct tm t;
  return setupWifi && !setupAsked && !localClock(t);
}

// Returns true if the press was on a button and is not a pat.
bool pressButton(int x, int y, uint32_t now) {
  redraw = true;
  if (buddy.noisy()) {
    if (now - noisyAt < 400) return true;  // it began just as you touched it
    bool off = !buddy.alarmRinging || (y >= ALARM_BUTTONS_TOP && x >= 160);
    buddy.quiet(off, now);
    return true;
  }
  if (menu.open()) { menu.press(x, y, now); return true; }
  if (patted) {  // a tap during the hello only ends it
    if (now - pattedAt > 400) { patted = false; sound.stop(); }
    return true;
  }
  bool home = buddy.shown() == Mode::Clock;
  if (y < BAR_H) {
    if (x < MENU_W) { menu.show(now); return true; }
    if (x < HOME_W && !home) { buddy.goHome(); return true; }
    if (x >= NEXT_X) { buddy.next(); return true; }
  }
  if (buddy.shown() == Mode::Pats && y >= MOODS_TOP) {
    mood = (Mood)min(x / MOOD_W, 1);
    startHello(now);
    return true;
  }
  if (home && setupWifi && setupAsked) {
    if (x >= LEAVE_X && y >= LEAVE_Y) {
      setupAsked = false;
      if (wifiName.length()) { closeSetupWifi(); joinHome(); }
    }
    return true;
  }
  if (home && needsTime()) {
    int choice = y < CHOICE_TOP ? -1 : (y - CHOICE_TOP) / CHOICE_H;
    if (choice == 0) menu.showWifi(now);
    if (choice == 1) menu.showSetClock(now);
    if (choice == 2) setupAsked = true;
    return true;
  }
  if (buddy.cover == Cover::None && buddy.canAdjust() && y >= ADJUST_TOP && y < ADJUST_BOTTOM && x < 6 + 2 * ADJUST_W) {
    buddy.adjust(x < 3 + ADJUST_W ? -1 : 1);
    library.save();
    return true;
  }
  return false;
}

void updateTouch(uint32_t now) {
  static bool down = false, onButton = false;
  Finger f;
  while (xQueueReceive(fingers, &f, 0)) {
    down = f.down;
    if (down) {
      onButton = pressButton(f.x, f.y, now);
      if (onButton) patReader.ignore();
    }
    if (!onButton) doPat(patReader.update(down, f.at), now);
    if (!down) onButton = false;
  }
  if (!onButton) doPat(patReader.update(down, now), now);
  bool wasOpen = menu.open();
  static bool wasDown = false;
  menu.tick(down, now, fingerX, fingerY);
  if (wasOpen && (down || wasDown || !menu.open())) redraw = true;
  wasDown = down;
}

// ---- Start and repeat ----
void draw(uint32_t now) {
  if (menu.open()) {
    screens.background();
    if (!menu.showsPicture()) screens.dim(9);
    menu.draw();
  } else {
    View v = {};
    v.buddy = &buddy;
    v.now = now;
    v.timeKnown = localClock(v.t);
    v.phoneSetup = setupWifi && setupAsked;
    v.needsTime = needsTime();
    v.byHand = byHand;
    v.wifiName = SETUP_WIFI;
    v.wifiPass = setupPass.c_str();
    v.friendName = friendName.c_str();
    v.heroSmall = HERO_SMALL;
    v.heroBig = HERO_BIG;
    if (buddy.noisy() && HELLO) v.frame = player.frame(*HELLO, HELLO->loop(now - noisyAt));
    else if (patted) {
      const Clip *clip = mood == Mood::Excited ? HERO : HELLO;
      uint32_t t = now - pattedAt;
      if (t >= (clip ? clip->lengthMs() : 1600)) {
        patted = false;
        if (clip && Serial) Serial.printf("Animation: unpacking takes %lu ms\n", (unsigned long)player.unpackMs);
      } else if (clip) v.frame = player.frame(*clip, clip->once(t));
    }
    v.patted = patted;
    v.mood = mood;
    screens.draw(v);
  }
  canvas.pushSprite(0, 0);

  // Less light at night, full light when something happens.
  struct tm t;
  bool night = library.dimAtNight && localClock(t) && (t.tm_hour >= 22 || t.tm_hour < 7);
  bool resting = !menu.open() && !patted && !buddy.noisy() && buddy.run != Run::Running;
  uint8_t want = library.light * 255 / 100;
  if (night && resting) want = min<int>(want, 25);
  static uint8_t light = 0;
  if (want != light) { light = want; screen.setBrightness(light); }
}

void stopWith(const char *a, const char *b) {
  screen.fillScreen(TFT_BLACK);
  screen.setTextDatum(middle_center);
  screen.setFont(&fonts::FreeSansBold9pt7b);
  screen.setTextColor(TFT_WHITE);
  screen.drawString(a, 160, 100);
  screen.drawString(b, 160, 130);
  for (;;) delay(1000);
}

void setup() {
  Serial.begin(115200);
  screen.init();
  screen.setRotation(1);
  screen.setBrightness(190);
  picture = (uint8_t *)ps_malloc(PICTURE_BYTES);
  incoming = (uint8_t *)ps_malloc(SOUND_BYTES);
  loaded = (int16_t *)ps_malloc(SOUND_BYTES);
  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!picture || !incoming || !loaded || !canvas.createSprite(320, 240) || !player.begin())
    stopWith("In the Arduino Tools menu, set", "PSRAM to OPI PSRAM, then upload again.");

  loadSettings();
  setenv("TZ", zone.c_str(), 1);
  tzset();
  openShelves(myPictures, mySounds);
  library.begin();

  Wire.begin(16, 15, 400000);
  touch.begin();
  sound.begin();
  sound.volume(library.volume);
  fingers = xQueueCreate(16, sizeof(Finger));
  xTaskCreatePinnedToCore(watchTouch, "touch", 4096, nullptr, 3, nullptr, 0);

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", WEB_PAGE); });
  server.on("/state", HTTP_GET, sendState);
  server.on("/settings", HTTP_POST, changeSettings);
  server.on("/wifi", HTTP_POST, joinWifi);
  server.on("/picture", HTTP_POST, [] { addFile(true); }, receiveFile);
  server.on("/sound", HTTP_POST, [] { addFile(false); }, receiveFile);
  server.on("/bringback", HTTP_POST, [] { library.bringBack(); sendState(); });
  server.onNotFound([] { server.sendHeader("Location", setupWifi ? "http://192.168.4.1/" : "/"); server.send(302, "text/plain", ""); });
  sntp_set_time_sync_notification_cb([](struct timeval *) { byHand = false; });
  bootAt = millis();
  startWifi();
  server.begin();
  sound.play(TUNE_PAT, 2, false);
}

void loop() {
  uint32_t now = millis();
  static uint32_t usedAt = 0;  // the last touch
  updateTouch(now);

  struct tm t;
  if (localClock(t)) buddy.tick(now, t.tm_hour * 60 + t.tm_min, t.tm_wday, t.tm_yday);
  else buddy.tick(now, -1, 0, 0);
  if (buddy.changed) { buddy.changed = false; library.save(); }

  // Nobody is using this screen for two minutes: back home to the clock, or
  // from the pats to a timer that is counting.
  if (redraw || patted || menu.open()) usedAt = now;
  if (now - usedAt > 120000) {
    bool idle = buddy.run == Run::Idle && !buddy.onBreak;
    if (buddy.shown() != Mode::Clock && idle) { buddy.goHome(); redraw = true; }
    else if (buddy.shown() == Mode::Pats) { buddy.cover = Cover::None; redraw = true; }
  }

  updateSound(now);
  updateLight(now);
  updateWifi(now);
  library.tick();
  server.handle();
  if (restartAt && (int32_t)(now - restartAt) > 0) ESP.restart();

  // Draw often while something moves, and calmly when nothing does.
  static uint32_t drawnAt = 0;
  bool moving = patted || buddy.noisy() || (buddy.run == Run::Running && !menu.open());
  if (redraw || now - drawnAt >= (moving ? 60 : 250)) {
    redraw = false;
    drawnAt = now;
    draw(now);
  }
  delay(2);
}
