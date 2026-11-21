// SD tampon (SPEC §3.1): gönderilemeyen paketler /buffer.jsonl'e satır satır yazılır; bağlantı gelince
// sırayla, orijinal ts ile gönderilir. Gönderilen kısmın konumu /buffer.pos'ta tutulur (dosya baştan
// yeniden yazılmaz). Paket türü satırdan anlaşılır: "type" → olay, "fw" → durum, diğerleri → telemetri.
// İki görev (ölçüm + haberleşme) kullandığı için tüm SD erişimi kilitlidir.
#pragma once
#include <Arduino.h>
#include <SD_MMC.h>
#include "config.h"

enum MsgKind : uint8_t { MSG_TELEMETRY = 0, MSG_STATUS = 1, MSG_EVENT = 2 };
typedef bool (*PublishFn)(MsgKind kind, const char* json);

class SdBuffer {
 public:
  bool begin() {
    lock = xSemaphoreCreateMutex();
    SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
    ok = SD_MMC.begin("/sdcard", true);   // true = 1-bit
    Serial.printf("SD: %s%s\n", ok ? "hazir" : "YOK", ok && SD_MMC.exists(PATH) ? " (bekleyen kayit var)" : "");
    return ok;
  }
  bool ready() { return ok; }

  void append(const char* line) {
    if (!ok) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    File f = SD_MMC.open(PATH, FILE_APPEND);
    if (f) { f.println(line); f.close(); }
    xSemaphoreGive(lock);
  }

  int freeMb() {
    if (!ok) return 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    int mb = (int)((SD_MMC.totalBytes() - SD_MMC.usedBytes()) / (1024 * 1024));
    xSemaphoreGive(lock);
    return mb;
  }

  // En fazla maxLines satır gönderir (döngüyü uzun süre bloklamamak için). Gönderilen satır sayısını döner.
  int flush(PublishFn publish, int maxLines = 10) {
    if (!ok) return 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    int sent = 0;
    if (SD_MMC.exists(PATH)) {
      size_t pos = readPos();
      File f = SD_MMC.open(PATH, FILE_READ);
      if (f) {
        f.seek(pos);
        while (sent < maxLines && f.available()) {
          String l = f.readStringUntil('\n');
          size_t next = f.position();
          l.trim();
          if (l.length() && !publish(kindOf(l), l.c_str())) break;   // gönderilemedi → konum ilerlemez
          pos = next; if (l.length()) sent++;
        }
        bool done = !f.available();
        f.close();
        if (done) { SD_MMC.remove(PATH); SD_MMC.remove(POS); }
        else writePos(pos);
      }
    }
    xSemaphoreGive(lock);
    if (sent) Serial.printf("SD tampondan %d paket gonderildi\n", sent);
    return sent;
  }

 private:
  static constexpr const char* PATH = "/buffer.jsonl";   // SD_MMC yolları bağlama noktasına (/sdcard) görelidir
  static constexpr const char* POS = "/buffer.pos";
  bool ok = false;
  SemaphoreHandle_t lock = nullptr;

  static MsgKind kindOf(const String& l) {
    if (l.indexOf("\"type\"") >= 0) return MSG_EVENT;
    if (l.indexOf("\"fw\"") >= 0) return MSG_STATUS;
    return MSG_TELEMETRY;
  }
  size_t readPos() {
    File p = SD_MMC.open(POS, FILE_READ); if (!p) return 0;
    size_t v = (size_t)p.readStringUntil('\n').toInt(); p.close(); return v;
  }
  void writePos(size_t v) {
    File p = SD_MMC.open(POS, FILE_WRITE); if (!p) return;
    p.println((unsigned long)v); p.close();
  }
};
