#pragma once

// ===== Pin mapping ESP32-C3 SuperMini =====
// DS3231 (I2C, VCC 3V3)
#define PIN_I2C_SDA   8
#define PIN_I2C_SCL   9

// JSN-SR04T (VCC 5V) - ECHO wajib lewat pembagi tegangan 1k/2k
#define PIN_US_TRIG   3
#define PIN_US_ECHO   4

// TM1637 4 digit (VCC 3V3)
#define PIN_TM_CLK    6
#define PIN_TM_DIO    7

// Servo (VCC 5V langsung dari adaptor)
#define PIN_SERVO     10

// Buzzer aktif lewat transistor S8050 (HIGH = bunyi)
#define PIN_BUZZER    5

// Tombol test manual (push button ke GND, pakai pull-up internal)
//  - tekan sebentar : keluarkan pakan porsi tes / hentikan pakan
//  - tekan 2x       : tampilkan IP di display
//  - tahan 3 detik  : self-test semua perangkat
#define PIN_BUTTON    1

// ===== Default Access Point (mode setup) =====
#define AP_PASSWORD   "pakan1234"
#define MDNS_HOST     "autofeeder"   // http://autofeeder.local

#define MAX_SCHEDULES 8
#define FEED_LOG_SIZE 10
