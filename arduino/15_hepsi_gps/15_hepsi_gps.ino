// 15 - TOPLU TEST + GPS: 12_hepsi'deki tum sensorler + SparkFun GPS-RTK2 (ZED-F9P)
// I2C: SDA=IO15, SCL=IO16 (BME 0x76, MPU 0x68, ON lazer 0x2A, ARKA lazer 0x29, pil cipi 0x36, GPS 0x42)
// ARKA lazer XSHUT=IO7 | Ultrasonik TX(yesil)=IO39 | microSD: IO5/IO4/IO6
// Her saniye 1 satir ekrana + /olcum_gps.csv dosyasina yazar (eski /olcum.csv'ye dokunmaz).
// Kutuphane: "SparkFun u-blox GNSS v3"
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <VL53L1X.h>
#include <SD_MMC.h>
#include <SparkFun_u-blox_GNSS_v3.h>

Adafruit_BME280 bme; VL53L1X on, arka; SFE_UBLOX_GNSS gnss;
bool bmeOk, mpuOk, onOk, arkaOk, sdOk, gpsOk;
const uint8_t MPU = 0x68; const int XSHUT_ARKA = 7;
const char* DOSYA = "/olcum_gps.csv";
int ultraMm = -1;

// Son gelen GPS bilgisi (GPS her saniye kendisi gonderir)
uint8_t gFix = 0, gUydu = 0; double gEnlem = 0, gBoylam = 0; float gDog = -1; uint32_t gZaman = 0;

void mpuYaz(uint8_t r, uint8_t v) { Wire.beginTransmission(MPU); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
bool mpuOku(float &a) {
  Wire.beginTransmission(MPU); Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(MPU, (uint8_t)6) != 6) return false;
  int16_t x = Wire.read() << 8 | Wire.read(), y = Wire.read() << 8 | Wire.read(), z = Wire.read() << 8 | Wire.read();
  a = sqrt((float)x * x + (float)y * y + (float)z * z) / 4096.0 * 9.81; return true;
}
bool lazerBaslat(VL53L1X &s) {
  s.setTimeout(500); if (!s.init()) return false;
  s.setDistanceMode(VL53L1X::Short); s.setMeasurementTimingBudget(50000); s.startContinuous(50); return true;
}
void ultraOku() {                       // A02YYUW: 0xFF, H, L, toplam
  static uint8_t b[4]; static int n = 0;
  while (Serial1.available()) {
    uint8_t c = Serial1.read();
    if (n == 0 && c != 0xFF) continue;
    b[n++] = c;
    if (n == 4) { n = 0; if (((b[0] + b[1] + b[2]) & 0xFF) == b[3]) ultraMm = b[1] * 256 + b[2]; }
  }
}
bool gpsBaslat() {
  if (!gnss.begin(Wire, 0x42)) return false;
  gnss.setI2CTransactionSize(128);      // PVT paketini tek seferde oku (bozulmayi azaltir)
  gnss.setI2COutput(COM_TYPE_UBX);      // I2C'den sadece UBX
  gnss.setNavigationFrequency(1);       // 1 Hz
  gnss.setAutoPVT(true);                // GPS her saniye konumu kendisi gondersin
  return true;
}
void gpsOku() {                         // yeni konum geldiyse sakla (beklemez)
  if (gpsOk && gnss.getPVT()) {
    gFix = gnss.getFixType(); gUydu = gnss.getSIV();
    gEnlem = gnss.getLatitude() / 1e7; gBoylam = gnss.getLongitude() / 1e7;
    gDog = gnss.getHorizontalAccEst() / 1000.0; gZaman = millis();
  }
}
const char* fixAdi(uint8_t f) { return f == 3 ? "3D" : f == 2 ? "2D" : f == 4 ? "3D+DR" : "YOK"; }

void setup() {
  Serial.begin(115200); delay(3000);
  Serial.println("\n=== TOPLU TEST + GPS ===");
  Wire.begin(15, 16); Wire.setClock(100000);

  // Lazerler: once ARKA'yi kapat, ON'a yeni adres ver, sonra ARKA'yi ac
  pinMode(XSHUT_ARKA, OUTPUT); digitalWrite(XSHUT_ARKA, LOW); delay(10);
  Wire.beginTransmission(0x2A);                       // reset sonrasi ON 0x2A'da kalmissa 0x29'a al
  if (Wire.endTransmission() == 0) { Wire.beginTransmission(0x2A); Wire.write(0x00); Wire.write(0x01); Wire.write(0x29); Wire.endTransmission(); delay(10); }
  onOk = lazerBaslat(on); if (onOk) on.setAddress(0x2A);
  pinMode(XSHUT_ARKA, INPUT); delay(10);
  arkaOk = lazerBaslat(arka);

  bmeOk = bme.begin(0x76) || bme.begin(0x77);
  Wire.beginTransmission(MPU); mpuOk = (Wire.endTransmission() == 0);
  if (mpuOk) { mpuYaz(0x6B, 0x00); mpuYaz(0x1C, 0x10); mpuYaz(0x1A, 0x02); }

  gpsOk = gpsBaslat();

  Serial1.begin(9600, SERIAL_8N1, 39, 40);            // ultrasonik

  SD_MMC.setPins(5, 4, 6);
  sdOk = SD_MMC.begin("/sdcard", true);
  if (sdOk && !SD_MMC.exists(DOSYA)) {
    File f = SD_MMC.open(DOSYA, FILE_WRITE);
    f.println("zaman_s,sicaklik_C,nem_pct,titresim_rms,on_mm,arka_mm,ultra_mm,gps_fix,uydu,enlem,boylam,yatay_dogruluk_m"); f.close();
  }
  Serial.printf("BME280:%s MPU6050:%s ON lazer:%s ARKA lazer:%s microSD:%s GPS:%s\n",
    bmeOk?"OK":"YOK", mpuOk?"OK":"YOK", onOk?"OK":"YOK", arkaOk?"OK":"YOK", sdOk?"OK":"YOK", gpsOk?"OK":"YOK");
  Serial.println("zaman | sicaklik nem | titresim | ON  ARKA  ULTRA (mm) | GPS fix uydu  enlem  boylam  dogruluk(m)");
}

void loop() {
  float sum = 0, a; int n = 0; uint32_t t0 = millis();
  while (millis() - t0 < 1000) {                       // 1 sn boyunca titresim + ultrasonik + GPS topla
    if (mpuOk && mpuOku(a)) { float d = a - 9.81; sum += d * d; n++; }
    ultraOku(); gpsOku(); delay(10);
  }
  float rms = n ? sqrt(sum / n) : -1;
  float T = bmeOk ? bme.readTemperature() : NAN, H = bmeOk ? bme.readHumidity() : NAN;
  int onMm = onOk ? on.read() : -1, arkaMm = arkaOk ? arka.read() : -1;
  unsigned long s = millis() / 1000;
  bool gpsTaze = gpsOk && gZaman && (millis() - gZaman < 3000);   // son 3 sn'de konum geldi mi
  if (s % 10 == 0) {                                   // 10 sn'de bir: I2C taramasi + durum
    Serial.print("I2C'de bulunanlar:");
    for (uint8_t ad = 1; ad < 127; ad++) { Wire.beginTransmission(ad); if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", ad); }
    Serial.println("   (beklenen: 0x29 0x2A 0x36 0x42 0x68 0x76)");
    if (!bmeOk) bmeOk = bme.begin(0x76) || bme.begin(0x77);       // sonradan takilirsa yakala
    if (!mpuOk) { Wire.beginTransmission(MPU); mpuOk = (Wire.endTransmission() == 0); if (mpuOk) { mpuYaz(0x6B,0); mpuYaz(0x1C,0x10); mpuYaz(0x1A,2); } }
    if (!gpsOk) gpsOk = gpsBaslat();
    Serial.printf("BME280:%s MPU6050:%s ON:%s ARKA:%s SD:%s GPS:%s\n", bmeOk?"OK":"YOK", mpuOk?"OK":"YOK",
      onOk?"OK":"YOK", arkaOk?"OK":"YOK", sdOk?"OK":"YOK", !gpsOk ? "YOK" : gpsTaze ? "OK" : "VERI YOK");
  }

  if (gpsTaze)
    Serial.printf("%5lus | %4.1fC %3.0f%% | %4.2f %s | %4d %4d %4d | %-3s %2u %.7f %.7f %6.1f\n",
      s, T, H, rms, rms > 1.5 ? "BICIYOR" : "durgun ", onMm, arkaMm, ultraMm, fixAdi(gFix), gUydu, gEnlem, gBoylam, gDog);
  else
    Serial.printf("%5lus | %4.1fC %3.0f%% | %4.2f %s | %4d %4d %4d | GPS bekleniyor\n",
      s, T, H, rms, rms > 1.5 ? "BICIYOR" : "durgun ", onMm, arkaMm, ultraMm);

  if (sdOk) {
    File f = SD_MMC.open(DOSYA, FILE_APPEND);
    if (f) {
      if (gpsTaze) f.printf("%lu,%.1f,%.0f,%.2f,%d,%d,%d,%u,%u,%.7f,%.7f,%.2f\n", s, T, H, rms, onMm, arkaMm, ultraMm, gFix, gUydu, gEnlem, gBoylam, gDog);
      else         f.printf("%lu,%.1f,%.0f,%.2f,%d,%d,%d,0,0,,,\n", s, T, H, rms, onMm, arkaMm, ultraMm);
      f.close();
    }
  }
}
