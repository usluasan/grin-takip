# GRIN Takip — Modül Yazılımı (firmware)

Kart: **Waveshare ESP32-S3-A7670E-4G**. Pinler ve adresler: `grin_module/config.h` (SPEC §8, DEVIR-NOTU §3 ile aynı).

## Klasörler

| Klasör | Ne | Durum |
|---|---|---|
| `grin_module/` | Ana program: sensörler + GPS (I2C) + 4G + MQTT over WSS 443 + NTP + SD tampon | fw 0.4.0 — ✅ **masa testi** 2026-11-21: 4G ile sunucuya veri gidiyor |
| `sensor_test/` | Eski sensör testi | derlenmiyor; yerini `arduino/12_hepsi` aldı (silinmesi sahibinin kararı) |

## Kurulum (bir kez)

1. Arduino IDE → Boards Manager → **esp32 by Espressif** 3.3.x.
2. Kart: **ESP32S3 Dev Module** · USB CDC On Boot: **Disabled** (Enabled ile çıktı bozuk gelir).
3. Library Manager'dan: `PubSubClient` 2.8, `ArduinoJson` 7.x, `GovoroxSSLClient` 1.4.0, `SparkFun u-blox GNSS v3` 3.1.15,
   `EspSoftwareSerial`, `Adafruit BME280 Library`, `Adafruit Unified Sensor`, `VL53L1X` (Pololu).
   TinyGSM KURULMAZ: `grin_module/src/TinyGSM` içinde yamalı 0.12.0 kopyası var (`GRIN-YAMA.md`).
   (Komut satırından: `arduino-cli lib install PubSubClient ArduinoJson GovoroxSSLClient "SparkFun u-blox GNSS v3" EspSoftwareSerial`)
4. Gizli ayar dosyasını oluştur ve doldur (repoya girmez):
   ```bash
   cd ~/Projects/grin-takip
   cp firmware/grin_module/secrets.example.h firmware/grin_module/secrets.h
   open -e firmware/grin_module/secrets.h
   ```
   `DEVICE_ID`, `DEVICE_TOKEN` (web → Müşteriler → Makine ekle), `MQTT_HOST` (internetten erişilebilir sunucu), NTRIP bilgileri.
   `MQTT_HOST` örnek değerinde kalırsa MQTT kapalı çalışır (4G + saat denenir, veri USB'den köprüyle gider).

Derle + yükle (komut satırı, kart takılı, Serial Monitor kapalı):
```bash
cd ~/Projects/grin-takip
"/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli" compile --fqbn esp32:esp32:esp32s3 -u -p /dev/cu.usbmodem5B910428841 firmware/grin_module
```

## UART dağılımı (ESP32-S3'te 3 donanım UART var)

| UART | Kullanım | Pin |
|---|---|---|
| 0 | USB konsol (`Serial`, CDC kapalı → kart üstü USB-seri çip) | — |
| 1 | Modem A7670E (ESP RX / TX, doğrulandı) | 17 / 18 |
| 2 | boş (GNSS I2C 0x42 üzerinde, Qwiic) | — |
| yazılım seri | A02YYUW ultrasonik (yalnız RX, 9600) | 39 |

## Çalışma mantığı

- **İki görev:** ölçüm (çekirdek 1) ve haberleşme (çekirdek 0, `comms.h`). Modem bağlanırken saniyeler süren bekleme ölçümü durdurmaz.
- IMU ~100 Hz (titreşim RMS, 1 sn pencere); ToF + ultrasonik 10 Hz, 5'li medyan; çim boyu = montaj yüksekliği − mesafe (−1 = ölçüm yok).
- Durum: titreşim RMS > `VIB_MOWING_RMS` (1,5 m/s², masa eşiği) → `mowing`; GNSS hızı > 2,2 m/s → `transport`; diğer `idle`. İlk `mowing` `session_start`, 10 dk `mowing` yoksa `session_end` olayı.
- **Zaman damgası:** GNSS saati varsa o; yoksa modem NTP ile alınan saat. İkisi de yoksa paket sunucuya gönderilmez (ingest `ts` ister).
- 1 Hz telemetri (SPEC §3.1), 30 sn durum (§3.2, `cal` alanı dahil). MQTT QoS 0 (PubSubClient sınırı); gönderilemeyen paket `/buffer.jsonl`'e yazılır, bağlantı gelince en fazla 10'ar paket, doğru konuya (telemetri/durum/olay) gönderilir.
- **Bağlantı zinciri:** modem (TinyGSM, düz TCP) → TLS (GovoroxSSLClient, ESP32 mbedTLS, `rootca.h` ISRG X2/X1 ile sunucu doğrulaması) → WebSocket (`wsclient.h`) → MQTT (PubSubClient). Modemin kendi TLS'i bu yazılım sürümünde çalışmıyor.
- Seri konsolda `[durum]` (4G/MQTT/GNSS) ve `[gonderim]` (başarılı/başarısız yayın, ort. süre, SD'ye düşen) satırları 30 sn'de bir. `[olcum]`: 300 ms'yi aşan döngü adımı.
- `MODEM_AT_DEBUG 1`: modem AT konuşması konsola (sorun giderme; IMEI görünebilir, sahada 0).
- `USB_JSON_OUTPUT 1` (masa testi): her telemetri satırı USB'ye de yazılır → `kopru/kopru.py` okuyabilir. Sahada 0.
- Komutlar (`grin/<id>/cmd`): `reboot`, `interval` (1–60 sn), `calibrate`; `ota` henüz yok.
- LED: turuncu = 4G yok · mavi = 4G var, MQTT yok · yeşil = sunucuya bağlı (biçerken parlak).
- NTRIP: `NTRIP_ENABLED 0` (RTK alıcısı ve TUSAGA aboneliği gelince açılacak; kodu derlendi, denenmedi).

## Sahada kalibrasyon

- **Montaj yüksekliği:** makine beton zeminde dururken Serial Monitor'e `c` + Enter (ya da MQTT `{"cmd":"calibrate"}`). Değerler NVS'ye kaydedilir, yeniden başlatmada kalır. Kalibrasyon yoksa `DEFAULT_MOUNT_HEIGHT_MM` (270 mm, **varsayım**) kullanılır ve durum paketinde `cal:false` gider.
- `VIB_MOWING_RMS`: motor kapalı/açık iken durum satırındaki titreşimin ortası alınacak (sahada).
- `SOIL_DRY_V` / `SOIL_WET_V`: ADS1115 gelince kuru havada ve suda ölçülecek.

## Bilinen eksikler

- GPS (I2C) okuması ~6 sn'de bir ~3 sn takılıyor → o anda telemetri/titreşim örneklemesi duruyor (etkin hız ~0,6–0,8 paket/sn). Çözüm adayı: ZED-F9P'yi UART'a almak (kablo değişikliği) ya da GNSS'i ayrı göreve almak.
- Arka VL53L1X çoğu açılışta görünmüyor (ters lehimli kablo biliniyor).
- OTA, TLS MQTT (8883), UBX-NAV-PVT ile gerçek hAcc, ADS1115 (siparişte).
- MQTT QoS 0: bağlantı yayın anında kopuk görünmüyorsa paket kaybolabilir (SD tampon yalnız yayın başarısız olursa devreye girer).
