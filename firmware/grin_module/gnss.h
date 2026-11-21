// GNSS katmanı: SparkFun GPS-RTK2 (ZED-F9P) — I2C 0x42 (Qwiic, IO15/IO16, sensörlerle aynı hat).
// UBX-NAV-PVT (SparkFun u-blox GNSS v3): fix türü, RTK çözümü, GERÇEK yatay doğruluk (hAcc), hız, yön, UTC.
// Masa testi: arduino/15_hepsi_gps (2026-11-21, 3D fix, 10 uydu, hAcc ~7,7 m — anten iç mekânda/pencerede).
// I2C (Wire) yalnız ölçüm görevinden kullanılır; NTRIP RTCM'i ZED-F9P'ye yazmak için kuyruk gerekecek (#9).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <SparkFun_u-blox_GNSS_v3.h>
#include "config.h"
#include "timeutil.h"

class Gnss {
 public:
  bool ok = false;

  void begin() {
    ok = gps.begin(Wire, ADDR_GNSS);
    if (ok) {
      gps.setI2CTransactionSize(32);      // kütüphane varsayılanı; 128 ile I2C okumaları 0xFF dönüp checksum bozuluyordu
      gps.setI2COutput(COM_TYPE_UBX);     // I2C'den yalnız UBX
      gps.setNavigationFrequency(1);      // 1 Hz
      // Alıcı her saniye PVT'yi kendisi gönderir; kütüphane paketi geri çağırmayla TEK seferde verir.
      // (Önceki yöntem — getPVT + her alan için ayrı getter — ~6 sn'de bir 3,07 sn bloklanıyordu, 2026-11-21.)
      self = this;
      gps.setAutoPVTcallbackPtr(&onPvt);
    }
    Serial.printf("GNSS (ZED-F9P, I2C 0x%02X): %s\n", ADDR_GNSS, ok ? "OK" : "YOK");
  }

  // Ölçüm döngüsünden sık çağrılır; yeni PVT geldiyse değerleri saklar (beklemez).
  void poll() {
    if (!ok) {                              // sonradan takılırsa 10 sn'de bir yeniden dene
      if (millis() - tRetry > 10000) { tRetry = millis(); begin(); }
      return;
    }
    if (millis() - tPoll < 200) return;   // alıcı 1 Hz üretir; her döngüde I2C'yi yoklamaya gerek yok
    tPoll = millis();
    gps.checkUblox();       // I2C'den gelen baytları işle
    gps.checkCallbacks();   // yeni PVT geldiyse onPvt çağrılır
  }

  bool fresh() { return ok && p.at && millis() - p.at < 3000; }   // son 3 sn'de PVT geldi mi
  bool hasFix() { return fresh() && p.fixOk && p.fixType >= 2 && p.fixType <= 4; }
  bool hasTime() { return fresh() && p.timeOk && p.unix > 1735689600; }   // 2025 sonrası
  // SPEC §3.1 fix: 0 yok, 1 GPS, 2 DGPS, 4 RTK fix, 5 RTK float
  int fixQuality() {
    if (!hasFix()) return 0;
    if (p.carr == 2) return 4;
    if (p.carr == 1) return 5;
    return p.diff ? 2 : 1;
  }
  double lat() { return p.lat; }
  double lon() { return p.lon; }
  float hacc() { return p.hacc; }
  float speedMs() { return hasFix() ? p.spd : 0; }
  float heading() { return p.hdg; }
  int sats() { return fresh() ? p.sats : 0; }
  uint32_t unixTime() { return p.unix + (millis() - p.at) / 1000; }   // PVT'den bu yana geçen süre eklenir
  const String& lastGga() { static String bos; return bos; }   // NTRIP VRS için GGA: PVT'den üretilecek (#9)

 private:
  SFE_UBLOX_GNSS gps;
  static Gnss* self;
  static void onPvt(UBX_NAV_PVT_data_t* d) {
    auto& p = self->p;
    p.fixType = d->fixType;
    p.fixOk = d->flags.bits.gnssFixOK;
    p.carr = d->flags.bits.carrSoln;
    p.diff = d->flags.bits.diffSoln;
    p.sats = d->numSV;
    p.lat = d->lat / 1e7;
    p.lon = d->lon / 1e7;
    p.hacc = d->hAcc / 1000.0f;   // mm → m
    p.spd = d->gSpeed / 1000.0f;  // mm/s → m/s
    p.hdg = d->headMot / 1e5f;    // 1e-5 derece → derece
    p.timeOk = d->valid.bits.validDate && d->valid.bits.validTime;
    p.unix = p.timeOk ? civilToUnix(d->year, d->month, d->day, d->hour, d->min, d->sec) : 0;
    p.at = millis();
  }
  struct { uint8_t fixType = 0, carr = 0, sats = 0; bool fixOk = false, diff = false, timeOk = false;
           double lat = 0, lon = 0; float hacc = 0, spd = 0, hdg = 0; uint32_t unix = 0, at = 0; } p;
  uint32_t tRetry = 0, tPoll = 0;
};

Gnss* Gnss::self = nullptr;
