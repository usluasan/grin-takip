// MQTT over WebSocket (RFC 6455) — PubSubClient'ın kullanacağı Client sarmalayıcısı.
// Alt bağlantı TinyGsmClientSecure (TLS, 443). Sunucu: wss://<MQTT_HOST><MQTT_WS_PATH>
// (NPM → grin-web /mqtt → mosquitto 9001). Yalnız ikili (binary) çerçeve; ping'e pong; close'u işler.
// Sınırlar: Sec-WebSocket-Accept doğrulanmaz (TLS + 101 kontrolü yeterli sayıldı); tek çerçeve ≤ 2 KB alınır.
#pragma once
#include <Arduino.h>
#include <Client.h>
#include <esp_random.h>

class WsClient : public Client {
 public:
  WsClient(Client& net, const char* host, const char* path) : net(net), host(host), path(path) {}

  int connect(IPAddress, uint16_t) override { return 0; }   // yalnız alan adıyla (SNI + Host başlığı)
  int connect(const char* h, uint16_t port) override {
    open = false; rxPos = rxLen = 0;
    if (!net.connect(h, port)) { Serial.println("WS: TLS baglantisi kurulamadi"); return 0; }
    uint8_t k[16]; for (auto& b : k) b = (uint8_t)esp_random();
    String req = String("GET ") + path + " HTTP/1.1\r\nHost: " + host +
                 "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + b64(k, 16) +
                 "\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: mqtt\r\n\r\n";
    net.print(req);
    String head; uint32_t t0 = millis();
    while (millis() - t0 < 15000 && head.indexOf("\r\n\r\n") < 0) {
      while (net.available() && head.length() < 1024) head += (char)net.read();
      if (!net.connected()) break;
      delay(10);
    }
    if (!head.startsWith("HTTP/1.1 101")) {
      Serial.printf("WS: el sikisma reddedildi: %s\n", head.substring(0, head.indexOf('\r')).c_str());
      net.stop(); return 0;
    }
    open = true;
    return 1;
  }

  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* buf, size_t n) override {
    if (!open) return 0;
    uint8_t hdr[8]; size_t h = 0;
    hdr[h++] = 0x82;                                   // FIN + binary
    if (n < 126) hdr[h++] = 0x80 | n;                  // istemci çerçeveleri maskeli olmalı
    else { hdr[h++] = 0x80 | 126; hdr[h++] = n >> 8; hdr[h++] = n & 0xFF; }
    uint32_t m = esp_random(); uint8_t* mk = (uint8_t*)&m;
    memcpy(hdr + h, mk, 4); h += 4;
    // Çerçevenin TAMAMI tek write ile gider: altta her write ayrı TLS kaydı ve ayrı modem gönderimi
    // (4G gidiş-dönüşü) demek. Parça parça yazmak 300 baytlık paketi ~4 gönderime bölüyordu (2026-11-21:
    // 1 paket/sn'ye yetişemedi, kuyruk SD'ye taştı).
    if (h + n > sizeof txBuf) {                        // çok büyükse (olağan değil) parça parça gönder
      if (net.write(hdr, h) != h) return 0;
      for (size_t done = 0; done < n;) {
        size_t c = min(sizeof txBuf, n - done);
        for (size_t i = 0; i < c; i++) txBuf[i] = buf[done + i] ^ mk[(done + i) & 3];
        if (net.write(txBuf, c) != c) return done;
        done += c;
      }
      return n;
    }
    memcpy(txBuf, hdr, h);
    for (size_t i = 0; i < n; i++) txBuf[h + i] = buf[i] ^ mk[i & 3];
    uint32_t t0 = millis();
    size_t w = net.write(txBuf, h + n);
    if (millis() - t0 > 200) Serial.printf("[olcum] WS->TLS write %u bayt: %lu ms\n", (unsigned)(h + n), (unsigned long)(millis() - t0));
    return w == h + n ? n : 0;
  }

  int available() override { fill(); return rxLen - rxPos; }
  int read() override { return available() ? rx[rxPos++] : -1; }
  int read(uint8_t* buf, size_t size) override {
    int a = available(); if (a <= 0) return -1;
    size_t c = min((size_t)a, size); memcpy(buf, rx + rxPos, c); rxPos += c; return c;
  }
  int peek() override { return available() ? rx[rxPos] : -1; }
  void flush() override { net.flush(); }
  void stop() override {
    if (open) { uint8_t cl[6] = {0x88, 0x80, 0, 0, 0, 0}; net.write(cl, 6); }
    open = false; net.stop();
  }
  uint8_t connected() override {
    if (!open) return 0;
    uint32_t t0 = millis();
    uint8_t c = net.connected();
    if (millis() - t0 > 200) Serial.printf("[olcum] TLS connected(): %lu ms\n", (unsigned long)(millis() - t0));
    return c;
  }
  operator bool() override { return connected(); }

 private:
  Client& net;
  const char* host; const char* path;
  bool open = false;
  uint8_t rx[2048]; size_t rxPos = 0, rxLen = 0;
  uint8_t txBuf[1400];                                // bir WS çerçevesi (başlık + maskeli yük)

  // Gelen çerçeveleri okuyup yükü rx'e koyar. Çerçeve başladıysa sonunu en fazla 3 sn bekler.
  void fill() {
    if (rxPos < rxLen || !open) return;
    rxPos = rxLen = 0;
    while (open && rxLen == 0 && net.available() >= 2) {
      uint8_t b0 = rd(), b1 = rd();
      uint8_t op = b0 & 0x0F; bool masked = b1 & 0x80; uint64_t len = b1 & 0x7F;
      if (len == 126) len = ((uint16_t)rd() << 8) | rd();
      else if (len == 127) { len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | rd(); }
      uint8_t mk[4] = {0, 0, 0, 0}; if (masked) for (auto& x : mk) x = rd();
      if (len > sizeof rx) { Serial.println("WS: cerceve cok buyuk, baglanti kapatiliyor"); stop(); return; }
      uint8_t* dst = (op == 0x0 || op == 0x2) ? rx : ctl;
      for (size_t i = 0; i < len; i++) dst[i] = rd() ^ mk[i & 3];
      if (!open) { rxLen = 0; net.stop(); return; }                   // çerçeve yarım kaldı → yok say
      if (op == 0x0 || op == 0x2) rxLen = len;                       // veri (MQTT baytları)
      else if (op == 0x9) sendCtl(0x8A, ctl, min((size_t)len, (size_t)125));   // ping → pong
      else if (op == 0x8) { open = false; net.stop(); }                // sunucu kapattı
    }
  }
  uint8_t ctl[2048];
  int rd() {
    uint32_t t0 = millis();
    while (!net.available()) { if (millis() - t0 > 3000 || !net.connected()) { open = false; return 0; } delay(1); }
    return net.read();
  }
  void sendCtl(uint8_t op, const uint8_t* p, size_t n) {
    uint8_t h[6] = {op, (uint8_t)(0x80 | n), 0, 0, 0, 0};   // maske 0 (geçerli)
    net.write(h, 6); if (n) net.write(p, n);
  }
  static String b64(const uint8_t* d, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String o;
    for (size_t i = 0; i < n; i += 3) {
      uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
      o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63];
      o += i + 1 < n ? T[(v >> 6) & 63] : '='; o += i + 2 < n ? T[v & 63] : '=';
    }
    return o;
  }
};
