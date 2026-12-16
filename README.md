# Farma fotowoltaiczna – system sterowania (PV farm control)

Projekt z Informatyki Przemysłowej: prosty system sterowania farmą PV z **9 współbieżnych procesów**
komunikujących się mechanizmami **POSIX IPC**. Kryptografia z gotowych bibliotek: **OpenSSL**
(HMAC dla UDP) i **libcrypt** (hasła w formacie `/etc/shadow`).

| Mechanizm | Plik |
|---|---|
| `fork()`, `waitpid()`, tablica procesów, restart | [src/supervisor.c](src/supervisor.c) |
| pamięć dzielona `shm_open` + `mmap` | [src/common.c](src/common.c) – `ipc_create()` |
| semafor nazwany `sem_open` – sekcja krytyczna | [src/common.c](src/common.c) – `lock_state()` |
| **producent–konsument** (bufor cykliczny, 3 semafory) | [src/ring.c](src/ring.c) |
| kolejki komunikatów `mq_open` | [src/common.c](src/common.c), [src/p7_alarm.c](src/p7_alarm.c), [src/p8_admin.c](src/p8_admin.c) |
| sygnały `sigaction`, `kill` | [src/common.c](src/common.c), [src/supervisor.c](src/supervisor.c) |
| data race – demonstracja | [tools/race_demo.c](tools/race_demo.c) |
| UDP + HMAC-SHA256 (OpenSSL) | [src/p9_netgw.c](src/p9_netgw.c), [tools/pvsim.c](tools/pvsim.c) |
| logowanie: `crypt()` + `openssl passwd -6` | [src/p8_admin.c](src/p8_admin.c) |

Materiały do nauki: **[nauka/](nauka/README.md)**, także jako strony HTML: otwórz `nauka/html/index.html`
w przeglądarce. Uproszczona wersja (porównania z życia, gotowe odpowiedzi, pytania z obrony): `nauka/html/po_ludzku.html`. Animacja przepływu danych i semaforów (5 scenariuszy, także P9 i UDP, krok po kroku): `nauka/html/animacja.html`. Schematy blokowe (SVG w `nauka/diagrams/`) rysuje skrypt `scripts/build_diagrams.py`
w czystym Pythonie. Po zmianie plików `.md` lub schematów przebuduj wszystko (Python-Markdown +
Pygments przez `uv`):

```bash
uv run --no-project --with markdown --with pygments python scripts/build_html.py
```

Dokumentacja projektu: **[DOKUMENTACJA.md](DOKUMENTACJA.md)**.

## Wymagania (Linux / WSL)

```bash
sudo apt install gcc make libssl-dev libcrypt-dev                 # Ubuntu / Debian / WSL
sudo dnf install gcc make openssl-devel libxcrypt-devel           # Fedora
```

## Kompilacja i konfiguracja

```bash
make              # bin/pvfarm bin/pvsim bin/pvctl bin/race_demo
make setup        # hasło admina (openssl passwd -6) + klucz HMAC (openssl rand)
```

`make setup` wykonuje dwa gotowe polecenia OpenSSL:

```bash
echo "admin:$(openssl passwd -6 'twoje_haslo')" > pvfarm.cred
openssl rand -out pvfarm.key 32
```

## Uruchomienie (3 terminale)

```bash
./bin/pvfarm -t 30      # system; -t 30 = timery "przez 60 s" krótsze 30x (pokaz)
./bin/pvsim             # czujniki - wpisuj: storm, gridcrit, gridok, dcfault a, dcok, hot, cool, night, day ...
./bin/pvctl             # operator - login admin, status, ps, limit 60, maintenance on, ack, restart thermal, shutdown
```

Wariant sieciowy: `./bin/pvfarm -t 30 -u` oraz `./bin/pvsim -u 127.0.0.1` (port UDP 5555, ten sam `pvfarm.key`).

Scenariusz automatyczny: `./scripts/demo_scenario.sh` (albo `... udp`).
Data race: `./bin/race_demo unsafe` i `./bin/race_demo safe`.
Obiekty IPC w trakcie pracy: `ls -l /dev/shm /dev/mqueue`.

## Struktura

```
include/pv.h       stałe, typy komunikatów, układ pamięci dzielonej
include/common.h   deklaracje funkcji wspólnych
src/supervisor.c   nadzorca (main)          src/common.c  IPC, semafory, sygnały, logi
src/p1..p9_*.c     procesy P1..P9           src/ring.c    producent-konsument
tools/             pvsim, pvctl, race_demo
nauka/             materiały do obrony
```
