# TinyGSM 0.12.0 — GRIN için proje içi kopya

Kaynak: Arduino Library Manager "TinyGSM" 0.12.0 (Volodymyr Shymanskyy), `src/` klasörü olduğu gibi + LICENSE (LGPL-3.0).
Neden kopya: kurulu kütüphaneyi elle değiştirmek güncellemede kaybolur; sketch `src/` altındaki kopya her bilgisayarda aynı derlenir.

Yamalar (yalnız bunlar):
1. `TinyGsmClientA7672x.h` modemConnect(): `AT+CTCPKA` ERROR dönerse bağlantı iptal edilmiyor
   (A7670E-FASE, yazılım A7670M7_V1.11.1 SSL yolunda bu komutu tanımıyor — 2026-11-21 masa testi).
2. `TinyGsmClientA7672x.h` modemConnect() düz TCP: `AT+NETOPEN` "Network is already opened" + ERROR dönerse
   bağlantı iptal edilmiyor; asıl kontrol hemen ardından gelen `AT+NETOPEN?`.
3. `TinyGsmClientA7672x.h` modemSend() düz TCP: gönderim onayı `+CIPSEND: mux,istenen,gönderilen` okunuyor
   (orijinal kod yalnız SSL'e ait `+CCHSEND: 0,0` bekliyordu → 10 sn sonra 0 dönüyordu).
4. `TinyGsmClientA7672x.h` modemGetConnected() düz TCP: `+CIPACK` cevabı ve `OK` okunduktan sonraki fazladan
   `waitResponse()` kaldırıldı (her çağrıda 1 sn boşa bekliyordu; TLS üstünde yayın başına ~3,4 sn).

Kod içinde düzeltilenler (kütüphaneye dokunmadan, `comms.h`):
- init sonrası `ATV1` (kütüphane TINY_GSM_DEBUG yokken `ATV0` gönderiyor → cevap "0" olur, okuyucu "OK" bekler).
