/*
  GRIN Takip modülü — ana program
  Kart: Waveshare ESP32-S3-A7670E-4G
  Arduino: "ESP32S3 Dev Module", USB CDC On Boot: DISABLED (Enabled ile Serial çıktısı bozuk gelir)
  arduino-cli FQBN: esp32:esp32:esp32s3

  Kurulum: secrets.example.h → secrets.h kopyala ve doldur (secrets.h repoya girmez).
  Kütüphaneler: TinyGSM 0.12, PubSubClient, ArduinoJson 7, TinyGPSPlus, EspSoftwareSerial,
                Adafruit BME280 Library (+ Unified Sensor, BusIO), VL53L1X (Pololu)

  Görevler:
    - Ölçüm (bu dosya, çekirdek 1): IMU ~100 Hz, ToF + ultrasonik 10 Hz, 1 Hz telemetri (SPEC §3.1),
      30 sn durum paketi (§3.2), oturum başı/sonu olayı (§3.3), GNSS NMEA
    - Haberleşme (comms.h, çekirdek 0): 4G, NTP saati, MQTT gönderimi, SD tampon, komutlar, NTRIP
  Serial (115200): 'c' + Enter = montaj yüksekliği kalibrasyonu (makine beton zeminde dururken)
*/
#include <ArduinoJson.h>
#include "config.h"
#include "sensors.h"
#include "gnss.h"
#include "buffer.h"
#include "comms.h"

Sensors sensors;
Gnss gnss;
SdBuffer sdbuf;
Comms comms;

enum MachineState { ST_IDLE, ST_MOWING, ST_TRANSPORT };
MachineState state = ST_IDLE;
bool sessionOpen = false;
uint32_t lastMowingMs = 0, seq = 0;
uint32_t tImu = 0, tFast = 0, tSec = 0, tTelemetry = 0, tStatus = 0, tGga = 0;

const char* stateName(MachineState s) { return s == ST_MOWING ? "mowing" : s == ST_TRANSPORT ? "transport" : "idle"; }
void led(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(PIN_LED_RGB, r, g, b); }

// Zaman damgası: önce GNSS (UTC), yoksa modemden NTP. İkisi de yoksa 0 → sunucuya gönderilmez.
uint32_t nowUnix() {
  if (gnss.hasTime()) {
    uint32_t t = gnss.unixTime();
    if (time(nullptr) < 1735689600) Comms::setSystemTime(t);   // TLS için ESP32 saati (NTP'den önce GPS gelirse)
    return t;
  }
  return comms.unixNow();
}

void sendEvent(const char* type, const char* msg) {
  uint32_t ts = nowUnix();
  if (!ts) { Serial.printf("Olay (saat yok, gonderilmedi): %s\n", type); return; }
  JsonDocument d; d["v"] = 1; d["ts"] = ts; d["type"] = type; d["msg"] = msg;
  String p; serializeJson(d, p);
  comms.send(MSG_EVENT, p);
  Serial.printf("Olay: %s %s\n", type, msg);
}

// Durum: titreşim RMS + GNSS hızı. Oturum kuralı SPEC §7 ile aynı (sunucu da kendi hesaplar).
void updateState() {
  float v = sensors.vib(), spd = gnss.speedMs();
  MachineState next = spd > TRANSPORT_SPEED_MS ? ST_TRANSPORT : (v > VIB_MOWING_RMS ? ST_MOWING : ST_IDLE);
  if (next == ST_MOWING) {
    lastMowingMs = millis();
    if (!sessionOpen) { sessionOpen = true; sendEvent("session_start", "vib"); }
  }
  state = next;
  if (sessionOpen && millis() - lastMowingMs > SESSION_IDLE_END_MS) { sessionOpen = false; sendEvent("session_end", "idle_timeout"); }
}

// Telemetri paketi (SPEC §3.1). Konum yalnız GNSS fix varken eklenir; ölçüm yoksa −1.
String buildTelemetry(uint32_t ts) {
  JsonDocument d;
  d["v"] = 1;
  if (ts) d["ts"] = ts;
  if (gnss.hasFix()) {
    d["fix"] = gnss.fixQuality();
    d["lat"] = serialized(String(gnss.lat(), 7));
    d["lon"] = serialized(String(gnss.lon(), 7));
    d["hacc"] = serialized(String(gnss.hacc(), 3));
    d["spd"] = serialized(String(gnss.speedMs(), 2));
    d["hdg"] = serialized(String(gnss.heading(), 1));
  } else {
    d["fix"] = 0;
  }
  d["h_pre"] = sensors.grassFrontTof();
  d["h_post"] = sensors.grassRearTof();
  d["us_pre"] = sensors.grassUs();          // tek ultrasonik (ön); us_post yok
  if (sensors.vib() >= 0) d["vib"] = serialized(String(sensors.vib(), 2));
  d["state"] = stateName(state);
  if (!isnan(sensors.tempC())) { d["temp"] = serialized(String(sensors.tempC(), 1)); d["hum"] = serialized(String(sensors.humPct(), 0)); }
#if HAS_ADS1115
  JsonArray soil = d["soil"].to<JsonArray>(); soil.add(sensors.soilPct(0)); soil.add(sensors.soilPct(1));
#endif
  if (sensors.battery() > 0) d["bat"] = serialized(String(sensors.battery(), 2));
  d["seq"] = seq++;
  String p; serializeJson(d, p);
  return p;
}

String buildStatus(uint32_t ts) {
  JsonDocument s;
  s["v"] = 1; s["ts"] = ts;
  if (sensors.battery() > 0) s["bat"] = serialized(String(sensors.battery(), 2));
  s["rssi"] = comms.rssiDbm(); s["fw"] = FW_VERSION;
  s["sd_free_mb"] = sdbuf.freeMb(); s["ntrip"] = comms.ntripConnected(); s["sats"] = gnss.sats();
  s["cal"] = sensors.isCalibrated();        // montaj yüksekliği kalibre mi (değilse çim boyu varsayımla)
  String p; serializeJson(s, p);
  return p;
}

void calibrate() {
  bool ok = sensors.calibrate();
  sendEvent(ok ? "calibrated" : "error", ok ? "mount_height" : "calibration_failed_no_reading");
}

void setup() {
  Serial.begin(115200);
  delay(3000);                              // Serial Monitor açılsın (setup çıktısı kaybolmasın)
  led(40, 40, 0);
  Serial.printf("\n=== GRIN Takip %s / fw %s ===\n", DEVICE_ID, FW_VERSION);
  sensors.begin();
  gnss.begin();                             // I2C 0x42 (Wire sensors.begin'de açıldı)
  sdbuf.begin();
  comms.begin(sdbuf);
}

void loop() {
  uint32_t now = millis();
  // Döngü adımı 300 ms'yi aşarsa yaz (2026-11-21: gnss.poll ~6 sn'de bir ~3,1-3,3 sn takılıyor — açık konu)
  #define OLC(ad, kod) { uint32_t _t = millis(); kod; uint32_t _d = millis() - _t; if (_d > 300) Serial.printf("[olcum] %s: %lu ms\n", ad, (unsigned long)_d); }
  if (now - tImu >= IMU_PERIOD_MS) { tImu = now; OLC("imu", sensors.pollImu()); }
  if (now - tFast >= SENSOR_PERIOD_MS) { tFast = now; OLC("tof+ultra", sensors.pollFast()); }
  OLC("gnss", gnss.poll());

  if (now - tSec >= 1000) { tSec = now; OLC("tick1s", sensors.tick1s()); updateState(); }

  if (now - tTelemetry >= comms.telemetryPeriodMs()) {
    tTelemetry = now;
    uint32_t ts = nowUnix();
    String p = buildTelemetry(ts);
    if (ts) comms.send(MSG_TELEMETRY, p);   // saat yokken sunucuya gitmez (ingest ts ister)
#if USB_JSON_OUTPUT
    Serial.println(p);                      // kopru/kopru.py bu satırı okur
#endif
    if (comms.online()) led(0, state == ST_MOWING ? 80 : 20, 0);   // yeşil: sunucuya bağlı
    else if (comms.networkUp()) led(0, 0, 40);                      // mavi: 4G var, MQTT yok
    else led(40, 20, 0);                                            // turuncu: 4G yok
  }

  if (now - tStatus >= STATUS_PERIOD_MS) {
    tStatus = now;
    uint32_t ts = nowUnix();
    if (ts) comms.send(MSG_STATUS, buildStatus(ts));
    Serial.printf("[durum] 4G:%s MQTT:%s rssi:%d saat:%s cal:%s mesafe on/arka/ultra: %d/%d/%d mm | GNSS:%s fix:%d uydu:%d hacc:%.2f m\n",
                  comms.networkUp() ? "OK" : "yok", comms.online() ? "OK" : "yok", comms.rssiDbm(),
                  ts ? "OK" : "yok", sensors.isCalibrated() ? "evet" : "VARSAYIM",
                  sensors.distFrontTof(), sensors.distRearTof(), sensors.distUs(),
                  gnss.ok ? "OK" : "YOK", gnss.fixQuality(), gnss.sats(), gnss.hacc());
    Serial.printf("[gonderim] basarili:%lu basarisiz:%lu ort:%lu ms en_uzun:%lu ms SD'ye:%lu kuyruk_dolu:%lu modem_reset:%lu\n",
                  (unsigned long)comms.pubOk, (unsigned long)comms.pubFail,
                  (unsigned long)(comms.pubOk ? comms.pubMsSum / comms.pubOk : 0), (unsigned long)comms.pubMsMax,
                  (unsigned long)comms.toSd, (unsigned long)comms.queueFull, (unsigned long)comms.modemResets);
  }

#if NTRIP_ENABLED
  if (now - tGga >= GGA_UPLOAD_PERIOD_MS && gnss.hasFix()) { tGga = now; comms.setGga(gnss.lastGga()); }
#endif

  if (comms.takeCalibrateRequest()) calibrate();
  while (Serial.available()) { char c = Serial.read(); if (c == 'c' || c == 'C') calibrate(); }
}
