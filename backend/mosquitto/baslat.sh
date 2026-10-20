#!/bin/sh
# Mosquitto başlatıcı + parola dosyası izleyici.
# API yeni makine ekleyince / token yenileyince / makine silince /mosquitto/passwd/passwd değişir.
# Bu betik değişikliği görür ve mosquitto'ya HUP gönderir → yeni cihaz elle komut çalıştırmadan bağlanır.
# Ayrıca dosya oluşmadan mosquitto'yu başlatmaz (ilk açılıştaki "Unable to open pwfile" döngüsü olmaz).
F=/mosquitto/passwd/passwd

n=0
while [ ! -s "$F" ]; do
  [ $((n % 15)) -eq 0 ] && echo "baslat.sh: parola dosyasi bekleniyor ($F) - API yazacak"
  n=$((n + 1)); sleep 1
done

mosquitto -c /mosquitto/config/mosquitto.conf &
PID=$!
trap 'kill -TERM "$PID" 2>/dev/null; wait "$PID"; exit 0' TERM INT

last=$(stat -c %Y-%i "$F" 2>/dev/null)
while kill -0 "$PID" 2>/dev/null; do
  sleep 2
  now=$(stat -c %Y-%i "$F" 2>/dev/null)
  if [ -n "$now" ] && [ "$now" != "$last" ]; then
    last=$now
    kill -HUP "$PID" && echo "baslat.sh: parola dosyasi degisti -> mosquitto yeniden okudu (HUP)"
  fi
done
wait "$PID"
exit $?
