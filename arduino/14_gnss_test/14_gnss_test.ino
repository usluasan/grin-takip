// 14 - GNSS TEST: SparkFun GPS-RTK2 (ZED-F9P) Qwiic ile I2C uzerinden
// Baglanti (Qwiic kablo): kirmizi=3V3, siyah=GND, mavi=SDA=IO15, sari=SCL=IO16
// Adres: 0x42 | Kutuphane: "SparkFun u-blox GNSS v3" (Library Manager'dan kur)
// Saniyede 1 satir: fix tipi, RTK durumu, uydu sayisi, konum, yukseklik, dogruluk.
// Not: Anten acik gokyuzu gormeli. Ilk fix soguk baslangicta 30 sn - birkac dk surebilir.
#include <Wire.h>
#include <SparkFun_u-blox_GNSS_v3.h>

SFE_UBLOX_GNSS gnss;

const char* fixAdi(uint8_t f) {
  switch (f) {
    case 0: return "FIX YOK";
    case 1: return "SADECE DR";
    case 2: return "2D";
    case 3: return "3D";
    case 4: return "GNSS+DR";
    case 5: return "ZAMAN";
    default: return "?";
  }
}
const char* rtkAdi(uint8_t r) {
  return r == 2 ? "RTK FIXED" : r == 1 ? "RTK FLOAT" : "RTK YOK";
}

void setup() {
  Serial.begin(115200); delay(3000);
  Serial.println("\n=== GNSS TEST (ZED-F9P, I2C 0x42) ===");
  Wire.begin(15, 16); Wire.setClock(100000);  // 100 kHz (12_hepsi ile ayni)

  while (!gnss.begin(Wire, 0x42)) {
    Serial.println("ZED-F9P bulunamadi! Qwiic kablosu, 3V3/GND ve SDA=IO15/SCL=IO16'yi kontrol et. 2 sn sonra tekrar...");
    delay(2000);
  }
  Serial.println("ZED-F9P bulundu.");
  gnss.setI2CTransactionSize(128);    // ESP32 Wire tamponu 128: PVT tek seferde okunsun
  gnss.enableDebugging(Serial, true);  // TEŞHIS: sadece kritik hatalari yaz

  bool a = gnss.setI2COutput(COM_TYPE_UBX);  // I2C'den sadece UBX (NMEA kapali)
  bool b = gnss.setNavigationFrequency(1);   // 1 Hz
  bool c = gnss.setAutoPVT(true);            // GPS her saniye PVT'yi kendisi gondersin
  Serial.printf("Ayarlar: UBX=%s 1Hz=%s autoPVT=%s\n", a?"OK":"HATA", b?"OK":"HATA", c?"OK":"HATA");

  Serial.println("fix | rtk | uydu | enlem | boylam | yuk(m) | yatayDog(m) | dikeyDog(m) | pDOP");
}

void loop() {
  static uint32_t sonVeri = millis();
  if (!gnss.getPVT()) {             // yeni PVT gelmediyse kisa bekle
    if (millis() - sonVeri > 5000) { Serial.println("5 sn'dir PVT gelmedi..."); sonVeri = millis(); }
    delay(50);
    return;
  }
  sonVeri = millis();

  uint8_t fix  = gnss.getFixType();
  uint8_t rtk  = gnss.getCarrierSolutionType();
  uint8_t siv  = gnss.getSIV();
  double  lat  = gnss.getLatitude()  / 1e7;
  double  lon  = gnss.getLongitude() / 1e7;
  float   alt  = gnss.getAltitudeMSL() / 1000.0;
  float   hAcc = gnss.getHorizontalAccEst() / 1000.0;
  float   vAcc = gnss.getVerticalAccEst() / 1000.0;
  float   pdop = gnss.getPDOP() / 100.0;

  Serial.printf("%-9s | %-9s | %2u | %.7f | %.7f | %7.2f | %6.3f | %6.3f | %.2f\n",
                fixAdi(fix), rtkAdi(rtk), siv, lat, lon, alt, hAcc, vAcc, pdop);
}
