#!/bin/bash
# Scenariusz pokazowy / test: uruchamia pvfarm (timery x30), symulator czujników
# i konsolę operatora, przechodzi przez sytuacje z tematu projektu.
#
#   ./scripts/demo_scenario.sh        (czujniki przez pamięć dzieloną)
#   ./scripts/demo_scenario.sh udp    (czujniki przez UDP + HMAC)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/bin
MODE=${1:-shm}
WORK=$(mktemp -d /tmp/pvfarm_demo.XXXX)
cd "$WORK" || exit 1

# konto i klucz - narzędziami OpenSSL
PASS=demo1234
echo "admin:$(openssl passwd -6 "$PASS")" > pvfarm.cred
openssl rand -out pvfarm.key 32

ctl() { { printf 'login admin\n%s\n' "$PASS"; for c in "$@"; do echo "$c"; done; } | "$BIN/pvctl" | grep -v login; }
sim() { echo "$1" >&3; echo "### pvsim: $1"; }
step() { echo; echo "======== $* ========"; }

if [ "$MODE" = udp ]; then FARM_OPT="-u"; SIM_OPT="-u 127.0.0.1"; fi
"$BIN/pvfarm" -t 30 $FARM_OPT > farm.log 2>&1 &
FARM=$!
sleep 1
mkfifo sim.in
"$BIN/pvsim" $SIM_OPT < sim.in > sim.log 2>&1 &
SIM=$!
exec 3> sim.in

step "1. Dzień -> TRACKING, GCB zamknięty, MPPT"
sleep 5;              ctl status
step "2. Wiatr 25 m/s -> STOW, WARN"
sim storm; sleep 2;   ctl status | grep -E "Trackery|Alarm"
step "3. Sieć 270 V -> GCB otwarty, STANDBY, CRIT"
sim gridcrit; sleep 2; ctl status | grep -E "Stycznik|Falownik|Alarm"
step "4. Sieć OK, awaria DC stringu A -> FAULT"
sim gridok; sim "dcfault a"; sleep 4; ctl status | grep -E "Stycznik|Falownik|Alarm"
step "5. Przyczyna usunięta + ack -> STANDBY -> MPPT"
sim dcok; sleep 1; ctl ack; sleep 2; ctl status | grep -E "Falownik|Alarm"
step "6. Kontener 75 C -> wentylacja ON, LIMITED 50 %"
sim hot; sleep 2;     ctl status | grep -E "Falownik|Wentylacja|Alarm"
sim cool
step "7. Limit 60 %, tryb serwisowy"
ctl "limit 60"; sleep 1; ctl status | grep Falownik
ctl "maintenance on"; sleep 1; ctl status | grep -E "Tryb|Stycznik|Falownik|Trackery"
ctl "maintenance off" "limit 100"
step "8. ps, restart thermal"
ctl ps; ctl "restart thermal"; sleep 2; ctl ps | grep -E "ID|thermal"
step "9. Złe hasło"
printf 'login admin\nzle\nstatus\n' | "$BIN/pvctl"
if [ "$MODE" = udp ]; then
    step "9b. Pakiety podpisane złym kluczem"
    openssl rand -out fake.key 32
    timeout 2 "$BIN/pvsim" -u 127.0.0.1 -k fake.key < /dev/null > /dev/null
fi
step "10. Shutdown"
ctl shutdown
wait $FARM
exec 3>&-
kill $SIM 2>/dev/null

step "LOG SYSTEMU"
cat farm.log
step "Obiekty IPC po zakończeniu"
ls /dev/shm /dev/mqueue | grep pv_ || echo "brak obiektów pv_* (OK)"
echo "Katalog roboczy: $WORK"
