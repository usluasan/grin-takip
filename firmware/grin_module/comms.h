// Haberleşme katmanı: A7670E modem (TinyGSM A7672X), MQTT (PubSubClient), NTP saati, NTRIP, komutlar.
// Ayrı bir FreeRTOS görevinde (çekirdek 0) çalışır: modem bağlanırken saniyeler süren bekleme
// ölçümü durdurmasın. Ölçüm görevi paketleri kuyruğa koyar; bu görev gönderir, gönderemezse SD'ye yazar.
#pragma once
#if NTRIP_ENABLED
#error "NTRIP: RTCM -> ZED-F9P (I2C) aktarimi henuz yazilmadi (#9)"
#endif
#define TINY_GSM_MODEM_A7672X          // TinyGSM 0.12.0: A7670E bu sürücüyle konuşur
#define TINY_GSM_RX_BUFFER 1024
// Modem cevap beklerken işlemciye mola ver: yoksa çekirdek 0'daki IDLE görevi çalışamaz ve
// görev bekçisi (task watchdog) kartı yeniden başlatır (2026-11-21 masa testinde görüldü: gprsConnect sırasında).
#define TINY_GSM_YIELD() { delay(2); }
#include <Arduino.h>
#include "src/TinyGSM/TinyGsmClient.h"   // proje içi kopya + yama (src/TinyGSM/GRIN-YAMA.md)
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "buffer.h"
#include "timeutil.h"
#include "wsclient.h"
#include "atdebug.h"
#include <SSLClient.h>     // GovoroxSSLClient: ESP32 mbedTLS, herhangi bir Client üzerinde TLS
#include <sys/time.h>
#include "rootca.h"

struct OutMsg { MsgKind kind; char json[480]; };

class Comms {
 public:
#if MQTT_USE_WSS
  // Modem yalnız düz TCP taşır; TLS ESP32'de (mbedTLS, GovoroxSSLClient), sunucu sertifikası ISRG kökleriyle
  // DOĞRULANIR (rootca.h). Neden: A7670E-FASE (A7670M7_V1.11.1) kendi TLS'i hiçbir siteyle el sıkışamadı
  // (+CCHOPEN: 0,15 / HTTPACTION 715 — cloudflare.com dahil; 2026-11-21 masa testi).
  Comms() : modemSerial(1), atDbg(modemSerial), modem(MODEM_AT_DEBUG ? (Stream&)atDbg : (Stream&)modemSerial), mqttNet(modem, 0), ntripNet(modem, 1),
            tls(&mqttNet), ws(tls, MQTT_HOST, MQTT_WS_PATH), mqtt(ws) {
    tls.setCACert(ROOT_CA_PEM);
    tls.setHandshakeTimeout(30);   // sn; varsayılan 120 — takılan el sıkışma haberleşmeyi 2 dk kilitliyordu
    // TinyGSM read() veri yokken Stream zaman aşımı (varsayılan 1000 ms) kadar bekliyor; TLS her "veri var mı"
    // yoklamasında read() çağırdığı için her yoklama ~1 sn sürüyordu → yayın başına ~3 sn (2026-11-21 ölçümü).
    // El sıkışma beklemesini SSLClient kendisi yönetir; burada kısa tutmak güvenli.
    mqttNet.setTimeout(50);
  }
#else
  Comms() : modemSerial(1), atDbg(modemSerial), modem(MODEM_AT_DEBUG ? (Stream&)atDbg : (Stream&)modemSerial), mqttNet(modem, 0), ntripNet(modem, 1), mqtt(mqttNet) {}
#endif

  void begin(SdBuffer& sdBuf) {
    self = this; sd = &sdBuf;
    queue = xQueueCreate(30, sizeof(OutMsg));
    ggaLock = xSemaphoreCreateMutex();
    snprintf(topic[MSG_TELEMETRY], sizeof topic[0], "grin/%s/telemetry", DEVICE_ID);
    snprintf(topic[MSG_STATUS],    sizeof topic[0], "grin/%s/status",    DEVICE_ID);
    snprintf(topic[MSG_EVENT],     sizeof topic[0], "grin/%s/event",     DEVICE_ID);
    snprintf(topicCmd,             sizeof topicCmd, "grin/%s/cmd",       DEVICE_ID);
    mqttEnabled = strcmp(MQTT_HOST, "sunucu.adresin.com") != 0 && strlen(MQTT_HOST) > 0;
    if (!mqttEnabled) Serial.println("UYARI: secrets.h'de MQTT_HOST ayarlanmamis -> MQTT kapali (yalniz 4G + saat)");
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setCallback(onMqtt);
    mqtt.setKeepAlive(MQTT_KEEPALIVE);
    mqtt.setBufferSize(1024);
    xTaskCreatePinnedToCore(taskEntry, "comms", 10240, this, 1, nullptr, 0);
  }

  // Ölçüm görevinden çağrılır. Kuyruk doluysa (bağlantı uzun süre bloklandı) doğrudan SD'ye yazar.
  void send(MsgKind kind, const String& json) {
    if (!mqttEnabled) return;                         // sunucu yokken biriktirme (sonra yığılmasın)
    OutMsg m; m.kind = kind; strlcpy(m.json, json.c_str(), sizeof m.json);
    if (xQueueSend(queue, &m, 0) != pdTRUE) { sd->append(m.json); queueFull++; }
  }

  uint32_t unixNow() { return epochOffset ? (uint32_t)(millis() / 1000 + epochOffset) : 0; }
  bool online() { return mqttUp; }
  // Gönderim istatistiği (durum satırı için): başarılı / başarısız yayın, ortalama ve en uzun süre (ms), SD'ye düşen
  uint32_t pubOk = 0, pubFail = 0, pubMsSum = 0, pubMsMax = 0, toSd = 0, queueFull = 0, modemResets = 0;   // yalnız haberleşme görevi yazar
  bool networkUp() { return netUp; }
  int rssiDbm() { return rssi; }
  bool ntripConnected() { return ntripUp; }
  uint32_t telemetryPeriodMs() { return telemetryMs; }
  bool takeCalibrateRequest() { bool r = calibrateReq; calibrateReq = false; return r; }
  void setGga(const String& g) {
    xSemaphoreTake(ggaLock, portMAX_DELAY); strlcpy(gga, g.c_str(), sizeof gga); xSemaphoreGive(ggaLock);
  }

 private:
  HardwareSerial modemSerial;
  AtDebugStream atDbg;
  TinyGsm modem;
#if MQTT_USE_WSS
  TinyGsmClient mqttNet;
  TinyGsmClient ntripNet;
  SSLClient tls;
  WsClient ws;
#else
  TinyGsmClient mqttNet, ntripNet;
#endif
  PubSubClient mqtt;
  SdBuffer* sd = nullptr;
  QueueHandle_t queue = nullptr;
  SemaphoreHandle_t ggaLock = nullptr;
  char topic[3][48], topicCmd[48], gga[128] = "";
  bool mqttEnabled = false, modemOk = false;
  uint8_t mqttFails = 0;
  uint32_t holdUntil = 0;
  volatile bool netUp = false, mqttUp = false, ntripUp = false, calibrateReq = false;
  volatile int rssi = 0;
  volatile int32_t epochOffset = 0;                   // unix = millis/1000 + epochOffset; 0 = saat yok
  volatile uint32_t telemetryMs = TELEMETRY_PERIOD_MS;
  uint32_t tRetry = 0, tMqtt = 0, tRssi = 0, tTime = 0, tNtrip = 0, tGga = 0;
  static Comms* self;

  static void taskEntry(void* p) { static_cast<Comms*>(p)->run(); }

  void run() {
    for (;;) {
      maintain();
      if (mqtt.connected()) {
        mqtt.loop();
        OutMsg m; bool drained = true;
        while (xQueueReceive(queue, &m, 0) == pdTRUE) {
          if (!publishRaw(m.kind, m.json)) { sd->append(m.json); toSd++; drained = false; }
        }
        if (drained) sd->flush(publishCb, 10);       // bağlantı varken birikmiş SD kayıtlarını boşalt
      } else {
        OutMsg m;
        while (xQueueReceive(queue, &m, 0) == pdTRUE) { sd->append(m.json); toSd++; }
      }
#if NTRIP_ENABLED
      pumpNtrip();
#endif
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }

  // Bağlantıyı adım adım kurar. Modem komutları birkaç saniye sürebilir (bu görevde sorun değil).
  void maintain() {
    uint32_t now = millis();
    if (!modemOk) {
      if ((int32_t)(now - holdUntil) < 0) return;
      if (tRetry && now - tRetry < 10000) return;
      tRetry = now;
      // TLS el sıkışmasında sunucu sertifika zincirini (birkaç KB) tek seferde yollar; varsayılan 256 baytlık
      // UART alım tamponu taşarsa bayt kaybolur ("invalid SSL record"). begin()'den ÖNCE büyütülmeli.
      modemSerial.setRxBufferSize(4096);
      modemSerial.begin(115200, SERIAL_8N1, PIN_MODEM_RX, PIN_MODEM_TX);
      Serial.println("Modem baslatiliyor...");
      // Modem önceki bir çalışmadan sayısal cevap (ATV0: "0" = OK) ya da yankı modunda kalmış olabilir
      // (2026-11-21 masa testinde görüldü). TinyGSM "OK" beklediği için önce yazılı cevaba döndür.
      for (int i = 0; i < 3; i++) { modemSerial.print("ATV1\r\n"); delay(150); modemSerial.print("ATE0\r\n"); delay(150); }
      while (modemSerial.available()) modemSerial.read();
      modemOk = modem.init();
      // TinyGSM 0.12.0 A7672X init'i (TINY_GSM_DEBUG yokken) "ATV0" gönderiyor → modem "OK" yerine "0" der,
      // kütüphanenin kendi cevap okuyucusu "OK" beklediği için bağlantı adımları yanlış sonuçlanır. Geri al.
      if (modemOk) { modem.sendAT(GF("V1")); modem.waitResponse(); }
      Serial.println(modemOk ? "Modem OK" : "Modem cevap vermedi (acilis ~15 sn surebilir), tekrar denenecek");
      return;
    }
    if (!netUp) {
      if (now - tRetry < 5000) return;
      tRetry = now;
      if (!modem.isNetworkConnected()) { Serial.println("Sebeke bekleniyor..."); modem.waitForNetwork(10000L); return; }
      if (!modem.isGprsConnected()) { Serial.println("4G veri baglantisi kuruluyor..."); modem.gprsConnect(APN, APN_USER, APN_PASS); return; }
      // TCP alımını "elle çekme" moduna al (AT+CIPRXGET=1). TinyGSM bunu yalnız gprsConnect içinde yapıyor;
      // modem zaten 4G'ye bağlıysa gprsConnect çağrılmıyor ve modem (güç dalgalanması / CRESET sonrası)
      // veriyi "+IPD" ile kendiliğinden basıyor → TinyGSM okuyamıyor → TLS el sıkışması zaman aşımı
      // (2026-11-21 masa testi). Bu ayar ağ oturumu kapalıyken yapılabildiği için önce NETCLOSE.
      modem.sendAT(GF("+NETCLOSE")); modem.waitResponse(5000L);
      modem.sendAT(GF("+CIPRXGET=1"));
      bool rxOk = modem.waitResponse(2000L) == 1;
      Serial.printf("4G OK (CIPRXGET=1: %s)\n", rxOk ? "OK" : "HATA");
      netUp = true;
    }
    if (now - tRssi > 30000 || !tRssi) {
      tRssi = now;
      int csq = modem.getSignalQuality();
      rssi = (csq >= 0 && csq < 99) ? -113 + 2 * csq : 0;
      if (!modem.isGprsConnected()) { netUp = false; mqttUp = false; Serial.println("4G koptu"); return; }
    }
    if ((!epochOffset && now - tTime > 60000) || !tTime || now - tTime > 6UL * 3600 * 1000) { tTime = now; syncTime(); }
    if (mqttEnabled && !mqtt.connected()) {
      mqttUp = false;
      if (tMqtt && now - tMqtt < 10000) return;
      tMqtt = now;
      String cid = String(DEVICE_ID) + "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
      Serial.printf("MQTT baglaniyor: %s%s:%d%s\n", MQTT_USE_WSS ? "wss://" : "", MQTT_HOST, MQTT_PORT, MQTT_USE_WSS ? MQTT_WS_PATH : "");
      if (mqtt.connect(cid.c_str(), DEVICE_ID, DEVICE_TOKEN)) {
        mqtt.subscribe(topicCmd, 1); mqttUp = true; mqttFails = 0; Serial.println("MQTT OK");
      } else {
        Serial.printf("MQTT hata %d\n", mqtt.state());   // 4/5 = kullanici/token reddedildi
        // Art arda başarısızlıkta modemi sıfırla: güç dalgalanmasından sonra modem 4G'de görünüp veri
        // taşımayabiliyor (2026-11-21: USB çıkarılınca bağlantı koptu, TLS el sıkışması hep zaman aşımı).
        if (++mqttFails >= 3) {
          Serial.println("3 baglanti denemesi basarisiz -> modem yeniden baslatiliyor (AT+CRESET)");
          modemSerial.print("AT+CRESET\r\n");
          mqttFails = 0; modemOk = false; netUp = false; holdUntil = millis() + 20000;   // modem açılışını ~20 sn bekle
          modemResets++;
        }
      }
    }
#if NTRIP_ENABLED
    if (!ntripNet.connected() && now - tNtrip > 10000) { tNtrip = now; ntripConnect(); }
    if (ntripUp && now - tGga > GGA_UPLOAD_PERIOD_MS) {
      tGga = now; xSemaphoreTake(ggaLock, portMAX_DELAY);
      if (gga[0]) { ntripNet.print(gga); ntripNet.print("\r\n"); }
      xSemaphoreGive(ggaLock);
    }
#endif
  }

  // mbedTLS sertifika geçerlilik tarihini sistem saatinden kontrol eder → saat bilinince ESP32 saatini ayarla
 public:
  static void setSystemTime(uint32_t unix) {
    if (time(nullptr) > 1735689600 && labs((long)time(nullptr) - (long)unix) < 5) return;
    struct timeval tv = {(time_t)unix, 0}; settimeofday(&tv, nullptr);
  }
 private:
  // Modem NTP ile saatini eşitler (UTC, saat dilimi 0), sonra +CCLK okunur
  void syncTime() {
    int r = modem.NTPServerSync(NTP_SERVER, 0);
    int y, mo, d, h, mi, s; float tz = 0;
    if (!modem.getNetworkTime(&y, &mo, &d, &h, &mi, &s, &tz) || y < 2025) {
      Serial.printf("Saat alinamadi (NTP sonuc %d)\n", r); return;
    }
    uint32_t unix = civilToUnix(y, mo, d, h, mi, s) - (int32_t)(tz * 3600);
    epochOffset = (int32_t)(unix - millis() / 1000);
    setSystemTime(unix);
    Serial.printf("Saat (UTC): %04d-%02d-%02d %02d:%02d:%02d (NTP %d)\n", y, mo, d, h, mi, s, r);
  }

  bool publishRaw(MsgKind k, const char* json) {
    if (!mqtt.connected()) return false;
    uint32_t t0 = millis();
    bool ok = mqtt.publish(topic[k], json);
    uint32_t dt = millis() - t0;
    if (ok) { pubOk++; pubMsSum += dt; if (dt > pubMsMax) pubMsMax = dt; } else pubFail++;
    return ok;
  }
  static bool publishCb(MsgKind k, const char* json) { return self->publishRaw(k, json); }

  // Buluttan komut (SPEC §3): reboot, interval, calibrate; ota henüz yok
  static void onMqtt(char*, byte* payload, unsigned int len) {
    JsonDocument d;
    if (deserializeJson(d, payload, len)) return;
    const char* cmd = d["cmd"] | "";
    Serial.printf("Komut: %s\n", cmd);
    if (!strcmp(cmd, "reboot")) { delay(200); ESP.restart(); }
    else if (!strcmp(cmd, "interval")) { int sec = d["sec"] | 1; self->telemetryMs = constrain(sec, 1, 60) * 1000UL; }
    else if (!strcmp(cmd, "calibrate")) { self->calibrateReq = true; }
    else if (!strcmp(cmd, "ota")) { Serial.println("OTA henuz yok (yapilacak)"); }
  }

#if NTRIP_ENABLED
  static String b64(const String& s) {
    const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String o; int val = 0, bits = -6;
    for (unsigned char c : s) { val = (val << 8) + c; bits += 8; while (bits >= 0) { o += T[(val >> bits) & 0x3F]; bits -= 6; } }
    if (bits > -6) o += T[((val << 8) >> (bits + 8)) & 0x3F];
    while (o.length() % 4) o += '=';
    return o;
  }
  void ntripConnect() {
    ntripUp = false;
    if (!ntripNet.connect(NTRIP_HOST, NTRIP_PORT, 10)) { Serial.println("NTRIP baglanamadi"); return; }
    ntripNet.print(String("GET /") + NTRIP_MOUNT + " HTTP/1.1\r\nHost: " + NTRIP_HOST +
                   "\r\nNtrip-Version: Ntrip/2.0\r\nUser-Agent: NTRIP GRIN/1.0\r\nAuthorization: Basic " +
                   b64(String(NTRIP_USER) + ":" + NTRIP_PASS) + "\r\nConnection: close\r\n\r\n");
  }
  // NTRIP'ten gelen RTCM baytlarını GNSS alıcısına aktar
  void pumpNtrip() {
    if (!ntripNet.connected()) { ntripUp = false; return; }
    uint8_t buf[256];
    while (ntripNet.available()) {
      int n = ntripNet.read(buf, sizeof buf);
      if (n <= 0) break;
      if (!ntripUp) {                                 // ilk yanıt: HTTP başlığı
        String s((const char*)buf, n);
        ntripUp = s.indexOf(" 200") >= 0 || s.indexOf("ICY") >= 0;
        continue;
      }
      (void)buf;   // TODO #9: RTCM baytlarını kuyrukla ölçüm görevine ver → gnss.pushRawData (I2C tek görevden)
    }
  }
#endif
};

Comms* Comms::self = nullptr;
