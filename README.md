# Auto Feeder ESP32-C3 SuperMini

Pemberi pakan ikan otomatis berbasis ESP32-C3 SuperMini, dengan web server untuk mengatur jadwal (timer) dan takaran (gram) pakan yang dikeluarkan.

**Flash langsung dari browser:** https://davidsetiadi.github.io/flasher/ (Chrome/Edge desktop, tanpa install apa pun)

[![Flash firmware](https://img.shields.io/badge/Flash%20firmware-Web%20Flasher-0f8a6b?style=for-the-badge)](https://davidsetiadi.github.io/flasher/)
[![Download firmware](https://img.shields.io/badge/Download-.bin%20%26%20Serial%20Monitor-2f80ed?style=for-the-badge)](https://github.com/davidsetiadi/auto_feeder_esp32/releases/tag/latest)

## Fitur

- Jadwal pakan sampai 8 kali sehari, dengan takaran gram per jadwal, dari RTC DS3231 (jalan tanpa WiFi).
- Takaran dalam gram, dikonversi ke lama servo terbuka lewat kalibrasi gram/detik.
- Mode pulsa: takaran besar dibagi jadi beberapa kali buka-tutup supaya corong tidak macet.
- Level pakan diukur oleh JSN-SR04T (median filter) dan ditampilkan di TM1637 (`P 62` = 62%). Tampilan bergantian dengan jam `HH:MM` dan `LO` saat pakan hampir habis.
- Buzzer berbunyi sebelum pakan keluar, saat selesai, dan sebagai alarm pakan hampir habis (tiap 30 menit, pukul 06.00–21.00).
- Web UI responsif (HP/PC): status, pakan manual, jadwal, kalibrasi, tes servo, setelan sensor, WiFi, dan riwayat.
- Jam disinkronkan lewat NTP saat online, atau bisa disamakan dengan jam HP dari web.
- Mode AP otomatis bila WiFi belum diatur atau gagal terhubung.
- Pengaturan disimpan di NVS (Preferences), jadi tidak hilang saat listrik padam.

## Tombol test manual

Push button di **GPIO1** (ke GND):

| Aksi | Fungsi |
|---|---|
| Tekan sebentar | Keluarkan pakan porsi tes (default 10 g, ubah di web: Umum → Takaran tombol fisik). Kalau pakan sedang keluar, tekan sebentar untuk menghentikannya. |
| Tekan 2x | Tampilkan IP di display: `IP`, lalu keempat angka IP berurutan (`AP` bila mode hotspot). |
| Tahan 3 detik | Self-test semua perangkat: display `8888` + buzzer → servo `OPEn` / `CLOS` → jarak sensor `d 38` (cm) → jam RTC → `donE` (semua OK, 2 beep) atau `Err` (ada yang gagal, 4 beep). Detail hasil tampil di Serial Monitor. |

Jadwal yang jatuh saat self-test atau saat pakan sedang keluar tidak hilang. Jadwal itu dijalankan begitu prosesnya selesai, selama masih di menit yang sama.

## Wiring

![Wiring Auto Feeder ESP32-C3 SuperMini](docs/wiring.png)

Versi vektor: [`docs/wiring.svg`](docs/wiring.svg). Untuk mengubah gambar, edit lalu jalankan `python docs/make_wiring.py`.

| Komponen | Pin modul | ESP32-C3 SuperMini |
|---|---|---|
| DS3231 | SDA / SCL / VCC / GND | GPIO8 / GPIO9 / 3V3 / GND |
| JSN-SR04T | TRIG / ECHO / VCC / GND | GPIO3 / GPIO4 (lewat pembagi 1k/2k) / 5V / GND |
| TM1637 | CLK / DIO / VCC / GND | GPIO6 / GPIO7 / 3V3 / GND |
| Servo | Signal / VCC / GND | GPIO10 / 5V adaptor / GND |
| Buzzer aktif | + / − | 5V / kolektor S8050 (basis ke GPIO5 lewat 1kΩ, emitor ke GND) |
| Tombol test (push button) | kaki 1 / kaki 2 | GPIO1 / GND (pull-up internal, tanpa resistor) |

Catatan:
- Pakai adaptor 5V 3A. Pin 5V ESP32, SR04T, servo, dan buzzer diambil dari rel 5V adaptor. Semua GND disatukan.
- ECHO JSN-SR04T keluar 5V. Pasang pembagi tegangan: ECHO → 1kΩ → GPIO4 → 2kΩ → GND.
- Pasang kapasitor 470–1000µF di dekat konektor servo.
- Ubah pin di `include/pins.h` bila perlu.

## Flash tanpa compile (file .bin siap pakai)

Setiap ada push ke `main`, GitHub Actions mengompilasi firmware dan menerbitkannya di halaman
[Releases → latest](https://github.com/davidsetiadi/auto_feeder_esp32/releases/tag/latest).

Cara paling mudah adalah lewat web flasher **https://davidsetiadi.github.io/flasher/**:
1. Colokkan board, lalu klik **Connect** dan pilih port-nya.
2. Buka tab **Katalog**, lalu klik **Pakai** pada Auto Feeder.
3. Klik **Flash firmware**. Centang "Hapus seluruh flash" kalau ingin instal bersih.

Atau flash manual lewat browser (Chrome/Edge):
1. Unduh `auto_feeder_esp32c3_factory.bin`.
2. Buka https://espressif.github.io/esptool-js/, sambungkan board lewat USB, lalu klik Connect.
3. Isi Flash Address `0x0`, pilih file factory tadi, lalu klik Program.
4. Setelah selesai, tekan RESET.

Atau lewat esptool:

```bash
esptool.py --chip esp32c3 --port COM5 --baud 921600 write_flash 0x0 auto_feeder_esp32c3_factory.bin
```

Kalau board tidak terdeteksi, tahan BOOT, tekan RESET, lalu lepas BOOT.

## Serial Monitor (aplikasi Windows)

`AutoFeederSerialMonitor.exe` juga tersedia di [Releases → latest](https://github.com/davidsetiadi/auto_feeder_esp32/releases/tag/latest). Aplikasi ini berdiri sendiri, jadi tidak perlu install Python maupun Arduino IDE.

- Pilih port COM, set baud 115200, lalu klik Hubungkan. Kalau board di-reset atau dicabut, aplikasi otomatis menyambung ulang.
- IP perangkat terdeteksi otomatis dari log `[WiFi] IP ...`. Tombol Buka web UI langsung membuka halaman alat.
- Tersedia timestamp, filter teks, warna per tag ([WiFi], [FEED], error), kirim perintah, Reset board, dan Simpan log.

Sumber kodenya ada di `tools/serial_monitor/`. Untuk menjalankan tanpa build: `pip install pyserial` lalu `python serial_monitor.py`.

## Troubleshooting: port USB konek-diskonek terus / board restart berulang

Gejala ini biasanya **brownout** (tegangan drop) saat WiFi dan servo menyala bersamaan.

- Firmware sudah memakai daya WiFi rendah (8.5 dBm) dan tidak menggerakkan servo saat boot.
- Pakai **adaptor 5V ≥2A** untuk servo. Jangan ambil daya servo dari port USB laptop. Pasang kapasitor 470–1000µF dekat servo.
- Saat flash dan tes awal lewat USB, cabut dulu kabel 5V servo.
- Alasan reset tercetak di Serial Monitor saat boot, misalnya `[BOOT] reset: BROWNOUT (tegangan drop)` atau `CRASH (panic)`.
- Kalau terjadi 3 kali reset abnormal berturut-turut, alat masuk **SAFE MODE**: display menampilkan `SAFE`, servo dinonaktifkan, dan WiFi memakai daya minimum. Web UI tetap bisa dibuka untuk melihat penyebabnya. Perbaiki catu daya, lalu tekan RESET.

## Build & upload

Gunakan [PlatformIO](https://platformio.org/) (VS Code + ekstensi PlatformIO):

```bash
pio run -t upload
pio device monitor
```

Library diunduh otomatis: RTClib, TM1637 (avishorp), ESP32Servo, dan ArduinoJson 7.

Kalau upload gagal, tahan tombol BOOT, tekan RESET, lalu lepas BOOT, kemudian ulangi upload.

## Pemakaian pertama

1. Nyalakan alat. Karena WiFi belum diatur, alat membuat hotspot `AutoFeeder-XXXX` dengan password `pakan1234`.
2. Sambungkan HP ke hotspot itu lalu buka `http://192.168.4.1`.
3. Di bagian WiFi, pilih jaringan rumah dan isi password, lalu tekan Simpan & restart. Setelah itu buka `http://autofeeder.local` atau IP yang muncul di Serial Monitor.
4. Lakukan kalibrasi takaran:
   - Taruh wadah di bawah corong.
   - Klik Jalankan tes (misalnya 5 detik).
   - Timbang pakan yang keluar, isi beratnya, lalu klik Simpan kalibrasi.
5. Kalibrasi sensor level:
   - Saat hopper kosong, klik Pakai jarak sekarang di kolom jarak kosong.
   - Saat hopper penuh, lakukan hal yang sama di kolom jarak penuh.
6. Atur jadwal dan takaran, lalu klik Simpan jadwal.

## REST API

| Method | Endpoint | Body / keterangan |
|---|---|---|
| GET | `/api/status` | status, level, jadwal berikutnya, log |
| GET | `/api/config` | seluruh pengaturan (tanpa password WiFi) |
| POST | `/api/config` | field apa pun dari config, mis. `{"schedules":[{"en":true,"h":7,"m":0,"g":50}]}` |
| POST | `/api/feed` | `{"grams":20}` |
| POST | `/api/stop` | hentikan pakan |
| POST | `/api/calibrate/run` | `{"seconds":5}` |
| POST | `/api/calibrate/save` | `{"seconds":5,"grams":24}` |
| POST | `/api/servo` | `{"angle":90}` |
| POST | `/api/time` | `{"y":2026,"mo":12,"d":11,"h":18,"mi":30,"s":0}` |
| POST | `/api/ntp` | sinkron NTP |
| GET | `/api/scan` | daftar WiFi |
| POST | `/api/wifi` | `{"ssid":"...","pass":"..."}` lalu restart |
| POST | `/api/beep` | tes buzzer |
| POST | `/api/restart` | restart |

Endpoint ini bisa dipakai nanti untuk integrasi ke aplikasi lain, misalnya dashboard kolam.

## Struktur

```
include/pins.h       pin & konstanta
include/web_page.h   halaman web (HTML/CSS/JS)
src/main.cpp         firmware
platformio.ini
```
