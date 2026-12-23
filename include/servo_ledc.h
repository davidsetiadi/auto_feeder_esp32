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
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(_pin, FREQ, RES_BITS);
#else
    ledcSetup(CHANNEL, FREQ, RES_BITS);
    ledcAttachPin(_pin, CHANNEL);
#endif
    writeDuty(0);  // belum ada pulsa = servo diam, tidak menarik arus besar
  }

  void write(int angle) {
    if (_pin < 0) return;
    angle = constrain(angle, 0, 180);
    uint32_t us = _minUs + (uint32_t)(_maxUs - _minUs) * angle / 180;
    writeDuty((us * ((1UL << RES_BITS) - 1)) / PERIOD_US);
    _angle = angle;
  }

  void detach() { if (_pin >= 0) writeDuty(0); }  // stop pulsa, pin tetap siap
  int read() const { return _angle; }

 private:
  static const int CHANNEL = 0;
  static const int FREQ = 50;
  static const int RES_BITS = 14;
  static const uint32_t PERIOD_US = 20000;
  int _pin = -1, _minUs = 500, _maxUs = 2400, _angle = 0;

  void writeDuty(uint32_t d) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(_pin, d);
#else
    ledcWrite(CHANNEL, d);
#endif
  }
};
