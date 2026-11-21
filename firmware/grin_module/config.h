// GRIN Takip modülü — yapılandırma (şifre/token İÇERMEZ; onlar secrets.h'de)
// Kart: Waveshare ESP32-S3-A7670E-4G. Pinler: SPEC.md §8 ve DEVIR-NOTU.md §3 (masa testinde doğrulananlar).
#pragma once

#include "secrets.h"   // DEVICE_ID, DEVICE_TOKEN, MQTT_HOST, NTRIP_* — secrets.example.h'den kopyalanır, repoya girmez

#define FW_VERSION       "0.4.0"

// ---- Hücresel ----
#define APN              "internet"      // Türk Telekom: "internet" (2026-10-14 doğrulandı)
#define APN_USER         ""
#define APN_PASS         ""
// MQTT taşıma: 1 = MQTT over WebSocket + TLS (wss://MQTT_HOST:443 MQTT_WS_PATH) — apps.finale.com.tr/grin
//              0 = düz MQTT (TCP, MQTT_PORT) — yerel ağ testleri için
#define MQTT_USE_WSS     1
#define MQTT_WS_PATH     "/grin/mqtt"
#if MQTT_USE_WSS
#define MQTT_PORT        443
#else
#define MQTT_PORT        1883
#endif
#define MQTT_KEEPALIVE   60
#define MODEM_AT_DEBUG   0         // 1: modemle AT konuşmasını USB konsola da yaz (sorun giderme)
#define NTP_SERVER       "pool.ntp.org"  // GNSS saati yokken zaman damgası modem üzerinden NTP ile alınır

// ---- NTRIP (TUSAGA-Aktif) — RTK alıcısı ve abonelik gelene kadar kapalı ----
#define NTRIP_ENABLED    0         // açmadan önce: RTCM → ZED-F9P (I2C pushRawData) aktarımı yazılacak (#9)

// ---- Zamanlama ----
#define TELEMETRY_PERIOD_MS   1000
#define STATUS_PERIOD_MS      30000
#define GGA_UPLOAD_PERIOD_MS  10000     // NTRIP VRS için konum bildirimi
#define SESSION_IDLE_END_MS   600000    // 10 dk mowing yok → oturum sonu (SPEC §7)
#define IMU_PERIOD_MS         10        // titreşim örnekleme ~100 Hz (12_hepsi ile aynı)
#define SENSOR_PERIOD_MS      100       // ToF + ultrasonik 10 Hz

// ---- Masa testi ----
// 1: her telemetri paketi USB'den de JSON satırı olarak yazılır (kopru/kopru.py okuyabilsin).
// Sahada 0 yapılır; köprü ve 4G aynı anda çalışırsa sunucuya aynı paket iki kez gider.
#define USB_JSON_OUTPUT  1

// ---- Pinler (Waveshare ESP32-S3-A7670E-4G; ✅ = masa testinde doğrulandı) ----
#define PIN_I2C_SDA        15   // ✅
#define PIN_I2C_SCL        16   // ✅ 100 kHz
#define PIN_TOF_REAR_XSHUT 7    // ✅ arka VL53L1X; ön sensörün XSHUT'u boş
#define PIN_US_RX          39   // ✅ A02YYUW sensör TX → IO39 (yazılım seri, 9600)
#define PIN_MODEM_RX       17   // ✅ 2026-10-14, 115200 baud
#define PIN_MODEM_TX       18   // ✅
#define PIN_SD_CLK         5    // ✅ SDMMC 1-bit
#define PIN_SD_CMD         4    // ✅
#define PIN_SD_D0          6    // ✅
#define PIN_LED_RGB        38   // ✅ (04_waveshare_led)

// ---- I2C adresleri (✅ 12_hepsi) ----
#define ADDR_TOF_FRONT   0x2A   // açılışta 0x29 → 0x2A taşınır
#define ADDR_TOF_REAR    0x29
#define ADDR_MPU6050     0x68   // klon: ham register
#define ADDR_BME280      0x76
#define ADDR_MAX17048    0x36   // kart üstü pil ölçer
#define ADDR_GNSS        0x42   // ✅ ZED-F9P (SparkFun GPS-RTK2), Qwiic ile I2C'de (2026-11-21)

// ---- Çim boyu = montaj yüksekliği − ölçülen mesafe ----
// Montaj yüksekliği sahada beton zeminde kalibre edilir (Serial'e 'c' ya da MQTT {"cmd":"calibrate"}),
// NVS'ye kaydedilir. Kalibrasyon yoksa aşağıdaki değer kullanılır — VARSAYIM, doğrulanacak.
#define DEFAULT_MOUNT_HEIGHT_MM  270
#define GRASS_MAX_MM             400

// ---- Durum tespiti eşikleri ----
#define VIB_MOWING_RMS     1.5f   // m/s² — 12_hepsi masa eşiği; motorlu makinede sahada kalibre edilecek
#define TRANSPORT_SPEED_MS 2.2f   // m/s (≈8 km/sa) üstü = taşınıyor (GNSS gerekir)

// ---- Toprak nemi (ADS1115 siparişte) ----
#define HAS_ADS1115      0        // donanım gelince 1; Adafruit ADS1X15 kütüphanesi gerekir
#define SOIL_DRY_V       2.80f    // VARSAYIM — kuru havada ölçülecek
#define SOIL_WET_V       1.20f    // VARSAYIM — suda ölçülecek
