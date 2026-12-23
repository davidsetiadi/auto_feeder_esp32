/*
 * Auto Feeder ESP32-C3 SuperMini
 * - Jadwal pakan dari RTC DS3231 (sinkron NTP bila ada WiFi)
 * - Takaran pakan dalam gram -> lama servo terbuka (kalibrasi gram/detik)
 * - Level pakan dari JSN-SR04T, ditampilkan di TM1637
 * - Buzzer untuk notifikasi (sebelum pakan, pakan hampir habis)
 * - Web server untuk atur jadwal, takaran, kalibrasi, sensor, servo, WiFi
 */
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <RTClib.h>
#include <TM1637Display.h>
#include "servo_ledc.h"
#include <time.h>
#include <esp_system.h>

#include "pins.h"
#include "web_page.h"

// ================== Konfigurasi ==================
struct Schedule {
  bool enabled;
  uint8_t hour;
  uint8_t minute;
  float grams;
};

struct Config {
  String name = "AutoFeeder";
  String ssid = "";
  String pass = "";
  int tz = 7;                 // offset jam dari UTC (WIB = 7)
  float gramsPerSec = 5.0f;   // hasil kalibrasi
  int openAngle = 90;
  int closeAngle = 0;
  int pulseMs = 2000;         // lama buka per pulsa (anti macet)
  int pauseMs = 400;          // jeda tutup antar pulsa
  float emptyCm = 60;         // jarak sensor ke dasar hopper (kosong)
  float fullCm = 25;          // jarak sensor ke permukaan pakan saat penuh
  int lowPct = 15;            // batas peringatan pakan hampir habis
  bool buzzer = true;
  bool beepBefore = true;
  int brightness = 4;         // 0..7
  float testGrams = 10;       // porsi tombol fisik
  Schedule sch[MAX_SCHEDULES];
  int schCount = 0;
} cfg;

Preferences prefs;

// ================== Perangkat ==================
RTC_DS3231 rtc;
bool rtcOk = false;
TM1637Display display(PIN_TM_CLK, PIN_TM_DIO);
LedcServo servo;
WebServer server(80);

// ================== State ==================
bool apMode = false;
String apName;
uint32_t lastNtpSync = 0;
bool ntpOk = false;

// Sensor
float distBuf[5];
int distCount = 0, distIdx = 0, distFailStreak = 0;
float distCm = NAN;
uint32_t lastUsRead = 0;

// Feed job (non-blocking)
enum FeedPhase { F_IDLE, F_PREBEEP, F_OPEN, F_PAUSE, F_DETACH };
struct FeedJob {
  FeedPhase phase = F_IDLE;
  uint32_t totalMs = 0;
  uint32_t remainingMs = 0;
  uint32_t chunkMs = 0;
  uint32_t phaseStart = 0;
  float grams = 0;
  String source;
  bool countToday = true;
} job;

bool selfTestActive = false;

// Deteksi boot loop: penghitung bertahan saat reset (bukan saat cabut daya)
RTC_NOINIT_ATTR uint32_t bootMagic;
RTC_NOINIT_ATTR uint32_t bootLoopCount;
bool safeMode = false;
String resetReason;
float todayGrams = 0;
int todayDay = -1;
int lastSchedMinute = -1;

struct FeedLog { String time; float grams; String source; };
FeedLog feedLog[FEED_LOG_SIZE];
int logCount = 0;

// Buzzer (non-blocking)
int beepRemaining = 0;
uint16_t beepOn = 120, beepOff = 120;
bool beepState = false;
uint32_t beepT = 0;
uint32_t lastLowAlarm = 0;

// ================== Util ==================
void applyTz() {
  // POSIX TZ: offset dibalik tandanya (WIB = UTC+7 -> "UTC-7")
  char tz[16];
  snprintf(tz, sizeof(tz), "UTC%+d", -cfg.tz);
  setenv("TZ", tz, 1);
  tzset();
}

DateTime readClock() {
  if (rtcOk) return rtc.now();
  time_t t = time(nullptr);  // fallback: jam internal ESP32
  struct tm tm;
  localtime_r(&t, &tm);
  return DateTime(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

// Dibaca dari RTC maksimal tiap 200 ms supaya bus I2C tidak sibuk
DateTime nowLocal() {
  static DateTime cached;
  static uint32_t lastRead = 0;
  static bool first = true;
  if (first || millis() - lastRead >= 200) {
    cached = readClock();
    lastRead = millis();
    first = false;
  }
  return cached;
}

String fmtTime(const DateTime &d, bool withDate = true) {
  char b[24];
  if (withDate)
    snprintf(b, sizeof(b), "%04d-%02d-%02d %02d:%02d:%02d", d.year(), d.month(), d.day(), d.hour(), d.minute(), d.second());
  else
    snprintf(b, sizeof(b), "%02d:%02d", d.hour(), d.minute());
  return String(b);
}

void beep(int count, uint16_t onMs = 120, uint16_t offMs = 120, bool force = false) {
  if (!cfg.buzzer && !force) return;
  beepRemaining = count;
  beepOn = onMs;
  beepOff = offMs;
  beepState = false;
  beepT = 0;
}

void buzzerLoop() {
  if (beepRemaining <= 0 && !beepState) return;
  uint32_t now = millis();
  if (!beepState) {
    if (beepRemaining > 0 && now - beepT >= beepOff) {
      digitalWrite(PIN_BUZZER, HIGH);
      beepState = true;
      beepT = now;
    }
  } else if (now - beepT >= beepOn) {
    digitalWrite(PIN_BUZZER, LOW);
    beepState = false;
    beepT = now;
    beepRemaining--;
  }
}

// ================== Simpan / muat config ==================
void sortSchedules() {
  for (int i = 0; i < cfg.schCount; i++)
    for (int j = i + 1; j < cfg.schCount; j++)
      if (cfg.sch[j].hour * 60 + cfg.sch[j].minute < cfg.sch[i].hour * 60 + cfg.sch[i].minute) {
        Schedule t = cfg.sch[i]; cfg.sch[i] = cfg.sch[j]; cfg.sch[j] = t;
      }
}

void configToJson(JsonDocument &doc, bool includeSecret) {
  doc["name"] = cfg.name;
  doc["ssid"] = cfg.ssid;
  if (includeSecret) doc["pass"] = cfg.pass;
  doc["tz"] = cfg.tz;
  doc["gps"] = cfg.gramsPerSec;
  doc["open"] = cfg.openAngle;
  doc["close"] = cfg.closeAngle;
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["empty_cm"] = cfg.emptyCm;
  doc["full_cm"] = cfg.fullCm;
  doc["low_pct"] = cfg.lowPct;
  doc["buzzer"] = cfg.buzzer;
  doc["beep_before"] = cfg.beepBefore;
  doc["brightness"] = cfg.brightness;
  doc["test_g"] = cfg.testGrams;
  JsonArray arr = doc["schedules"].to<JsonArray>();
  for (int i = 0; i < cfg.schCount; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["en"] = cfg.sch[i].enabled;
    o["h"] = cfg.sch[i].hour;
    o["m"] = cfg.sch[i].minute;
    o["g"] = cfg.sch[i].grams;
  }
}

// Terapkan field yang ada di JSON (field yang tidak dikirim tetap)
void applyJson(JsonDocument &doc) {
  if (doc["name"].is<const char *>()) cfg.name = doc["name"].as<String>();
  if (doc["ssid"].is<const char *>()) cfg.ssid = doc["ssid"].as<String>();
  if (doc["pass"].is<const char *>()) cfg.pass = doc["pass"].as<String>();
  if (doc["tz"].is<int>()) cfg.tz = constrain(doc["tz"].as<int>(), -12, 14);
  if (doc["gps"].is<float>()) cfg.gramsPerSec = constrain(doc["gps"].as<float>(), 0.1f, 200.0f);
  if (doc["open"].is<int>()) cfg.openAngle = constrain(doc["open"].as<int>(), 0, 180);
  if (doc["close"].is<int>()) cfg.closeAngle = constrain(doc["close"].as<int>(), 0, 180);
  if (doc["pulse_ms"].is<int>()) cfg.pulseMs = constrain(doc["pulse_ms"].as<int>(), 200, 10000);
  if (doc["pause_ms"].is<int>()) cfg.pauseMs = constrain(doc["pause_ms"].as<int>(), 0, 5000);
  if (doc["empty_cm"].is<float>()) cfg.emptyCm = constrain(doc["empty_cm"].as<float>(), 5.0f, 500.0f);
  if (doc["full_cm"].is<float>()) cfg.fullCm = constrain(doc["full_cm"].as<float>(), 1.0f, 500.0f);
  if (doc["low_pct"].is<int>()) cfg.lowPct = constrain(doc["low_pct"].as<int>(), 0, 100);
  if (doc["buzzer"].is<bool>()) cfg.buzzer = doc["buzzer"].as<bool>();
  if (doc["beep_before"].is<bool>()) cfg.beepBefore = doc["beep_before"].as<bool>();
  if (doc["brightness"].is<int>()) cfg.brightness = constrain(doc["brightness"].as<int>(), 0, 7);
  if (doc["test_g"].is<float>()) cfg.testGrams = constrain(doc["test_g"].as<float>(), 1.0f, 500.0f);
  if (doc["schedules"].is<JsonArray>()) {
    cfg.schCount = 0;
    for (JsonObject o : doc["schedules"].as<JsonArray>()) {
      if (cfg.schCount >= MAX_SCHEDULES) break;
      Schedule &s = cfg.sch[cfg.schCount++];
      s.enabled = o["en"] | true;
      s.hour = constrain((int)(o["h"] | 0), 0, 23);
      s.minute = constrain((int)(o["m"] | 0), 0, 59);
      s.grams = constrain((float)(o["g"] | 10.0f), 1.0f, 1000.0f);
    }
    sortSchedules();
  }
}

void saveConfig() {
  JsonDocument doc;
  configToJson(doc, true);
  String s;
  serializeJson(doc, s);
  prefs.putString("cfg", s);
}

void loadConfig() {
  String s = prefs.getString("cfg", "");
  if (s.length()) {
    JsonDocument doc;
    if (!deserializeJson(doc, s)) applyJson(doc);
  } else {
    // Jadwal default: pagi & sore
    cfg.sch[0] = {true, 7, 0, 50};
    cfg.sch[1] = {true, 16, 0, 50};
    cfg.schCount = 2;
  }
}

// ================== Waktu ==================
bool syncNtp() {
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(cfg.tz * 3600L, 0, "pool.ntp.org", "time.google.com", "id.pool.ntp.org");
  applyTz();
  struct tm t;
  if (!getLocalTime(&t, 8000)) return false;
  if (rtcOk) rtc.adjust(DateTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec));
  ntpOk = true;
  lastNtpSync = millis();
  Serial.printf("[NTP] OK %02d:%02d:%02d\n", t.tm_hour, t.tm_min, t.tm_sec);
  return true;
}

// ================== Sensor level ==================
float readUltrasonicOnce() {
  digitalWrite(PIN_US_TRIG, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_US_TRIG, HIGH);
  delayMicroseconds(20);  // JSN-SR04T butuh trigger >10us
  digitalWrite(PIN_US_TRIG, LOW);
  unsigned long d = pulseIn(PIN_US_ECHO, HIGH, 30000UL);  // maks ~5 m
  if (d == 0) return NAN;
  float cm = d * 0.0343f / 2.0f;
  if (cm < 2 || cm > 600) return NAN;
  return cm;
}

void ultrasonicLoop() {
  if (millis() - lastUsRead < 400) return;
  if (job.phase == F_OPEN) return;  // hindari getaran servo mengganggu bacaan
  lastUsRead = millis();
  float v = readUltrasonicOnce();
  if (isnan(v)) {
    if (++distFailStreak >= 8) distCm = NAN;
    return;
  }
  distFailStreak = 0;
  distBuf[distIdx] = v;
  distIdx = (distIdx + 1) % 5;
  if (distCount < 5) distCount++;
  // median
  float t[5];
  for (int i = 0; i < distCount; i++) t[i] = distBuf[i];
  for (int i = 0; i < distCount; i++)
    for (int j = i + 1; j < distCount; j++)
      if (t[j] < t[i]) { float x = t[i]; t[i] = t[j]; t[j] = x; }
  distCm = t[distCount / 2];
}

int levelPct() {
  if (isnan(distCm)) return -1;
  float span = cfg.emptyCm - cfg.fullCm;
  if (span <= 1) return -1;
  float p = (cfg.emptyCm - distCm) / span * 100.0f;
  return constrain((int)lroundf(p), 0, 100);
}

// ================== Pemberian pakan ==================
void addLog(float grams, const String &src) {
  for (int i = FEED_LOG_SIZE - 1; i > 0; i--) feedLog[i] = feedLog[i - 1];
  feedLog[0] = {fmtTime(nowLocal()), grams, src};
  if (logCount < FEED_LOG_SIZE) logCount++;
}

bool startFeedMs(uint32_t ms, float grams, const String &src, bool countToday, bool preBeep) {
  if (selfTestActive) return false;
  if (safeMode) { Serial.println("[SAFE] servo dinonaktifkan (safe mode)"); return false; }
  if (job.phase != F_IDLE && job.phase != F_DETACH) return false;
  ms = constrain(ms, (uint32_t)100, (uint32_t)180000);
  job.totalMs = ms;
  job.remainingMs = ms;
  job.grams = grams;
  job.source = src;
  job.countToday = countToday;
  servo.attach(PIN_SERVO, 500, 2400);
  servo.write(cfg.closeAngle);
  if (preBeep && cfg.beepBefore && cfg.buzzer) {
    beep(2, 150, 150);
    job.phase = F_PREBEEP;
  } else {
    job.phase = F_PAUSE;  // langsung ke pulsa pertama
    job.remainingMs = ms;
  }
  job.phaseStart = millis();
  Serial.printf("[FEED] %s: %.1f g, %lu ms\n", src.c_str(), grams, (unsigned long)ms);
  return true;
}

bool startFeedGrams(float grams, const String &src) {
  grams = constrain(grams, 1.0f, 1000.0f);
  uint32_t ms = (uint32_t)(grams / cfg.gramsPerSec * 1000.0f);
  return startFeedMs(ms, grams, src, true, true);
}

void feedLoop() {
  uint32_t now = millis();
  uint32_t el = now - job.phaseStart;
  switch (job.phase) {
    case F_IDLE:
      break;
    case F_PREBEEP:
      if (el >= 900) { job.phase = F_PAUSE; job.phaseStart = now - cfg.pauseMs; }
      break;
    case F_PAUSE:
      if (el >= (uint32_t)cfg.pauseMs) {
        if (job.remainingMs == 0) {
          job.phase = F_DETACH;
          job.phaseStart = now;
          if (job.countToday) todayGrams += job.grams;
          addLog(job.grams, job.source);
          beep(1, 60);
          Serial.println("[FEED] selesai");
        } else {
          job.chunkMs = min(job.remainingMs, (uint32_t)cfg.pulseMs);
          servo.write(cfg.openAngle);
          job.phase = F_OPEN;
          job.phaseStart = now;
        }
      }
      break;
    case F_OPEN:
      if (el >= job.chunkMs) {
        servo.write(cfg.closeAngle);
        job.remainingMs -= job.chunkMs;
        job.phase = F_PAUSE;
        job.phaseStart = now;
      }
      break;
    case F_DETACH:
      if (el >= 1000) {
        servo.detach();  // hemat daya & hilangkan jitter
        job.phase = F_IDLE;
      }
      break;
  }
}

int feedProgress() {
  if (job.phase == F_IDLE || job.phase == F_DETACH || job.totalMs == 0) return -1;
  uint32_t done = job.totalMs - job.remainingMs;
  if (job.phase == F_OPEN) done += min((uint32_t)(millis() - job.phaseStart), job.chunkMs);
  return (int)(done * 100UL / job.totalMs);
}

void schedulerLoop() {
  DateTime n = nowLocal();
  if (n.day() != todayDay) { todayDay = n.day(); todayGrams = 0; }
  int curMin = n.hour() * 60 + n.minute();
  if (curMin == lastSchedMinute) return;
  if (selfTestActive || (job.phase != F_IDLE && job.phase != F_DETACH)) return;  // coba lagi setelah selesai
  lastSchedMinute = curMin;
  for (int i = 0; i < cfg.schCount; i++) {
    Schedule &s = cfg.sch[i];
    if (s.enabled && s.hour == n.hour() && s.minute == n.minute()) {
      startFeedGrams(s.grams, "jadwal " + fmtTime(n, false));
      break;  // satu jadwal per menit
    }
  }
}

String nextFeedText() {
  DateTime n = nowLocal();
  int cur = n.hour() * 60 + n.minute();
  int best = -1, bestDiff = 99999;
  for (int i = 0; i < cfg.schCount; i++) {
    if (!cfg.sch[i].enabled) continue;
    int m = cfg.sch[i].hour * 60 + cfg.sch[i].minute;
    int diff = (m - cur + 1440) % 1440;
    if (diff == 0) diff = 1440;
    if (diff < bestDiff) { bestDiff = diff; best = i; }
  }
  if (best < 0) return "-";
  char b[40];
  snprintf(b, sizeof(b), "%02d:%02d (%.0f g)", cfg.sch[best].hour, cfg.sch[best].minute, cfg.sch[best].grams);
  return String(b);
}

// ================== Display TM1637 ==================
const uint8_t SEG_P = SEG_A | SEG_B | SEG_E | SEG_F | SEG_G;
const uint8_t SEG_DASH = SEG_G;
const uint8_t SEG_L = SEG_D | SEG_E | SEG_F;
const uint8_t SEG_O = SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F;
const uint8_t TXT_FEED[] = {SEG_A | SEG_E | SEG_F | SEG_G, SEG_A | SEG_D | SEG_E | SEG_F | SEG_G,
                            SEG_A | SEG_D | SEG_E | SEG_F | SEG_G, SEG_B | SEG_C | SEG_D | SEG_E | SEG_G};

void showLevel(int pct) {
  uint8_t d[4] = {SEG_P, 0, 0, 0};
  if (pct < 0) {
    d[1] = d[2] = d[3] = SEG_DASH;
  } else {
    if (pct >= 100) d[1] = display.encodeDigit(1);
    if (pct >= 10) d[2] = display.encodeDigit((pct / 10) % 10);
    d[3] = display.encodeDigit(pct % 10);
  }
  display.setSegments(d);
}

void showLow() {
  uint8_t d[4] = {SEG_L, SEG_O, 0, 0};
  display.setSegments(d);
}

// ---- Tampilan sementara (override) untuk tombol & self-test ----
struct Frame { uint8_t seg[4]; uint16_t ms; };
Frame frames[8];
int frameCount = 0, frameIdx = 0;
uint32_t frameT = 0;

uint8_t encodeChar(char c) {
  if (c >= '0' && c <= '9') return display.encodeDigit(c - '0');
  switch (c) {
    case 'A': return SEG_A | SEG_B | SEG_C | SEG_E | SEG_F | SEG_G;
    case 'b': return SEG_C | SEG_D | SEG_E | SEG_F | SEG_G;
    case 'C': return SEG_A | SEG_D | SEG_E | SEG_F;
    case 'd': return SEG_B | SEG_C | SEG_D | SEG_E | SEG_G;
    case 'E': return SEG_A | SEG_D | SEG_E | SEG_F | SEG_G;
    case 'F': return SEG_A | SEG_E | SEG_F | SEG_G;
    case 'I': return SEG_E | SEG_F;
    case 'L': return SEG_D | SEG_E | SEG_F;
    case 'n': return SEG_C | SEG_E | SEG_G;
    case 'O': return SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F;
    case 'o': return SEG_C | SEG_D | SEG_E | SEG_G;
    case 'P': return SEG_A | SEG_B | SEG_E | SEG_F | SEG_G;
    case 'r': return SEG_E | SEG_G;
    case 'S': return SEG_A | SEG_C | SEG_D | SEG_F | SEG_G;
    case 't': return SEG_D | SEG_E | SEG_F | SEG_G;
    case '-': return SEG_G;
    default: return 0;
  }
}

void pushText(const char *txt, uint16_t ms, bool colon = false) {
  if (frameCount >= 8) return;
  Frame &f = frames[frameCount++];
  for (int i = 0; i < 4; i++) f.seg[i] = encodeChar(txt[i] ? txt[i] : ' ');
  if (colon) f.seg[1] |= 0x80;
  f.ms = ms;
  if (frameCount == 1) { frameIdx = 0; frameT = millis(); }
}

void pushNumber(char prefix, int v, uint16_t ms) {
  char b[6];
  if (v < 0) snprintf(b, sizeof(b), "%c---", prefix);
  else snprintf(b, sizeof(b), "%c%3d", prefix, min(v, 999));
  pushText(b, ms);
}

void clearFrames() { frameCount = frameIdx = 0; }

// true bila override sedang tampil
bool frameLoop() {
  if (frameIdx >= frameCount) { frameCount = frameIdx = 0; return false; }
  if (millis() - frameT >= frames[frameIdx].ms) {
    frameIdx++;
    frameT = millis();
    if (frameIdx >= frameCount) { frameCount = frameIdx = 0; return false; }
  }
  display.setSegments(frames[frameIdx].seg);
  return true;
}

void displayLoop() {
  static uint32_t last = 0;
  static int lastBright = -1;
  if (millis() - last < 250) return;
  last = millis();
  if (lastBright != cfg.brightness) { display.setBrightness(cfg.brightness); lastBright = cfg.brightness; }
  if (frameLoop()) return;

  if (job.phase == F_PREBEEP || job.phase == F_OPEN || job.phase == F_PAUSE) {
    display.setSegments(TXT_FEED);
    return;
  }
  int pct = levelPct();
  uint32_t slot = (millis() / 4000) % 3;  // 0,1 = level, 2 = jam
  bool low = pct >= 0 && pct <= cfg.lowPct;
  if (slot == 2) {
    DateTime n = nowLocal();
    bool colon = (millis() / 500) % 2;
    display.showNumberDecEx(n.hour() * 100 + n.minute(), colon ? 0b01000000 : 0, true);
  } else if (low && slot == 1) {
    showLow();
  } else {
    showLevel(pct);
  }
}

void lowAlarmLoop() {
  int pct = levelPct();
  if (pct < 0 || pct > cfg.lowPct) return;
  if (lastLowAlarm != 0 && millis() - lastLowAlarm < 30UL * 60UL * 1000UL) return;
  DateTime n = nowLocal();
  if (n.hour() < 6 || n.hour() >= 21) return;  // jangan bunyi malam hari
  lastLowAlarm = millis();
  if (job.phase == F_IDLE) beep(3, 300, 200);
}

// ================== Tombol fisik & self-test ==================
void stopFeed() {
  if (job.phase != F_IDLE && job.phase != F_DETACH) {
    servo.write(cfg.closeAngle);
    job.remainingMs = 0;
    job.phase = F_DETACH;
    job.phaseStart = millis();
    Serial.println("[FEED] dihentikan");
  }
}

uint32_t stT0 = 0;
int stStep = 0;

void startSelfTest() {
  if (selfTestActive) return;
  stopFeed();
  selfTestActive = true;
  stStep = 0;
  stT0 = millis();
  clearFrames();
  uint8_t all[4] = {0xFF, 0xFF, 0xFF, 0xFF};
  Frame &f = frames[frameCount++];
  memcpy(f.seg, all, 4);
  f.ms = 1200;
  frameIdx = 0; frameT = millis();
  pushText("OPEn", 1200);
  pushText("CLOS", 1200);
  // jarak & jam diisi saat langkahnya tiba (pakai data terbaru)
  beep(1, 300, 100, true);
  Serial.println("[TEST] mulai: display, buzzer, servo, sensor, RTC");
}

void selfTestLoop() {
  if (!selfTestActive) return;
  uint32_t el = millis() - stT0;
  if (stStep == 0 && el >= 1200) {          // servo buka
    servo.attach(PIN_SERVO, 500, 2400);
    servo.write(cfg.openAngle);
    Serial.printf("[TEST] servo buka %d derajat\n", cfg.openAngle);
    stStep = 1;
  } else if (stStep == 1 && el >= 2400) {   // servo tutup
    servo.write(cfg.closeAngle);
    Serial.printf("[TEST] servo tutup %d derajat\n", cfg.closeAngle);
    stStep = 2;
  } else if (stStep == 2 && el >= 3600) {   // sensor level
    job.phase = F_DETACH;                   // lepas servo setelah sampai
    job.phaseStart = millis();
    int cm = isnan(distCm) ? -1 : (int)lroundf(distCm);
    pushNumber('d', cm, 2000);
    if (cm < 0) Serial.println("[TEST] sensor JSN-SR04T: TIDAK TERBACA (cek kabel/pembagi ECHO)");
    else Serial.printf("[TEST] sensor jarak %d cm, level %d%%\n", cm, levelPct());
    stStep = 3;
  } else if (stStep == 3 && el >= 5600) {   // RTC
    if (rtcOk) {
      DateTime n = nowLocal();
      char b[6];
      snprintf(b, sizeof(b), "%02d%02d", n.hour(), n.minute());
      pushText(b, 2000, true);
      Serial.printf("[TEST] RTC OK %s\n", fmtTime(n).c_str());
    } else {
      pushText("rtC-", 2000);
      Serial.println("[TEST] RTC DS3231: TIDAK TERDETEKSI (cek SDA/SCL)");
    }
    stStep = 4;
  } else if (stStep == 4 && el >= 7600) {
    pushText(rtcOk && !isnan(distCm) ? "donE" : "Err ", 1500);
    beep(rtcOk && !isnan(distCm) ? 2 : 4, 120, 120, true);
    Serial.println("[TEST] selesai");
    selfTestActive = false;
  }
}

void showIp() {
  clearFrames();
  bool sta = WiFi.status() == WL_CONNECTED;
  IPAddress ip = sta ? WiFi.localIP() : WiFi.softAPIP();
  pushText(sta ? "IP  " : "AP  ", 1000);
  for (int i = 0; i < 4; i++) pushNumber(' ', ip[i], 1300);  // 4 oktet berurutan
  Serial.printf("[BTN] IP %s\n", ip.toString().c_str());
}

void onShortPress() {
  if (selfTestActive) { Serial.println("[BTN] diabaikan: self-test berjalan"); return; }
  if (job.phase != F_IDLE && job.phase != F_DETACH) {
    stopFeed();
    beep(1, 60, 60, true);
    return;
  }
  Serial.printf("[BTN] pakan tes %.0f g\n", cfg.testGrams);
  if (!startFeedGrams(cfg.testGrams, "tombol")) {
    Serial.printf("[BTN] pakan ditolak (safe mode=%d, phase=%d)\n", safeMode, (int)job.phase);
    beep(3, 60, 60, true);
  }
}

void buttonLoop() {
  static bool raw = HIGH, stable = HIGH, longFired = false;
  static uint32_t tChange = 0, tPress = 0, tRelease = 0;
  static int clicks = 0;
  uint32_t now = millis();
  bool r = digitalRead(PIN_BUTTON);
  if (r != raw) { raw = r; tChange = now; }
  if (now - tChange > 30 && raw != stable) {   // debounce 30 ms
    stable = raw;
    if (stable == LOW) { tPress = now; longFired = false; Serial.println("[BTN] ditekan"); }
    else if (!longFired) { clicks++; tRelease = now; }
  }
  if (stable == LOW && !longFired && now - tPress >= 3000) {
    longFired = true;
    clicks = 0;
    startSelfTest();
  }
  if (clicks > 0 && stable == HIGH && now - tRelease > 400) {
    if (clicks == 1) onShortPress();
    else showIp();
    clicks = 0;
  }
}

// ================== WiFi ==================
// Daya pancar rendah: ESP32-C3 SuperMini sering brownout/restart di daya penuh
wifi_power_t txPower() { return safeMode ? WIFI_POWER_2dBm : WIFI_POWER_8_5dBm; }

void startAP() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char b[32];
  snprintf(b, sizeof(b), "AutoFeeder-%02X%02X", mac[4], mac[5]);
  apName = b;
  WiFi.mode(WIFI_AP_STA);
  WiFi.setTxPower(txPower());           // turunkan daya SEBELUM AP menyala
  WiFi.softAP(apName.c_str(), AP_PASSWORD);
  WiFi.setTxPower(txPower());
  apMode = true;
  Serial.printf("[WiFi] AP %s  pass %s  IP %s\n", apName.c_str(), AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

void setupWiFi() {
  WiFi.persistent(false);
  WiFi.setHostname(MDNS_HOST);
  if (cfg.ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(txPower());           // turunkan daya SEBELUM mulai konek
    WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
    WiFi.setTxPower(txPower());
    Serial.printf("[WiFi] connect ke %s", cfg.ssid.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(300);
      Serial.print(".");
      display.setSegments(TXT_FEED);  // tanda booting
    }
    Serial.println();
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WiFi] IP %s\n", WiFi.localIP().toString().c_str());
    WiFi.setAutoReconnect(true);
    syncNtp();
  } else {
    startAP();
    if (cfg.ssid.length()) {
      WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());  // tetap coba di latar
      WiFi.setTxPower(txPower());
    }
  }
  if (MDNS.begin(MDNS_HOST)) MDNS.addService("http", "tcp", 80);
}

// ================== Web server ==================
void sendJson(JsonDocument &doc, int code = 200) {
  String s;
  serializeJson(doc, s);
  server.send(code, "application/json", s);
}

void sendOk(const char *msg = "ok") {
  JsonDocument d;
  d["ok"] = true;
  d["msg"] = msg;
  sendJson(d);
}

void sendErr(const char *msg, int code = 400) {
  JsonDocument d;
  d["ok"] = false;
  d["msg"] = msg;
  sendJson(d, code);
}

bool parseBody(JsonDocument &doc) {
  if (!server.hasArg("plain")) { sendErr("body kosong"); return false; }
  if (deserializeJson(doc, server.arg("plain"))) { sendErr("JSON tidak valid"); return false; }
  return true;
}

void handleStatus() {
  JsonDocument d;
  DateTime n = nowLocal();
  d["name"] = cfg.name;
  d["time"] = fmtTime(n);
  d["rtc_ok"] = rtcOk;
  d["ntp_ok"] = ntpOk;
  if (isnan(distCm)) d["dist_cm"] = nullptr; else d["dist_cm"] = roundf(distCm * 10) / 10;
  d["level_pct"] = levelPct();
  d["low"] = levelPct() >= 0 && levelPct() <= cfg.lowPct;
  d["feeding"] = feedProgress() >= 0;
  d["progress"] = feedProgress();
  d["feed_source"] = job.source;
  d["today_g"] = todayGrams;
  d["next_feed"] = nextFeedText();
  d["gps"] = cfg.gramsPerSec;
  d["uptime_s"] = millis() / 1000;
  d["reset_reason"] = resetReason;
  d["safe_mode"] = safeMode;
  d["servo_pwm_ok"] = servo.ok();
  JsonObject w = d["wifi"].to<JsonObject>();
  w["connected"] = WiFi.status() == WL_CONNECTED;
  w["ssid"] = cfg.ssid;
  w["ip"] = WiFi.localIP().toString();
  w["rssi"] = WiFi.RSSI();
  w["ap"] = apMode;
  w["ap_name"] = apName;
  w["ap_ip"] = WiFi.softAPIP().toString();
  JsonArray lg = d["log"].to<JsonArray>();
  for (int i = 0; i < logCount; i++) {
    JsonObject o = lg.add<JsonObject>();
    o["t"] = feedLog[i].time;
    o["g"] = feedLog[i].grams;
    o["s"] = feedLog[i].source;
  }
  sendJson(d);
}

void handleGetConfig() {
  JsonDocument d;
  configToJson(d, false);
  d["max_schedules"] = MAX_SCHEDULES;
  sendJson(d);
}

void handlePostConfig() {
  JsonDocument d;
  if (!parseBody(d)) return;
  int oldTz = cfg.tz;
  d.remove("ssid");  // WiFi lewat /api/wifi
  d.remove("pass");
  applyJson(d);
  saveConfig();
  if (oldTz != cfg.tz) { applyTz(); syncNtp(); }
  sendOk("Pengaturan disimpan");
}

void handleFeed() {
  JsonDocument d;
  if (!parseBody(d)) return;
  float g = d["grams"] | 0.0f;
  if (g < 1) { sendErr("Takaran minimal 1 gram"); return; }
  if (!startFeedGrams(g, "manual")) { sendErr("Sedang memberi pakan", 409); return; }
  sendOk("Pakan dikeluarkan");
}

void handleStop() {
  stopFeed();
  sendOk("Dihentikan");
}

void handleCalRun() {
  JsonDocument d;
  if (!parseBody(d)) return;
  float sec = d["seconds"] | 5.0f;
  sec = constrain(sec, 1.0f, 60.0f);
  if (!startFeedMs((uint32_t)(sec * 1000), 0, "kalibrasi", false, false)) { sendErr("Servo sedang dipakai", 409); return; }
  sendOk("Kalibrasi berjalan");
}

void handleCalSave() {
  JsonDocument d;
  if (!parseBody(d)) return;
  float sec = d["seconds"] | 0.0f;
  float g = d["grams"] | 0.0f;
  if (sec <= 0 || g <= 0) { sendErr("Isi detik dan gram hasil timbang"); return; }
  cfg.gramsPerSec = g / sec;
  saveConfig();
  JsonDocument r;
  r["ok"] = true;
  r["gps"] = cfg.gramsPerSec;
  r["msg"] = "Kalibrasi disimpan";
  sendJson(r);
}

void handleServoTest() {
  JsonDocument d;
  if (!parseBody(d)) return;
  if (job.phase != F_IDLE && job.phase != F_DETACH) { sendErr("Servo sedang dipakai", 409); return; }
  int a = constrain((int)(d["angle"] | cfg.closeAngle), 0, 180);
  servo.attach(PIN_SERVO, 500, 2400);
  servo.write(a);
  job.phase = F_DETACH;  // otomatis detach setelah servo sampai
  job.phaseStart = millis();
  job.source = "tes servo";
  sendOk("Servo digerakkan");
}

void handleSetTime() {
  JsonDocument d;
  if (!parseBody(d)) return;
  // waktu lokal dari browser: y,mo,d,h,mi,s
  DateTime t(d["y"] | 2026, d["mo"] | 1, d["d"] | 1, d["h"] | 0, d["mi"] | 0, d["s"] | 0);
  if (rtcOk) rtc.adjust(t);
  struct timeval tv = {(time_t)(t.unixtime() - cfg.tz * 3600L), 0};  // simpan sebagai UTC
  settimeofday(&tv, nullptr);
  lastSchedMinute = t.hour() * 60 + t.minute();  // cegah pakan dobel
  sendOk("Jam diperbarui");
}

void handleNtp() {
  if (syncNtp()) sendOk("Sinkron NTP berhasil");
  else sendErr("NTP gagal (WiFi belum terhubung?)", 503);
}

void handleWifi() {
  JsonDocument d;
  if (!parseBody(d)) return;
  cfg.ssid = d["ssid"] | "";
  cfg.pass = d["pass"] | "";
  saveConfig();
  sendOk("WiFi disimpan, perangkat restart...");
  delay(500);
  ESP.restart();
}

void handleScan() {
  int n = WiFi.scanNetworks();
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < n && i < 20; i++) {
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
  sendJson(d);
}

void handleBeep() {
  beep(2, 150, 150, true);
  sendOk("Beep");
}

void handleRestart() {
  sendOk("Restart...");
  delay(500);
  ESP.restart();
}

void setupWeb() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/feed", HTTP_POST, handleFeed);
  server.on("/api/stop", HTTP_POST, handleStop);
  server.on("/api/calibrate/run", HTTP_POST, handleCalRun);
  server.on("/api/calibrate/save", HTTP_POST, handleCalSave);
  server.on("/api/servo", HTTP_POST, handleServoTest);
  server.on("/api/time", HTTP_POST, handleSetTime);
  server.on("/api/ntp", HTTP_POST, handleNtp);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/beep", HTTP_POST, handleBeep);
  server.on("/api/restart", HTTP_POST, handleRestart);
  server.onNotFound([]() {
    // captive-portal sederhana saat mode AP
    if (apMode) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); }
    else server.send(404, "text/plain", "Not found");
  });
  server.begin();
}

// ================== Setup & loop ==================
const char *resetReasonText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "restart software";
    case ESP_RST_PANIC: return "CRASH (panic)";
    case ESP_RST_INT_WDT: return "CRASH (interrupt watchdog)";
    case ESP_RST_TASK_WDT: return "CRASH (task watchdog)";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "BROWNOUT (tegangan drop)";
    case ESP_RST_DEEPSLEEP: return "bangun dari deep sleep";
    case ESP_RST_EXT: return "tombol reset";
    default: return "lainnya";
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);  // beri waktu catu daya stabil
  esp_reset_reason_t rr = esp_reset_reason();
  resetReason = resetReasonText(rr);
  if (bootMagic != 0xFEEDC0DE || rr == ESP_RST_POWERON) { bootMagic = 0xFEEDC0DE; bootLoopCount = 0; }
  bool abnormal = rr == ESP_RST_BROWNOUT || rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT;
  if (abnormal) bootLoopCount++; else bootLoopCount = 0;
  safeMode = bootLoopCount >= 3;
  Serial.println("\n=== Auto Feeder ESP32-C3 ===");
  Serial.printf("[BOOT] reset: %s, restart beruntun: %u\n", resetReason.c_str(), (unsigned)bootLoopCount);
  if (rr == ESP_RST_BROWNOUT)
    Serial.println("[BOOT] PERINGATAN: brownout. Pakai adaptor 5V >=2A, servo jangan diambil dari USB laptop.");
  if (safeMode)
    Serial.println("[SAFE] boot loop terdeteksi -> SAFE MODE: servo nonaktif, WiFi daya minimum. Perbaiki catu daya lalu tekan RESET.");

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_US_TRIG, OUTPUT);
  digitalWrite(PIN_US_TRIG, LOW);
  pinMode(PIN_US_ECHO, INPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);  // tombol ke GND

  display.setBrightness(4);
  display.setSegments(TXT_FEED);
  if (safeMode) {
    const uint8_t SAFE[] = {SEG_A | SEG_C | SEG_D | SEG_F | SEG_G, SEG_A | SEG_B | SEG_C | SEG_E | SEG_F | SEG_G,
                            SEG_A | SEG_E | SEG_F | SEG_G, SEG_A | SEG_D | SEG_E | SEG_F | SEG_G};
    display.setSegments(SAFE);
    delay(1500);
  }

  prefs.begin("feeder", false);
  loadConfig();
  applyTz();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  rtcOk = rtc.begin();
  if (!rtcOk) Serial.println("[RTC] DS3231 tidak terdeteksi!");
  else if (rtc.lostPower()) {
    Serial.println("[RTC] baterai habis/baru, set ke waktu kompilasi");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  // Servo TIDAK digerakkan saat boot (lonjakan arus + WiFi bisa bikin brownout).
  // Servo hanya di-attach saat memberi pakan / tes, lalu dilepas lagi.
  servo.setPeriodHertz(50);
  servo.attach(PIN_SERVO, 500, 2400);  // setup PWM sekali, tanpa pulsa (servo tidak bergerak)

  setupWiFi();
  setupWeb();

  DateTime n = nowLocal();
  todayDay = n.day();
  lastSchedMinute = n.hour() * 60 + n.minute();  // jangan pakan saat baru nyala
  beep(1, 80, 80, true);
  Serial.printf("[READY] %s  jadwal: %d\n", fmtTime(n).c_str(), cfg.schCount);
}

void loop() {
  if (bootLoopCount && millis() > 30000) bootLoopCount = 0;  // sudah stabil
  server.handleClient();
  feedLoop();
  buzzerLoop();
  ultrasonicLoop();
  schedulerLoop();
  buttonLoop();
  selfTestLoop();
  displayLoop();
  lowAlarmLoop();

  // sinkron NTP tiap 6 jam
  if (WiFi.status() == WL_CONNECTED && millis() - lastNtpSync > 6UL * 3600UL * 1000UL) {
    lastNtpSync = millis();
    syncNtp();
  }
  delay(2);
}
