# GRIN Takip — Sürümler

Sürüm geçmişi: hangi sürümde ne var, test durumu ne ve o sürüme nasıl dönülür.
Yeni sürüm EN ALTA eklenir. Güncel sürüm ayrıca `SURUM` dosyasında tek satır olarak durur.

## Sürüm numarası nasıl okunur

`vMAJOR.MINOR.PATCH Kodad` — örnek: `v0.1.0 Borlaug`

| Basamak | Ne zaman artar | Kodad |
|---|---|---|
| PATCH (v0.1.**1**) | Hata düzeltme, küçük düzeltme, belge | Aynı kalır |
| MINOR (v0.**2**.0) | Yeni özellik, yeni sensör, yeni ekran | Yeni ad |
| MAJOR (v**1**.0.0) | Veri yapısı / paket sözleşmesi değişimi, geriye uyumsuz değişiklik | Yeni ad |

Kodadlar botanikçi ve ziraatçıların soyadlarıdır; kullanılmış ad tekrar kullanılmaz.
Kullanılanlar: Borlaug (Norman Borlaug, ziraatçı) · Davis (Peter H. Davis, *Flora of Turkey* botanikçisi) · Tournefort (Joseph Pitton de Tournefort, Anadolu'yu gezen botanikçi).

## Bir şeyi bulmak ve geri dönmek

Tüm komutlar `~/Projects/grin-takip` klasöründe çalıştırılır.

| Amaç | Komut |
|---|---|
| Sürümleri listele | `git tag -n1` |
| Commit geçmişini kısa gör | `git log --oneline` |
| Bir kaydın (ör. G012) commit'ini bul | `git log --grep=G012` |
| Bir commit'te ne değişti | `git show <commit>` |
| İki sürüm arasında ne değişti | `git diff v0.1.0 v0.2.0 --stat` |
| Eski sürüme sadece bakmak | `git switch --detach v0.1.0` (geri gelmek için: `git switch main`) |
| Tek bir commit'i geri almak (geçmişi silmeden) | `git revert <commit>` |

Geri alma her zaman `git revert` ile yapılır; `git reset --hard` ve zorla push kullanılmaz.
Veritabanı verisi ve SD kart ölçümleri git'te olmadığı için sürüm değiştirmek veriyi geri almaz.

---

## v0.1.0 Borlaug — 13 Ekim 2026

İlk sürüm: claude.ai "arteverte" projesinden devralınan kodun repoya alınması + çalışma kuralları. Kod değişikliği yok.

**İçerik** (kayıtlar: G001–G003, `git log --grep=G00`)
- Devralınan içerik: `SPEC.md`, `arduino/01..13`, `firmware/`, `kopru/`, `backend/`, `web/`, `docker-compose.yml`.
- `CLAUDE.md` (kalıcı kurallar), değişiklik günlükleri, sürüm düzeni, `.gitignore`.
- `README.md` "nasıl çalıştırılır" odaklı yeniden yazıldı (USB köprüsü ile masa testi akışı).

**Test durumu** (Mac, Apple Silicon, 2026-10-13)

| Parça | Sonuç |
|---|---|
| `web/` — `npm ci && npm run build` (Node 22) | ✅ build alındı (tsc hatasız, 98 modül) |
| `arduino/01..13` — arduino-cli 1.5.1, esp32 core 3.3.12, FQBN `esp32:esp32:esp32s3:CDCOnBoot=cdc` | ✅ 13/13 derlendi |
| `arduino/12_hepsi` | masa testi yapıldı (2026-10-12, devir notuna göre; bu oturumda karta yüklenmedi) |
| `arduino/13_kopru`, `kopru/kopru.py` | derlendi / karta yüklenmedi, köprü çalıştırılmadı |
| `firmware/grin_module` | ❌ derlenmiyor: `TinyGsmClient.h` yok (kütüphaneler kurulu değil) |
| `firmware/sensor_test` | ❌ derlenmiyor: `Adafruit_ADS1X15.h` yok |
| `backend/` — pytest | ❌ çalıştırılamadı: Mac'te yalnız Python 3.9.6 var, kod 3.10+ istiyor (`float \| None`); 15 test toplanamadı |
| Docker yığını (`docker compose up`) | test edilmedi (Docker Desktop kurulu değil) |
| Sahada | hiçbir şey test edilmedi |

---

## v0.1.1 Borlaug — 14 Ekim 2026

PATCH: 4G modem masa testinde doğrulandı + kart ayarı düzeltmesi. Kayıtlar: G004–G006.

**İçerik**
- G004 (HW): A7670E modem ESP RX=IO17 / TX=IO18, 115200 baud; Türk Telekom hattı açık, APN "internet" çalışıyor. Firmware ayarındaki ters modem pinleri düzeltildi.
- G005 (FIX): USB CDC On Boot = **Disabled**; arduino-cli FQBN `esp32:esp32:esp32s3` (v0.1.0'daki `CDCOnBoot=cdc` yanlıştı).

**Test durumu** (2026-10-14)

| Parça | Sonuç |
|---|---|
| `arduino/09_modem_test` — FQBN `esp32:esp32:esp32s3` | ✅ derlendi, karta yüklendi, **masa testi yapıldı** |
| Modem | ✅ ATI A7670E-FASE · SIM READY · LTE kayıtlı (28603) · CSQ 22 · IP alındı |
| İnternet | ✅ modem üzerinden HTTP GET http://example.com → 200 (577 bayt) |
| Aynı sketch `CDCOnBoot=cdc` ile | ❌ seri çıktı bozuk (ayar düzeltmesinin kanıtı) |
| Karttan MQTT | test edilmedi (sunucu yok, #1/#6) |
| `firmware/grin_module` | değişmedi: hâlâ derlenmiyor (#8); pin değişikliği derlenmedi |
| backend pytest | hâlâ çalıştırılamadı (#12) |

---

## v0.1.2 Borlaug — 14 Ekim 2026

PATCH: Docker yığını ilk kez çalıştı, kart → web uçtan uca masa testi. Kayıtlar: G007–G010.

**İçerik**
- G007 (FIX backend): Mosquitto parola dosyası mosquitto kullanıcısına (1883:1883) ait yazılıyor — önceden broker hiç açılmıyordu.
- G008 (FIX web): nginx api adresini Docker DNS'inden yeniden çözüyor — önceden api yeniden başlayınca web 502 alıp demo verisine düşüyordu.
- G009 (DOC): README / DEVIR-NOTU / CLAUDE.md test sonuçları ve komutlar.

**Test durumu** (Mac, Docker Desktop 29.8.2, 2026-10-14)

| Parça | Sonuç |
|---|---|
| `docker compose up -d --build` | ✅ 5 konteyner ayakta (db, mqtt, api, ingest, web); `init.sql` ilk kez çalıştı |
| backend pytest (Docker, Python 3.12) | ✅ 15/15 |
| `arduino/13_kopru` | ✅ karta yüklendi; 5 I2C cihazı + SD OK |
| `kopru/kopru.py` | ✅ ~150 paket gönderildi; veritabanına yazıldı (fix=1, hacc=5) |
| Web (gerçek API) | ✅ giriş, genel bakış, canlı harita (GRIN-01 "Duruyor"), `/machines/live`, `/ws/live` canlı telemetri |
| Oturum açma/kapama, alan ve karbon hesabı | test edilmedi (biçme durumu ve RTK gerekiyor) |
| Karttan doğrudan MQTT (4G) | test edilmedi (sunucu dışarıdan erişilebilir değil) |
| Sunucu kurulumu | test edilmedi |

---

## v0.1.3 Borlaug — 15 Ekim 2026

PATCH: oturum kapatma hatası düzeltildi (G011). Kayıtlar: G011–G012.

**Test durumu** (Mac, Docker, masa testi)

| Parça | Sonuç |
|---|---|
| Biçme algılama (kart sallandı, titreşim RMS 8,6) | ✅ `state=mowing`, oturum #1 açıldı |
| Oturumun 10 dk sonra kendiliğinden kapanması | ❌ önce kapanmadı (AmbiguousParameter) → düzeltmeden sonra ✅ kapandı, `ended_at` = son biçme zamanı |
| Sabit test konumu (fix=1, hacc=5) alan hesabına girmedi | ✅ 213 nokta, 0 iyi, alan 0 m², fix_ratio 0, CO₂e 0 |
| Saha ekleme API'si (poligonlu / poligonsuz) | ✅ (test kayıtları silindi) |
| backend pytest (Docker, Python 3.12) | ✅ 15/15 |
| Gerçek RTK ile alan hesabı | test edilmedi (ZED-F9P siparişte) |

---

## v0.2.0 Davis — 20 Ekim 2026

MINOR: sunucuya kurulum hazırlığı — web alt yolda (`/grin/`) çalışıyor, MQTT 443 üzerinden (WebSocket), üretim dosyaları. Kayıtlar: G013–G017.

**İçerik**
- G013 (FEAT backend): `calibrated` olayı ve durum paketinde `cal` alanı (fw 0.4.0 sözleşmesi).
- G014 (FIX backend): konumsuz telemetri paketi veritabanına yazılamıyordu (tüm grup kayboluyordu).
- G015 (FEAT web): alt yol desteği (`VITE_BASE`).
- G016 (INFRA deploy): `deploy/` (üretim compose, NPM bloğu, şifre betiği), MQTT over WebSocket, sabit paket sürümleri.
- Not: G013 commit'ine eski `firmware/grin_module/cellular.h` silinmesi yanlışlıkla girdi; firmware fw 0.4.0 bu sürümde YOK (derlendi, karta yüklenmedi).

**Test durumu** (Mac, Docker, 2026-10-20)

| Parça | Sonuç |
|---|---|
| backend pytest (Python 3.12) | ✅ 15/15 |
| Üretim yığını (`deploy/compose.yaml`) | ✅ Mac'te ayağa kalktı, sağlık kontrolleri geçti |
| NPM taklidi (kök 503 + GRIN + Finale blokları) | ✅ `nginx -t`; `/grin` → 308 göreli; `/grin/` 200; API; derin link; Finale yokken yalnız `/finale/` 502 |
| Tarayıcı `/grin/` | ✅ giriş, canlı harita, menü bağlantıları `/grin/...` |
| MQTT over WebSocket `/grin/mqtt` | ✅ test cihazı bağlandı, konumlu + konumsuz paket DB'de |
| Yerel kök kurulum (localhost:8080) | ✅ web, API, derin link, `/mqtt` 101 |
| Sunucu (apps.finale.com.tr) | test edilmedi — SSH anahtarı bekleniyor |
| Firmware'den WSS bağlantı | yazılmadı |


---

## v0.2.1 Davis — 20 Ekim 2026

PATCH: yeni cihaz ekleme otomatik (G018). MQTT konteyneri `backend/mosquitto/baslat.sh` ile açılır, parola dosyası değişince broker'a HUP gönderir.

| Parça | Sonuç |
|---|---|
| Yeni makine → cihaz bağlantısı (elle HUP yok) | ✅ 6,5 sn'de bağlandı, paket DB'de (yerel) |
| Boş ortamla üretim yığını | ✅ pwfile hatası 0, MQTT yeniden başlama 0 |
| Sunucu (apps.finale.com.tr/grin/) | ✅ 2026-10-20 yayında: 5 konteyner sağlıklı; dışarıdan /grin/ 200, API 401, derin link, wss /grin/mqtt 101, MQTT/WSS 443 sahte kimliği reddediyor |
| Sunucu saati | ❌ 36 dk geri (NTP); düzeltme komutu Hasan'da |

---

## v0.3.0 Tournefort — 21 Kasım 2026

MINOR: modül ana yazılımı fw 0.4.0 — kart 4G üzerinden sunucuya (wss://apps.finale.com.tr/grin/mqtt, 443) veri gönderiyor. Kayıtlar: G021–G022.

**İçerik**
- fw 0.4.0: sensörler (12_hepsi yöntemi), GPS I2C 0x42 (SparkFun u-blox v3, UBX-PVT geri çağırma), 4G + NTP saati, iki görev (ölçüm / haberleşme), SD tampon (konum dosyalı), NVS montaj kalibrasyonu, `calibrate`/`interval`/`reboot` komutları.
- Bağlantı: modem düz TCP → ESP32 TLS (GovoroxSSLClient + ISRG X2/X1 kökleriyle sunucu doğrulaması) → WebSocket → MQTT.
- TinyGSM 0.12.0 proje içi yamalı kopya (4 yama, `firmware/grin_module/src/TinyGSM/GRIN-YAMA.md`) + init sonrası ATV1.
- Şifreler `secrets.h`'de (repoda yok); `secrets.example.h` örnek.

**Test durumu** (masa testi, 2026-11-21; kart USB'den beslenirken)

| Parça | Sonuç |
|---|---|
| Derleme (arduino-cli, esp32 3.3.12) | ✅ uyarısız (kendi dosyalarımız), program alanı %51 |
| Sensörler | ✅ ön ToF, ultrasonik, IMU, BME280, MAX17048 · ⚠️ arka ToF çoğu açılışta yok |
| GPS (I2C) | ✅ 20–27 uydu, hAcc 5–8 m (RTK yok) · ⚠️ ~6 sn'de bir ~3 sn takılma |
| 4G + NTP | ✅ CSQ 24–31, saat UTC doğru |
| Sunucuya WSS/TLS bağlantı | ✅ sertifika doğrulamalı; yayın ort. ~85 ms, başarısız 0 |
| Sunucuda veri | ✅ telemetri (konumlu) + durum paketleri; SD tamponu bağlantı gelince aktarıldı |
| Etkin telemetri hızı | ⚠️ ~0,6–0,8 paket/sn (GPS takılması yüzünden; hedef 1) |
| Pille çalışma / saha | test edilmedi |

---

## v0.3.1 Tournefort — 21 Kasım 2026

PATCH: kartın bağlantı kopmasından kendi kendine toparlanması (G023).

**Bulunan sorun:** USB çıkarılınca modem kısa süre elektriksiz kaldı ve TCP "elle çekme" modunu (AT+CIPRXGET=1) unuttu. TinyGSM bu ayarı yalnız 4G bağlantısını sıfırdan kurarken yaptığı için, modem zaten bağlıyken ayar hiç geri gelmedi; modem veriyi "+IPD" ile kendiliğinden bastı, TinyGSM okuyamadı, TLS el sıkışması hep zaman aşımına düştü (kart 4G'de ama sunucuya bağlanamıyor — mavi ışık).

**Düzeltmeler**
- 4G hazır olunca her seferinde NETCLOSE + AT+CIPRXGET=1.
- TLS el sıkışma süresi 120 → 30 sn.
- Art arda 3 başarısız bağlantıda modem yeniden başlatılır (AT+CRESET); `[gonderim]` satırında `modem_reset` sayacı.

**Test durumu** (masa testi, USB besleme)

| Parça | Sonuç |
|---|---|
| Açılışta bağlantı (modem ayarı silinmişken) | ✅ CIPRXGET=1 → MQTT OK |
| Sunucu tarafı kopma (grin-mqtt yeniden başlatıldı) | ✅ 1 yayın kayıp, kendiliğinden yeniden bağlandı |
| SD tamponu aktarımı | ✅ ~1000 bekleyen paket gönderildi |
| 3 başarısızlıkta modem sıfırlama | ✅ mekanik olarak çalıştı (o sırada asıl sorun alım modu idi) |
| Pille çalışma | test edilmedi (bir önceki denemede bu hata yüzünden bağlanamamıştı) |

