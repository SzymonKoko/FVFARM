# 12. Pytania na obronę – ściąga

Prowadzący pyta głównie o **logikę** („co się stanie, gdy…?”), **architekturę** („kto z kim się
komunikuje i dlaczego tak?”) i **„który plik / która funkcja odpowiada za X?”**. Szczegóły API są
mniej ważne niż to, żeby umieć opowiedzieć drogę danych i wskazać miejsce w kodzie. Do pytań
„gdzie jest…” – pełna mapa: [13_mapa_kodu.md](13_mapa_kodu.md).

## Architektura

**Ile procesów i po co?** Nadzorca + 8 procesów (P1–P8) + opcjonalnie P9. Każdy steruje jednym
obiektem z tematu; P1 zbiera pomiary, nadzorca zarządza procesami. Poza systemem: `pvsim` (czujniki)
i `pvctl` (operator).

**Opowiedz drogę jednego pomiaru.** `pvsim` wkłada komunikat do bufora (`ring_put_timed`) → P1 go
pobiera (`ring_get`), sprawdza zakres, pod semaforem zapisuje `meas[]` → budzi P2–P5
(`notify_controllers`) → każdy sterownik kopiuje dane, liczy, zapisuje swój wynik i bit w `cond`,
wysyła zdarzenie → P7 odbiera zdarzenie, zapisuje w dzienniku i z maski `cond` liczy alarm.
Przykład krok po kroku: [00_architektura.md](00_architektura.md).

**Dlaczego tyle procesów, a nie jeden?** Każdy obiekt ma własną pętlę i własne reguły. Awaria
jednego procesu nie zatrzymuje reszty – nadzorca go uruchomi ponownie. Do tego temat przedmiotu to
komunikacja między procesami.

**Czy to symulacja?** Nie. System przetwarza komunikaty w czasie rzeczywistym; symulowane są tylko
czujniki (osobny program).

**Jakie mechanizmy IPC i do czego?** Pamięć dzielona – **aktualny stan** (nadpisywany).
Semafory – sekcja krytyczna, bufor, budzenie sterowników. Kolejki komunikatów – **zdarzenia** i
**polecenia** (każde musi dotrzeć). Sygnały – zatrzymanie, restart. Opcjonalnie UDP.

**Dlaczego stan w pamięci, a zdarzenia w kolejce?** Pomiar to „ostatnia wartość” – stary nie jest
potrzebny. Zdarzenie („awaria falownika”) nie może zginąć ani zostać nadpisane.

**Kto pisze które pole w pamięci dzielonej?** Każde pole ma jednego piszącego (P1 pomiary, P2
stycznik, P3 falowniki, P4 trackery, P5 wentylacja, P6 energia, P7 alarm, P8 tryb/limit, nadzorca
tablica procesów). Wyjątek: maska `cond` – piszą P1–P5, dlatego tylko przez `set_cond()` pod
semaforem. Tabela: [13_mapa_kodu.md](13_mapa_kodu.md).

**Dlaczego jeden semafor na cały stan?** Prosto i bez ryzyka zakleszczenia; sekcje są bardzo krótkie
(tylko kopiowanie), więc procesy prawie nie czekają.

**Skąd sterownik wie o nowych danych?** Śpi w `sem_wait(&notify[i])`, P1 robi `sem_post` – nikt nie
czeka aktywnie.

**Dlaczego POSIX?** Proste API, obiekty widoczne w `/dev/shm` i `/dev/mqueue`, zgodne z przykładami
z laboratorium (`POSIX_writer.c` / `POSIX_reader.c`).

## Logika – „co się stanie, gdy…?”

Za każdym razem odpowiadaj łańcuchem: **kto zauważy → co zmieni → kto na to zareaguje**.

**…zawieje wiatr 25 m/s?** P4 ([src/p4_tracker.c:39](../src/p4_tracker.c#L39)): `wind > 18` →
trackery STOW, bit `C_WIND`, zdarzenie WARN → P7 ustawia alarm WARN. Falowniki pracują dalej (P3 nie
patrzy na trackery). Powrót dopiero, gdy wiatr < 12 **przez 600 s** – żeby podmuchy nie przełączały
trackerów w kółko.

**…napięcie sieci spadnie do 200 V?** P2 ([src/p2_grid.c:28](../src/p2_grid.c#L28)): poza
[207..253] → stycznik otwarty, WARN (do CRIT potrzeba < 184). P3 widzi `gcb = 0` → falowniki
STANDBY. P6 przestaje liczyć energię (liczy tylko przy zamkniętym styczniku). Po powrocie do normy
P2 czeka **60 s** i dopiero wtedy zamyka stycznik; potem P3 wraca do MPPT.

**…napięcie DC stringu A przekroczy 900 V?** P3 ([src/p3_inverter.c:47](../src/p3_inverter.c#L47)):
falownik A → FAULT, bit `C_INVA_FAULT`, CRIT. Falownik B pracuje dalej. FAULT jest **zatrzaskiwany**:
nawet gdy napięcie wróci, falownik czeka na `ack` operatora. `ack` wysłany, gdy przyczyna jeszcze
trwa, nic nie da – trzeba go powtórzyć po ustąpieniu przyczyny. Po `ack` → STANDBY → MPPT.

**…temperatura kontenera wzrośnie do 75 °C?** P5 ([src/p5_thermal.c:25](../src/p5_thermal.c#L25)):
wentylator ON (> 40), poziom termiczny 1 (> 70), WARN. P3 obniża limit do 50 % → LIMITED. P6 liczy
energię razy 0,5. Przy > 80 °C: poziom 2, CRIT, P3 wyłącza falowniki (OFF). Wentylator wyłączy się
dopiero poniżej 35 °C – histereza.

**…przyjdzie noc?** P4: `g < 20` **przez 300 s** → `daylight = 0`, trackery NIGHT; P3 widzi noc →
STANDBY. Dzień wraca przy `g > 50` przez 60 s. Opóźnienia chronią przed przełączaniem przy chmurach.

**…operator wpisze `maintenance on`?** P8 ustawia `mode = MAINTENANCE`. Przy następnym pomiarze:
P2 otwiera stycznik, P3 wyłącza falowniki, P4 ustawia trackery w STOW. Każdy sterownik sam to robi
w swojej pętli – P8 nic nie wyłącza bezpośrednio.

**…operator wpisze `limit 60`?** P8 zapisuje `admin_limit = 60`. P3 przy następnym pomiarze →
LIMITED 60 %. `limit 100` → MPPT. Przy przegrzaniu obowiązuje mniejszy z limitów (maks. 50 %).

**…operator wpisze `limit abc`?** P8 sprawdza argument funkcją `strtol`
([src/p8_admin.c:66](../src/p8_admin.c#L66)): cały napis musi być liczbą 0–100, inaczej odpowiada
„użycie: limit <0..100>” i nic nie zmienia.

**…czujnik poda wartość spoza zakresu (np. `g = 2000`)?** P1 oznacza pomiar jako błędny
(`meas_ok = 0`), zostawia poprzednią wartość, ustawia bit `C_SENSOR` → WARN. Sterowniki traktują
błędny pomiar ostrożnie: przy `g` P4 nie zmienia dnia/nocy; przy napięciu sieci P2 otwiera stycznik;
przy DC P3 przechodzi w STANDBY; przy anemometrze P4 ustawia STOW; przy `tinv` P5 nic nie zmienia.

**…ktoś zabije proces, np. `kill -9` P5?** Nadzorca w ciągu 1 s odbierze go przez `waitpid`
([src/supervisor.c:55](../src/supervisor.c#L55)), wpisze EXITED i uruchomi ponownie, zwiększając
licznik restartów. Po 5 restartach proces zostaje FAILED. Wyjątek: jeśli proces zginął **w sekcji
krytycznej**, semafor zostanie zajęty i system stanie (ograniczenie – niżej).

**…operator wpisze `shutdown` albo naciśnie Ctrl+C?** P8 wysyła SIGTERM do nadzorcy (Ctrl+C trafia
do nadzorcy bezpośrednio). Nadzorca ustawia `mode = SHUTDOWN`, wysyła SIGTERM do dzieci. Każde
kończy pętlę i ustawia stan bezpieczny: P2 otwiera stycznik, P3 wyłącza falowniki, P4 STOW, P5
wyłącza wentylator, P6 zapisuje energię. Nadzorca czeka na wszystkie (`wait`), potem usuwa obiekty
IPC. `pvsim` zauważa to i sam się kończy.

**…`pvsim` jest szybszy niż P1?** Bufor się zapełni i `pvsim` zaśnie na `empty`. Nic nie ginie.

**…P1 w ogóle nie odbiera albo `pvfarm` się zamknie?** `pvsim` czeka na miejsce najwyżej 1 s
(`sem_timedwait`). Potem sprawdza, czy nadzorca żyje: jeśli nie – kończy się sam, jeśli tak – pomija
cykl i dalej reaguje na polecenia.

**…`pvsim` przestanie wysyłać dane?** System pracuje dalej na ostatnich pomiarach – to znane
ograniczenie (brak limitu ważności pomiaru).

**…P7 nie działa?** Kolejka zdarzeń się zapełni; nadawcy mają `O_NONBLOCK`, więc sterowanie
działa dalej. Nadzorca restartuje P7.

**…dwóch operatorów pracuje naraz?** Każdy `pvctl` ma własną kolejkę odpowiedzi z PID w nazwie,
więc odpowiedzi się nie mieszają. Polecenia trafiają do jednej kolejki `/pv_cmd` i P8 obsługuje je
po kolei.

## Gdzie jest… – najczęstsze

| Pytanie | Plik → funkcja |
|---|---|
| tworzenie procesów | `src/supervisor.c` → `start_process()` (`fork`) |
| restart i zombie | `src/supervisor.c` → `collect_children()` (`waitpid`) |
| tworzenie pamięci / semaforów / kolejek | `src/common.c` → `ipc_create()` |
| sekcja krytyczna | `src/common.c` → `lock_state()` / `unlock_state()` |
| producent–konsument | `src/ring.c` → `ring_put()`, `ring_get()` |
| sprawdzanie zakresów czujników | `src/p1_sensors.c` → `run_sensors()` |
| stycznik | `src/p2_grid.c` → `run_grid()` |
| falowniki | `src/p3_inverter.c` → `run_inverter()` |
| trackery, dzień/noc | `src/p4_tracker.c` → `run_tracker()` |
| wentylacja | `src/p5_thermal.c` → `run_thermal()` |
| energia | `src/p6_energy.c` → `run_energy()` |
| alarm | `src/p7_alarm.c` → `run_alarm()` |
| polecenia operatora, hasło | `src/p8_admin.c` → `handle()`, `check_password()` |
| UDP, HMAC, replay | `src/p9_netgw.c` → `run_netgw()` |
| progi i stany | `include/pv.h` |

## Współbieżność

**Gdzie jest sekcja krytyczna?** Każdy dostęp do pamięci dzielonej między `lock_state()` a
`unlock_state()` (semafor `/pv_state`) oraz operacje na buforze pod `ring.mutex`.

**Gdzie mógłby wystąpić data race?** (a) maska `cond` zmieniana przez P1–P5, (b) niespójny odczyt
kilku pomiarów, (c) dwóch producentów w buforze, (d) licznik energii czytany przez `status` w trakcie
zapisu. Rozwiązania: [04_data_race.md](04_data_race.md).

**Pokaż data race.** `race_demo unsafe` gubi ponad połowę zwiększeń, `safe` daje poprawny wynik.

**Producent–konsument?** Bufor 16 komunikatów, semafory `empty` (16), `full` (0), `mutex` (1).
Producenci: `pvsim`, P9. Konsument: P1. Plik `src/ring.c`.

**Zakleszczenie?** Zapobiegamy: najpierw semafor zliczający, potem mutex; nigdy dwa zamki naraz;
jeden zamek na stan; brak czekania w sekcji; `pvsim` czeka z limitem czasu. Ryzyko: `kill -9`
procesu w sekcji krytycznej.

**Co robi handler sygnału?** Tylko ustawia `stop_flag`. Proces kończy pętlę i ustawia stan bezpieczny.

**Co zwraca `fork()`?** PID dziecka w rodzicu, 0 w dziecku, −1 przy błędzie.

**Zombie?** Zakończone dziecko, którego kodu wyjścia rodzic nie odebrał.

**SIGTERM a SIGKILL?** SIGTERM da się obsłużyć (sprzątanie), SIGKILL nie.

**Czy `volatile` wystarczy do synchronizacji?** Nie – nie robi z `++` operacji niepodzielnej.

## Bezpieczeństwo

**Jak przechowujecie hasło?** W formacie `/etc/shadow`: `admin:$6$sól$hash`, tworzone
`openssl passwd -6`, sprawdzane funkcją `crypt()`.

**Jak chronicie sieć?** Każdy pakiet UDP ma podpis HMAC-SHA256 (OpenSSL) z tajnym kluczem z
`openssl rand`. Pakiety bez poprawnego podpisu są odrzucane. Podpisany znacznik czasu chroni przed
powtórzeniem nagranego pakietu (replay). Brak szyfrowania – pełne rozwiązanie: DTLS.

**Dlaczego biblioteki, a nie własna kryptografia?** Własne implementacje łatwo zepsuć; OpenSSL i
libcrypt są sprawdzone i powszechnie używane.

## Ograniczenia – powiedz je sam, zanim zapyta

- **`kill -9` w sekcji krytycznej** zostawia `/pv_state` zajęty – system staje. Rozwiązanie: robust
  mutex (`PTHREAD_MUTEX_ROBUST`), opis w [08_zakleszczenie.md](08_zakleszczenie.md).
- **Brak limitu ważności pomiaru** – gdy `pvsim` przestanie wysyłać, system pracuje na ostatnich
  wartościach. Rozwiązanie: znacznik czasu przy pomiarze i `meas_ok = 0` po kilku sekundach ciszy.
- **UDP podpisane, ale nie szyfrowane** – pełne rozwiązanie: DTLS.
- **Logowanie przypisane do PID**, który podaje sam klient – inny proces tego samego użytkownika mógłby
  podać PID zalogowanej konsoli. Lepiej: losowy token sesji.
- **Pomiar DC spoza zakresu czujnika** (np. 1100 V) jest odrzucany jako błędny, więc P3 przechodzi w
  STANDBY, a nie w FAULT.
