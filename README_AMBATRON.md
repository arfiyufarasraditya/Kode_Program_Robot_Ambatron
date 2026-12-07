# AMBATRON – IoT-Based Mobile Robot

AMBATRON adalah robot bergerak berbasis Internet of Things (IoT) yang menggunakan ESP32 sebagai mikrokontroler utama. Robot dapat dikendalikan dari jarak jauh melalui dashboard web yang terhubung ke Firebase Realtime Database. Sistem juga dilengkapi sensor suhu inframerah MLX90614, dua aktuator servo, pencatatan data menggunakan MicroSD, serta pemantauan status perangkat melalui Firebase.

> **Catatan repository:** File program yang disertakan pada repository ini merupakan firmware ESP32 utama. Firmware ESP32-CAM/CAMVISION perlu ditambahkan sebagai file atau folder terpisah apabila ingin menyertakan kode kamera.

## Fitur Utama

- Kendali gerak robot melalui dashboard web dan Firebase Realtime Database.
- Kendali motor DC melalui driver L298N.
- Pengaturan kecepatan motor.
- Kendali dua servo: capit dan mekanisme pengangkat.
- Pembacaan suhu objek dan suhu lingkungan menggunakan MLX90614.
- Pengiriman status suhu dan kondisi komponen ke Firebase.
- Pengiriman notifikasi `hotspot: true` ke Firebase GARUDA ketika suhu objek mencapai atau melebihi 45 °C.
- Pencatatan data suhu ke MicroSD dalam format CSV.
- Sinkronisasi tanggal dan waktu menggunakan NTP dengan zona waktu UTC+7.
- Konfigurasi Wi-Fi menggunakan WiFiManager.

## Perangkat Keras

Komponen yang digunakan pada sistem utama berdasarkan program ESP32:

- ESP32
- Driver motor L298N
- Dua motor DC
- Dua servo (capit dan lift)
- Sensor suhu inframerah MLX90614
- Modul MicroSD
- Modul RTC DS3231 pada rancangan perangkat keras
- Catu daya dan rangkaian pendukung

ESP32-CAM merupakan modul kamera pendukung dan menggunakan program tersendiri. Kode kamera tidak terdapat dalam file firmware utama yang sedang dijelaskan di sini.

## Pemetaan Pin ESP32

| Komponen | Pin ESP32 |
|---|---|
| L298N ENA | GPIO 33 |
| L298N ENB | GPIO 12 |
| L298N IN1 | GPIO 25 |
| L298N IN2 | GPIO 26 |
| L298N IN3 | GPIO 27 |
| L298N IN4 | GPIO 14 |
| Servo capit | GPIO 17 |
| Servo lift | GPIO 18 |
| I2C SDA (MLX90614) | GPIO 21 |
| I2C SCL (MLX90614) | GPIO 22 |
| MicroSD CS | GPIO 4 |
| MicroSD SCK | GPIO 16 |
| MicroSD MISO | GPIO 34 |
| MicroSD MOSI | GPIO 32 |

**Perhatian:** Pastikan tegangan, arus, polaritas, dan ground bersama sesuai dengan spesifikasi setiap modul sebelum menyalakan robot. Jangan memasok motor atau servo langsung dari pin 3.3 V ESP32.

## Platform dan Library

Platform/perangkat lunak yang digunakan:

- Arduino IDE – untuk mengedit, mengompilasi, dan mengunggah firmware.
- Firebase Realtime Database – untuk menerima perintah kendali dan menyimpan data monitoring.
- GitHub Pages – untuk meng-host dashboard web, jika dashboard dipublikasikan melalui layanan ini.
- NTP Server – untuk sinkronisasi waktu melalui internet.
- CAMVISION – antarmuka web untuk demonstrasi kamera ESP32-CAM, dengan firmware terpisah.

Library Arduino yang digunakan oleh firmware utama:

- `WiFi`
- `WiFiManager`
- `HTTPClient`
- `Wire`
- `SPI`
- `SD`
- `time`
- `Adafruit_MLX90614`
- `ESP32Servo`
- `Firebase_ESP_Client`

Pasang library yang diperlukan melalui Library Manager Arduino IDE atau sumber resmi masing-masing library. Pilih board ESP32 yang sesuai dengan perangkat yang digunakan.

## Cara Kerja Sistem

1. ESP32 melakukan inisialisasi pin motor, servo, sensor MLX90614, dan MicroSD.
2. WiFiManager membuka portal konfigurasi Wi-Fi bernama `AMBATRON-WIFI`. Hubungkan perangkat ke jaringan Wi-Fi melalui portal tersebut.
3. Setelah tersambung ke internet, ESP32 melakukan sinkronisasi waktu menggunakan NTP (UTC+7).
4. ESP32 melakukan autentikasi anonim ke Firebase dan membuka stream pada path `/control`.
5. Perintah dari dashboard diterima melalui Firebase, kemudian diterapkan untuk menggerakkan motor atau mengubah posisi servo.
6. Data suhu, waktu, tanggal, status motor, MicroSD, MLX90614, dan status sinkronisasi waktu dikirim ke Firebase pada path `/status`.
7. Data suhu disimpan ke file CSV di MicroSD setiap 10 detik.
8. Jika suhu objek mencapai atau melebihi 45 °C, ESP32 mengirimkan nilai `hotspot: true` ke path misi GARUDA yang dikonfigurasi pada firmware.

## Perintah Kendali Robot

Perintah gerak yang diproses firmware:

| Perintah | Fungsi |
|---|---|
| `W` | Maju |
| `S` | Mundur |
| `A` | Belok kiri |
| `D` | Belok kanan |
| `WA` | Maju sambil belok kiri |
| `WD` | Maju sambil belok kanan |
| `X` | Berhenti |

Nilai kecepatan motor dibatasi pada rentang `0–255`. Sudut masing-masing servo dibatasi pada rentang `0–180` derajat.

## Struktur Data Firebase

Firmware menggunakan beberapa lokasi data berikut:

- `/control` – stream perintah kendali robot.
  - `command`
  - `speed`
  - `servo/capit`
  - `servo/lift`
- `/status` – data monitoring yang dikirim ESP32.
  - `temperature`
  - `ambient`
  - `time`
  - `date`
  - `motor`
  - `sd`
  - `mlx`
  - `rtc`
- `/missions/team12` – lokasi pengiriman status hotspot ke database GARUDA yang dikonfigurasi pada firmware.

Contoh bentuk data monitoring pada `/status`:

```json
{
  "temperature": 32.5,
  "ambient": 29.8,
  "time": "14:30:00",
  "date": "07-12-2026",
  "motor": "STOP",
  "sd": "OK",
  "mlx": "OK",
  "rtc": "OK"
}
```

Nilai di atas hanya contoh format, bukan data pengukuran aktual.

## Pencatatan Data MicroSD

Firmware membuat file `/robot_log.csv` jika file tersebut belum tersedia. Header CSV yang digunakan:

```csv
Tanggal,Waktu,Suhu_Objek,Suhu_Lingkungan
```

Data ditambahkan setiap 10 detik selama MicroSD berhasil diinisialisasi dan sensor tersedia.

## Konfigurasi Sebelum Digunakan

1. Buka file firmware `.ino` menggunakan Arduino IDE.
2. Pastikan board ESP32 dan port yang benar telah dipilih.
3. Pasang semua library yang diperlukan.
4. Siapkan Firebase Realtime Database dan konfigurasi autentikasi serta aturan akses yang sesuai.
5. Periksa konfigurasi URL database dan API key Firebase pada firmware.
6. Unggah program ke ESP32.
7. Nyalakan robot, lalu hubungkan perangkat ke portal Wi-Fi `AMBATRON-WIFI` untuk memilih jaringan Wi-Fi.
8. Buka dashboard AMBATRON dan pastikan dashboard menggunakan Firebase project/path yang sama dengan firmware.

**Keamanan:** Jangan mempublikasikan API key, kata sandi Wi-Fi, token, atau kredensial privat. Atur Firebase Security Rules agar akses database tidak terbuka untuk publik. Jika kredensial pernah terunggah ke repository publik, lakukan rotasi/perubahan kredensial yang relevan dan periksa aturan akses database.

## Catatan Penting tentang RTC dan Waktu

Walaupun DS3231 tercantum pada rancangan perangkat keras, firmware yang dijelaskan di README ini mengambil waktu menggunakan NTP (`configTime()` dan `getLocalTime()`). Kode ini tidak menginisialisasi atau membaca DS3231 menggunakan library khusus DS3231. Karena itu, status `rtc` pada data monitoring menunjukkan keberhasilan memperoleh waktu sistem dari NTP, bukan hasil pemeriksaan langsung modul DS3231.

## Pengembangan ESP32-CAM

ESP32-CAM digunakan sebagai kamera pemantau melalui antarmuka CAMVISION. Tambahkan firmware ESP32-CAM secara terpisah ke repository, misalnya dalam folder `ESP32-CAM/`, setelah file program kameranya siap. Jangan menganggap file firmware utama AMBATRON sudah mencakup program ESP32-CAM.

## Lisensi

Tambahkan jenis lisensi yang sesuai jika repository akan dibagikan atau digunakan kembali oleh pihak lain.

## Kontributor

- Arfiyu Faras Raditya
- Gilang Pratama Putra
- M. Naufal Fakriansyah

---

**AMBATRON – IoT-Based Mobile Robot**
