# GRIN Takip — sunucuya kurulum (apps.finale.com.tr/grin/)

**Durum:** 2026-10-20 yayında — v0.2.1 Davis (1b71103), `/opt/docker/grin`, proje `grin`. NPM Advanced içeriği Finale ile ortak (`~/Projects/ortak-sunucu/NPM-SON.conf`, önceki hali `npm-yedek-20-ekim.txt`).

Sunucu ve NPM bilgileri parola içeren özel rehberdedir (`~/Downloads/DEPLOYMENT_PRIVATE.md`, repoya GİRMEZ).
Finale ile paylaşılan altyapı kararları: `~/Projects/ortak-sunucu/CALISMA-NOTU.md` (parolasız ortak not).

## Mimari

```
İnternet ─443─▶ Nginx Proxy Manager (apps.finale.com.tr, SSL)
                   │  advanced config: deploy/npm/grin-location.conf  (/grin/ → grin-web:80, önek kaldırılır)
                   │  docker-network
                   ▼
               grin-web (nginx: SPA + /api, /ws → grin-api:8000, /mqtt → grin-mqtt:9001)
                   │  grin_app ağı (yalnız GRIN)
        grin-api ─ grin-ingest ─ grin-db (PostgreSQL+PostGIS+Timescale) ─ grin-mqtt (1883 iç, 9001 WebSocket)
```

| Dış adres | Ne |
|---|---|
| `https://apps.finale.com.tr/grin/` | Web uygulaması |
| `https://apps.finale.com.tr/grin/api/v1/...` | REST API |
| `wss://apps.finale.com.tr/grin/ws/live` | Canlı yayın |
| `wss://apps.finale.com.tr/grin/mqtt` | Cihazlar için MQTT over WebSocket (443) |

Host'a hiçbir port bağlanmaz. Sadece `grin-web` ortak `docker-network`'e katılır.

## Dosyalar

| Dosya | Ne |
|---|---|
| `compose.yaml` | Üretim yığını (proje `grin`), imajlar `grin-api:<sürüm>`, `grin-web:<sürüm>` |
| `env-olustur.sh` | Sunucuda bir kez: `.env.production`'ı rastgele şifrelerle oluşturur (600, ekrana yazmaz) |
| `npm/grin-location.conf` | NPM'deki `apps.finale.com.tr` kaydının Advanced alanına eklenecek GRIN bloğu |

## İlk kurulum (sunucuda, `fnroot`; docker komutları `sudo` ile)

```bash
# 1. Mac'ten kaynakları aktar (Mac'te, ~/Projects/grin-takip klasöründe)
rsync -az --exclude .git --exclude node_modules --exclude dist --exclude '.venv' --exclude '.env*' \
  --exclude 'secrets.h' --exclude DEPLOYMENT_PRIVATE.md -e 'ssh -p 2222' ./ fnroot@192.168.5.110:/opt/docker/grin/

# 2. Sunucuda
cd /opt/docker/grin/deploy
sh env-olustur.sh                                    # yalnız ilk kez
sed -i "s/^GRIN_VERSION=.*/GRIN_VERSION=<sürüm-commit>/" .env.production
sudo docker compose --env-file .env.production -p grin config --quiet
sudo docker compose --env-file .env.production -p grin up -d --build --wait --wait-timeout 300
sudo docker compose --env-file .env.production -p grin ps
```

Ağ içinden doğrulama (NPM'ye dokunmadan): `sudo docker run --rm --network docker-network curlimages/curl -s -o /dev/null -w '%{http_code}\n' http://grin-web/` → 200.

NPM: Hasan, `apps.finale.com.tr` kaydının Advanced alanını önce yedekler, sonra `npm/grin-location.conf` bloğunu ekler
(kökteki 503 bloğu ve Finale bloğu korunur). Değişiklik ortak nota yazılır.

## Güncelleme

```bash
rsync ... (yukarıdaki gibi; --delete KULLANMA)
cd /opt/docker/grin/deploy
sed -i "s/^GRIN_VERSION=.*/GRIN_VERSION=<yeni-sürüm>/" .env.production
sudo docker compose --env-file .env.production -p grin up -d --build --wait
```

## Geri dönüş

Önceki imajlar sürüm etiketiyle durur: `.env.production`'da `GRIN_VERSION`'ı eski değere al →
`sudo docker compose --env-file .env.production -p grin up -d --wait` (yeniden derlemeden). Veri (volume'lar) silinmez;
`down -v` ve `docker system prune --volumes` KULLANILMAZ.

## Bilinen

- Yeni makine eklemek otomatik: web'de makine eklenince (ya da token yenilenince/silinince) `grin-mqtt` içindeki
  `baslat.sh` parola dosyasının değiştiğini ~2 sn içinde görür ve broker'a HUP gönderir; elle komut gerekmez.
  Log: `sudo docker compose --env-file .env.production -p grin logs grin-mqtt | grep baslat.sh`
- Sunucu saati 2026-10-20'de 36 dk geriydi (NTP eşitlenmiyor). Oturum kapanma (10 dk) ve "çevrimdışı" hesapları
  sunucu saatine göre yapılır → düzeltilmeli (sudo/IT).
- Firmware'in 443/WebSocket ile bağlanması henüz yazılmadı (şu an düz MQTT 1883 ile yazılmış).
- `SEED_DEMO=0`: demo veri yok; yönetici `.env.production`'daki `ADMIN_EMAIL` / `ADMIN_PASSWORD` ile girer.
