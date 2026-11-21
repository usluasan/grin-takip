// Sensör katmanı — masa testinde doğrulanan kod (arduino/12_hepsi, 13_kopru) temel alındı.
// I2C (IO15/16, 100 kHz): VL53L1X ön 0x2A + arka 0x29, MPU6050 klon 0x68 (ham register),
// BME280 0x76, MAX17048 0x36. A02YYUW ultrasonik IO39 (yazılım seri, 9600).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_BME280.h>
#include <VL53L1X.h>
#include <SoftwareSerial.h>   // EspSoftwareSerial — donanım UART'ları: 0=USB konsol, 1=modem, 2=GNSS
#include "config.h"
#if HAS_ADS1115
#include <Adafruit_ADS1X15.h>
#endif

class Sensors {
 public:
  bool tofFrontOk = false, tofRearOk = false, mpuOk = false, bmeOk = false, usOk = false, adsOk = false;

  void begin() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(100000);
    loadMounts();

    // ToF: önce ARKA'yı kapat, ÖN'ü 0x2A'ya taşı, sonra ARKA'yı aç (0x29 kalır)
    pinMode(PIN_TOF_REAR_XSHUT, OUTPUT); digitalWrite(PIN_TOF_REAR_XSHUT, LOW); delay(10);
    if (present(ADDR_TOF_FRONT)) {        // reset sonrası ön sensör 0x2A'da kalmışsa 0x29'a geri al
      Wire.beginTransmission(ADDR_TOF_FRONT); Wire.write(0x00); Wire.write(0x01); Wire.write(ADDR_TOF_REAR);
      Wire.endTransmission(); delay(10);
    }
    tofFrontOk = tofBegin(tofFront); if (tofFrontOk) tofFront.setAddress(ADDR_TOF_FRONT);
    pinMode(PIN_TOF_REAR_XSHUT, INPUT); delay(10);   // kart kendi direnciyle açar (HIGH sürülmez)
    tofRearOk = tofBegin(tofRear);

    mpuInit();
    bmeOk = bme.begin(ADDR_BME280) || bme.begin(0x77);
    us.begin(9600, SWSERIAL_8N1, PIN_US_RX, -1);
#if HAS_ADS1115
    adsOk = ads.begin(0x48); if (adsOk) ads.setGain(GAIN_ONE);
#endif
    Serial.printf("Sensorler: tofOn=%d tofArka=%d mpu=%d bme=%d ads=%d | montaj on=%d arka=%d ultra=%d mm (%s)\n",
                  tofFrontOk, tofRearOk, mpuOk, bmeOk, adsOk, mountFront, mountRear, mountUs,
                  calibrated ? "kalibre" : "VARSAYIM");
  }

  // ~100 Hz: titreşim (|a| − g)² topla
  void pollImu() {
    float a;
    if (mpuOk && mpuRead(a)) { float d = a - 9.81f; vibSum += d * d; vibN++; }
  }
  // 10 Hz: ToF + ultrasonik medyan pencereleri
  void pollFast() {
    if (tofFrontOk && tofFront.dataReady()) pushMed(tofF, tofValue(tofFront));
    if (tofRearOk && tofRear.dataReady())   pushMed(tofR, tofValue(tofRear));
    int u = readUs(); if (u > 0) { pushMed(usW, u); usOk = true; }
  }
  // 1 Hz: titreşim penceresini kapat, yavaş sensörleri oku
  void tick1s() {
    vibRms = vibN ? sqrtf(vibSum / vibN) : -1; vibSum = 0; vibN = 0;
    if (bmeOk) { temp = bme.readTemperature(); hum = bme.readHumidity(); }
    batV = readMax17048();
#if HAS_ADS1115
    if (adsOk) { soilV[0] = ads.computeVolts(ads.readADC_SingleEnded(0)); soilV[1] = ads.computeVolts(ads.readADC_SingleEnded(1)); }
#endif
    if (++slow % 10 == 0) {              // 10 sn'de bir: sonradan takılan sensörü yakala (12_hepsi gibi)
      if (!bmeOk) bmeOk = bme.begin(ADDR_BME280) || bme.begin(0x77);
      if (!mpuOk) mpuInit();
    }
  }

  // Beton zeminde: şu anki mesafeler montaj yüksekliği olur, NVS'ye yazılır
  bool calibrate() {
    int f = median(tofF), r = median(tofR), u = median(usW);
    if (f <= 0 && r <= 0 && u <= 0) return false;
    if (f > 0) mountFront = f;
    if (r > 0) mountRear = r;
    if (u > 0) mountUs = u;
    calibrated = true;
    Preferences p; p.begin("grin", false);
    p.putInt("mf", mountFront); p.putInt("mr", mountRear); p.putInt("mu", mountUs); p.putBool("cal", true);
    p.end();
    Serial.printf("Kalibrasyon kaydedildi: on=%d arka=%d ultra=%d mm\n", mountFront, mountRear, mountUs);
    return true;
  }

  // Çim boyu (mm) = montaj − mesafe; −1 = ölçüm yok (SPEC §3.1)
  int grassFrontTof() { return grass(mountFront, median(tofF)); }
  int grassRearTof()  { return grass(mountRear,  median(tofR)); }
  int grassUs()       { return grass(mountUs,    median(usW)); }
  int distFrontTof()  { return median(tofF); }
  int distRearTof()   { return median(tofR); }
  int distUs()        { return median(usW); }
  float vib()  { return vibRms; }
  float tempC() { return temp; }
  float humPct() { return hum; }
  float battery() { return batV; }
  bool isCalibrated() { return calibrated; }
  int soilPct(int i) {
    float v = soilV[i]; if (!adsOk || v <= 0) return -1;
    return (int)constrain((SOIL_DRY_V - v) / (SOIL_DRY_V - SOIL_WET_V) * 100.0f, 0, 100);
  }

 private:
  VL53L1X tofFront, tofRear;
  Adafruit_BME280 bme;
  EspSoftwareSerial::UART us;
#if HAS_ADS1115
  Adafruit_ADS1115 ads;
#endif
  int mountFront = DEFAULT_MOUNT_HEIGHT_MM, mountRear = DEFAULT_MOUNT_HEIGHT_MM, mountUs = DEFAULT_MOUNT_HEIGHT_MM;
  bool calibrated = false;
  float vibSum = 0, vibRms = -1, temp = NAN, hum = NAN, batV = -1, soilV[2] = {0, 0};
  uint32_t vibN = 0, slow = 0;

  struct Win { int v[5] = {-1, -1, -1, -1, -1}; uint8_t i = 0; };
  Win tofF, tofR, usW;

  void loadMounts() {
    Preferences p; p.begin("grin", true);
    calibrated = p.getBool("cal", false);
    mountFront = p.getInt("mf", DEFAULT_MOUNT_HEIGHT_MM);
    mountRear  = p.getInt("mr", DEFAULT_MOUNT_HEIGHT_MM);
    mountUs    = p.getInt("mu", DEFAULT_MOUNT_HEIGHT_MM);
    p.end();
  }
  static bool present(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }
  static bool tofBegin(VL53L1X& s) {
    s.setTimeout(500); if (!s.init()) return false;
    s.setDistanceMode(VL53L1X::Short); s.setMeasurementTimingBudget(50000); s.startContinuous(50);
    return true;
  }
  static int tofValue(VL53L1X& s) {
    int d = s.read(false);
    if (s.timeoutOccurred() || s.ranging_data.range_status != VL53L1X::RangeValid) return -1;
    return d;
  }
  // MPU6050 klon: Adafruit kütüphanesi reddediyor → ham register (0x6B=0 uyandır, 0x1C=0x10 ±8g, 0x1A=2 filtre)
  void mpuInit() {
    mpuOk = present(ADDR_MPU6050);
    if (mpuOk) { mpuWrite(0x6B, 0x00); mpuWrite(0x1C, 0x10); mpuWrite(0x1A, 0x02); }
  }
  static void mpuWrite(uint8_t r, uint8_t v) { Wire.beginTransmission(ADDR_MPU6050); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
  static bool mpuRead(float& a) {
    Wire.beginTransmission(ADDR_MPU6050); Wire.write(0x3B);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom((uint8_t)ADDR_MPU6050, (uint8_t)6) != 6) return false;
    int16_t x = Wire.read() << 8 | Wire.read(), y = Wire.read() << 8 | Wire.read(), z = Wire.read() << 8 | Wire.read();
    a = sqrtf((float)x * x + (float)y * y + (float)z * z) / 4096.0f * 9.81f;   // 4096 LSB/g
    return true;
  }
  // MAX17048: VCELL reg 0x02, 78.125 µV/LSB
  static float readMax17048() {
    Wire.beginTransmission(ADDR_MAX17048); Wire.write(0x02);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom((uint8_t)ADDR_MAX17048, (uint8_t)2) != 2) return -1;
    uint16_t v = Wire.read() << 8 | Wire.read(); return v * 78.125e-6f;
  }
  // A02YYUW paketi: 0xFF, yüksek, düşük, toplam
  int readUs() {
    static uint8_t b[4]; static int n = 0; int last = -1;
    while (us.available()) {
      uint8_t c = us.read();
      if (n == 0 && c != 0xFF) continue;
      b[n++] = c;
      if (n == 4) { n = 0; if (((b[0] + b[1] + b[2]) & 0xFF) == b[3]) last = b[1] * 256 + b[2]; }
    }
    return last;
  }
  static void pushMed(Win& w, int d) { w.v[w.i] = d; w.i = (w.i + 1) % 5; }
  static int median(Win& w) {
    int a[5], n = 0;
    for (int x : w.v) if (x > 0) a[n++] = x;
    if (n == 0) return -1;
    for (int i = 1; i < n; i++) { int k = a[i], j = i - 1; while (j >= 0 && a[j] > k) { a[j + 1] = a[j]; j--; } a[j + 1] = k; }
    return a[n / 2];
  }
  static int grass(int mount, int dist) { return dist > 0 ? constrain(mount - dist, 0, GRASS_MAX_MM) : -1; }
};
