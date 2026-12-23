#pragma once
#include <Arduino.h>

// Driver servo sederhana pakai LEDC langsung.
// Pengganti ESP32Servo: di ESP32-C3 + core 2.x, attach() setelah detach()
// sering tidak mengeluarkan PWM lagi -> servo hanya bergerak sekali.
// Di sini pin di-setup SEKALI; detach() hanya menghentikan pulsa (duty 0).
class LedcServo {
 public:
  void setPeriodHertz(int) {}  // tetap 50 Hz, dipertahankan agar kompatibel

  void attach(int pin, int minUs = 500, int maxUs = 2400) {
    _minUs = minUs;
    _maxUs = maxUs;
    if (_pin == pin) return;  // sudah siap
    _pin = pin;
    // coba resolusi 14 -> 12 -> 10 bit sampai setup PWM berhasil
    const uint8_t tries[] = {14, 12, 10};
    for (uint8_t b : tries) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
      _ok = ledcAttach(_pin, FREQ, b);
#else
      _ok = ledcSetup(CHANNEL, FREQ, b) > 0;
      if (_ok) ledcAttachPin(_pin, CHANNEL);
#endif
      if (_ok) { _bits = b; break; }
    }
    Serial.printf("[SERVO] PWM GPIO%d 50Hz %d-bit: %s\n", _pin, _bits, _ok ? "OK" : "GAGAL");
    writeDuty(0);  // belum ada pulsa = servo diam, tidak menarik arus besar
  }

  void write(int angle) {
    if (_pin < 0) return;
    angle = constrain(angle, 0, 180);
    uint32_t us = _minUs + (uint32_t)(_maxUs - _minUs) * angle / 180;
    uint32_t duty = (us * ((1UL << _bits) - 1)) / PERIOD_US;
    writeDuty(duty);
    _angle = angle;
    Serial.printf("[SERVO] %d derajat (%lu us, duty %lu)%s\n", angle, (unsigned long)us, (unsigned long)duty, _ok ? "" : " -- PWM GAGAL");
  }

  void detach() { if (_pin >= 0) writeDuty(0); }  // stop pulsa, pin tetap siap
  int read() const { return _angle; }
  bool ok() const { return _ok; }

 private:
  static const int CHANNEL = 0;
  static const int FREQ = 50;
  static const uint32_t PERIOD_US = 20000;
  int _pin = -1, _minUs = 500, _maxUs = 2400, _angle = 0;
  uint8_t _bits = 14;
  bool _ok = false;

  void writeDuty(uint32_t d) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(_pin, d);
#else
    ledcWrite(CHANNEL, d);
#endif
  }
};
