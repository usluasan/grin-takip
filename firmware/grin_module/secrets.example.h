// Gizli ayarlar ÖRNEĞİ. Kullanım:
//   cp firmware/grin_module/secrets.example.h firmware/grin_module/secrets.h
// sonra secrets.h içini doldur. secrets.h .gitignore'dadır, repoya GİRMEZ.
#pragma once

// Cihaz kimliği: web → Müşteriler → Makine ekle (device_token yalnız bir kez gösterilir)
#define DEVICE_ID        "GRIN-01"
#define DEVICE_TOKEN     "demo-token-grin-01"   // yalnız yerel demo verisi; sunucuda gerçek token yazılır

// MQTT sunucusu (internetten erişilebilir olmalı; 4G'deki kart Mac'teki Docker'a ulaşamaz)
// Üretim: "apps.finale.com.tr" (config.h: MQTT_USE_WSS 1 → wss://apps.finale.com.tr/grin/mqtt)
#define MQTT_HOST        "sunucu.adresin.com"

// NTRIP (TUSAGA-Aktif) — abonelik gelince doldurulur; değerler doğrulanacak
#define NTRIP_HOST       "ntrip.tusaga-aktif.gov.tr"
#define NTRIP_PORT       2101
#define NTRIP_MOUNT      "VRSRTCM31"
#define NTRIP_USER       ""
#define NTRIP_PASS       ""
