#!/bin/sh
# Sunucuda BİR KEZ çalıştırılır: deploy/.env.production dosyasını rastgele şifrelerle oluşturur.
# Var olan dosyanın üzerine YAZMAZ (şifre değişirse veritabanına erişim kaybolur).
# Şifreler ekrana yazılmaz. Yönetici şifresini görmek için (yalnız sen):
#   grep ADMIN_PASSWORD /opt/docker/grin/deploy/.env.production
set -eu
cd "$(dirname "$0")"
F=.env.production
if [ -e "$F" ]; then echo "$F zaten var, dokunulmadi."; exit 0; fi
rnd() { openssl rand -base64 48 | tr -dc 'A-Za-z0-9' | cut -c1-"$1"; }
umask 077
cat > "$F" <<ENV
# GRIN Takip production ortamı — REPOYA GİRMEZ (chmod 600). Oluşturma: $(date -u +%Y-%m-%dT%H:%M:%SZ)
GRIN_VERSION=ilk
PUBLIC_ORIGIN=https://apps.finale.com.tr
DB_PASSWORD=$(rnd 32)
JWT_SECRET=$(rnd 64)
MQTT_ADMIN_USER=grin-api
MQTT_ADMIN_PASSWORD=$(rnd 32)
ADMIN_EMAIL=admin@arteverte.com
ADMIN_PASSWORD=$(rnd 20)
ENV
chmod 600 "$F"
echo "$F olusturuldu (600). Sifreler ekrana yazilmadi."
