# 13. Mapa kodu – „który plik / która funkcja odpowiada za…?”

Na obronie padają pytania o **logikę i architekturę** oraz typu *„gdzie jest X?”*. Ta strona
odpowiada na drugi rodzaj pytań. Porządek jest taki sam jak w dokumentacji Etapu II, więc łatwo
przejść od zdania z dokumentacji do miejsca w kodzie.

## Jak szybko znaleźć cokolwiek

Kod ma prostą, powtarzalną budowę – wystarczy zapamiętać trzy zasady:

1. **Jeden proces = jeden plik = jedna funkcja `run_…()`.** Proces P*N* to plik
   `src/pN_nazwa.c` z funkcją `run_nazwa()`, np. P4 tracker → `src/p4_tracker.c` → `run_tracker()`.
   Na górze każdego pliku jest komentarz z regułami, które ten proces realizuje.
2. **Każda pętla `run_…()` ma ten sam układ:** czekaj na dane → skopiuj pod `lock_state()` →
   policz → zapisz pod `lock_state()` → wyślij zdarzenia (wzorzec w [00_architektura.md](00_architektura.md)).
3. **Wszystko wspólne jest w trzech miejscach:**

    - `include/pv.h` – progi, stany, nazwy obiektów IPC, struktura pamięci dzielonej,
    - `src/common.c` – tworzenie IPC, `lock_state()`, `set_cond()`, `notify_controllers()`,
      `send_event()`, sygnały, `held_for()`,
    - `src/ring.c` – bufor producent–konsument.

## Pliki

| Plik | Co robi | Główne funkcje |
|---|---|---|
| [src/supervisor.c](../src/supervisor.c) | nadzorca: `main()` programu `pvfarm` – tworzy IPC, `fork()`, restart, zamykanie | `main`, `start_process`, `collect_children` |
| [src/common.c](../src/common.c) | wspólne funkcje wszystkich procesów | `ipc_create`, `ipc_attach`, `ipc_destroy`, `lock_state`, `unlock_state`, `set_cond`, `notify_controllers`, `wait_for_data`, `setup_signals`, `send_event`, `held_for` |
| [src/ring.c](../src/ring.c) | bufor cykliczny czujników | `ring_put`, `ring_put_timed`, `ring_get` |
| [src/p1_sensors.c](../src/p1_sensors.c) | P1 – konsument bufora, sprawdza zakresy, publikuje pomiary | `run_sensors` |
| [src/p2_grid.c](../src/p2_grid.c) | P2 – kontrola sieci, stycznik GCB | `run_grid` |
| [src/p3_inverter.c](../src/p3_inverter.c) | P3 – automat stanów falowników A i B | `run_inverter` |
| [src/p4_tracker.c](../src/p4_tracker.c) | P4 – trackery, dzień/noc, wiatr | `run_tracker` |
| [src/p5_thermal.c](../src/p5_thermal.c) | P5 – wentylacja, poziom termiczny, temperatura paneli | `run_thermal` |
| [src/p6_energy.c](../src/p6_energy.c) | P6 – licznik energii co 1 s, zapis do pliku | `run_energy`, `save_energy` |
| [src/p7_alarm.c](../src/p7_alarm.c) | P7 – konsument kolejki zdarzeń, dziennik, sygnalizator alarmu | `run_alarm` |
| [src/p8_admin.c](../src/p8_admin.c) | P8 – logowanie i polecenia operatora | `run_admin`, `handle`, `check_password`, `parse_limit`, `cmd_status`, `cmd_ps`, `cmd_restart` |
| [src/p9_netgw.c](../src/p9_netgw.c) | P9 – bramka UDP, HMAC, ochrona przed replay | `run_netgw` |
| [tools/pvsim.c](../tools/pvsim.c) | symulator czujników (program zewnętrzny, producent) | `main`, `command`, `farm_alive`, `next_ts_us` |
| [tools/pvctl.c](../tools/pvctl.c) | konsola operatora | `main` |
| [tools/race_demo.c](../tools/race_demo.c) | pokaz data race | `main` |
| [include/pv.h](../include/pv.h) | definicje: progi, stany, `pv_shm_t`, komunikaty | – |
| [include/common.h](../include/common.h) | deklaracje funkcji z `common.c` i `ring.c` | – |

## Kto pisze, kto czyta – pola pamięci dzielonej

Definicja: [include/pv.h:119](../include/pv.h#L119) (`pv_shm_t`). Każde pole ma **jednego
piszącego**; wyjątkiem jest maska `cond` (pisze kilka procesów) – dlatego zmienia się ją tylko przez
`set_cond()` pod semaforem.

| Pole | Pisze | Czyta |
|---|---|---|
| `meas[]`, `meas_ok[]` | P1 | P2, P3, P4, P5, P6, P8 (`status`) |
| `mode` | P8 (`maintenance`), nadzorca (`SHUTDOWN`) | P2, P3, P4, `pvsim` |
| `admin_limit`, `ack_count` | P8 | P3 |
| `gcb` | P2 | P3, P6 |
| `daylight`, `trk` | P4 | P3 (`daylight`) |
| `fan`, `thermal_level` | P5 | P3 (`thermal_level`) |
| `inv[]`, `inv_limit[]` | P3 | P6 |
| `cond` | P1, P2, P3, P4, P5 (`set_cond`) | P7 |
| `alarm` | P7 | P8 (`status`) |
| `energy_wh`, `power_w` | P6 | P8 (`status`) |
| `proc[]` | nadzorca | P8 (`ps`, `restart`) |
| `notify[]`, `ring` | semafory – patrz [03_semafory.md](03_semafory.md), [05_producent_konsument.md](05_producent_konsument.md) | |

## Gdzie jest… – w kolejności dokumentacji Etapu II

### Aktorzy i obiekty

| Pytanie | Odpowiedź |
|---|---|
| zakresy czujników (0..1400 W/m², …) | tablica `SENSOR_INFO` – [src/common.c:20](../src/common.c#L20) |
| sprawdzenie zakresu pomiaru | P1 `run_sensors()` – [src/p1_sensors.c:21](../src/p1_sensors.c#L21) |
| progi algorytmu (50, 20, 18, 207, 900, 40…) | `#define` – [include/pv.h:30](../include/pv.h#L30) |
| stany obiektów (`INV_*`, `TRK_*`, `MODE_*`, `ALARM_*`) | `typedef enum` – [include/pv.h:87](../include/pv.h#L87) |
| bity przyczyn alarmu (`C_WIND`, `C_GRID_CRIT`…) | [include/pv.h:93](../include/pv.h#L93) |
| tablica procesów (nazwa, PID, stan, restarty) | `proc_info_t` – [include/pv.h:111](../include/pv.h#L111) |
| polecenia operatora | P8 `handle()` – [src/p8_admin.c:146](../src/p8_admin.c#L146) |
| scenariusze symulatora (`day`, `storm`, `dcfault`…) | `pvsim` `command()` – [tools/pvsim.c:63](../tools/pvsim.c#L63) |

### Algorytm

| Reguła | Gdzie |
|---|---|
| dzień `g > 50` przez 60 s / noc `g < 20` przez 300 s | P4 – [src/p4_tracker.c:28](../src/p4_tracker.c#L28) |
| „warunek trwa X sekund” | `held_for()` – [src/common.c:203](../src/common.c#L203) |
| wiatr > 18 → STOW, < 12 przez 600 s → powrót | P4 – [src/p4_tracker.c:39](../src/p4_tracker.c#L39) |
| wybór pozycji trackerów | P4 – [src/p4_tracker.c:49](../src/p4_tracker.c#L49) |
| sieć WARN / CRIT, stycznik | P2 – [src/p2_grid.c:28](../src/p2_grid.c#L28) |
| automat stanów falowników | P3 – [src/p3_inverter.c:47](../src/p3_inverter.c#L47) |
| `ack` – wyjście z FAULT | P3 – [src/p3_inverter.c:42](../src/p3_inverter.c#L42) (P8 tylko zwiększa `ack_count` – [src/p8_admin.c:189](../src/p8_admin.c#L189)) |
| przegrzanie → limit 50 % | P3 – [src/p3_inverter.c:41](../src/p3_inverter.c#L41) |
| wentylacja (histereza 40 / 35 °C) | P5 – [src/p5_thermal.c:25](../src/p5_thermal.c#L25) |
| poziom termiczny 70 / 80 °C, `tmod > 85` | P5 – [src/p5_thermal.c:29](../src/p5_thermal.c#L29) |
| wzór energii | P6 – [src/p6_energy.c:34](../src/p6_energy.c#L34) |
| zapis energii do pliku (co 30 s i na końcu) | P6 `save_energy()` – [src/p6_energy.c:10](../src/p6_energy.c#L10) |
| odczyt energii po starcie | nadzorca – [src/supervisor.c:102](../src/supervisor.c#L102) |
| poziom alarmu z maski | P7 – [src/p7_alarm.c:40](../src/p7_alarm.c#L40) |
| dziennik zdarzeń (`pvfarm_alarms.log`) | P7 – [src/p7_alarm.c:32](../src/p7_alarm.c#L32) |
| tryb serwisowy | P8 – [src/p8_admin.c:185](../src/p8_admin.c#L185) |
| limit mocy (z kontrolą argumentu) | P8 `parse_limit()` – [src/p8_admin.c:66](../src/p8_admin.c#L66) |

### Procesy i nadzorca

| Pytanie | Odpowiedź |
|---|---|
| gdzie `fork()` | `start_process()` – [src/supervisor.c:32](../src/supervisor.c#L32) |
| skąd dziecko wie, którą funkcję uruchomić | tablica wskaźników `FUNCS[]` – [src/supervisor.c:26](../src/supervisor.c#L26) |
| odbieranie zakończonych procesów, restart, limit 5 | `collect_children()` – [src/supervisor.c:55](../src/supervisor.c#L55) |
| pętla nadzorcy (co 1 s) | [src/supervisor.c:114](../src/supervisor.c#L114) |
| zamykanie systemu | [src/supervisor.c:119](../src/supervisor.c#L119) |
| restart procesu na polecenie | P8 `cmd_restart()` – [src/p8_admin.c:130](../src/p8_admin.c#L130) |
| `shutdown` z konsoli | P8 – [src/p8_admin.c:197](../src/p8_admin.c#L197) (SIGTERM do nadzorcy) |

### Komunikacja i synchronizacja

| Pytanie | Odpowiedź |
|---|---|
| tworzenie pamięci, semaforów, kolejek | `ipc_create()` – [src/common.c:34](../src/common.c#L34) |
| dołączenie `pvsim` do pamięci | `ipc_attach()` – [src/common.c:82](../src/common.c#L82) |
| usuwanie obiektów IPC | `ipc_destroy()` – [src/common.c:93](../src/common.c#L93) |
| sekcja krytyczna | `lock_state()` / `unlock_state()` – [src/common.c:111](../src/common.c#L111) |
| zmiana maski przyczyn | `set_cond()` – [src/common.c:123](../src/common.c#L123) |
| budzenie sterowników | `notify_controllers()` / `wait_for_data()` – [src/common.c:131](../src/common.c#L131) |
| bufor: wstawianie / pobieranie | `ring_put()` [src/ring.c:17](../src/ring.c#L17), `ring_get()` [src/ring.c:59](../src/ring.c#L59) |
| wstawianie z limitem czasu (`pvsim`) | `ring_put_timed()` – [src/ring.c:38](../src/ring.c#L38) |
| wysyłanie zdarzeń (`O_NONBLOCK`, priorytet) | `send_event()` – [src/common.c:182](../src/common.c#L182) |
| odbiór zdarzeń z limitem 0,5 s | P7 – [src/p7_alarm.c:29](../src/p7_alarm.c#L29) |
| kolejka odpowiedzi konsoli | `pvctl` – [tools/pvctl.c:22](../tools/pvctl.c#L22), odpowiedź `reply()` – [src/p8_admin.c:25](../src/p8_admin.c#L25) |
| obsługa sygnałów | `setup_signals()`, `on_signal()` – [src/common.c:147](../src/common.c#L147) |
| stan bezpieczny po SIGTERM | koniec każdej `run_…()`, np. P2 – [src/p2_grid.c:52](../src/p2_grid.c#L52) |

### Problemy współbieżności (Etap II, punkty a–d)

| Problem | Rozwiązanie w kodzie |
|---|---|
| a) maska przyczyn | `set_cond()` zawsze między `lock_state()` a `unlock_state()` – [src/common.c:123](../src/common.c#L123) |
| b) niespójny odczyt pomiarów | kopia wszystkich potrzebnych pól w jednej sekcji, np. P3 – [src/p3_inverter.c:27](../src/p3_inverter.c#L27) |
| c) dwóch producentów w buforze | `ring.mutex` w `ring_put()` – [src/ring.c:17](../src/ring.c#L17) |
| d) licznik energii a `status` | P6 zwiększa pod semaforem [src/p6_energy.c:27](../src/p6_energy.c#L27); P8 kopiuje cały stan pod semaforem [src/p8_admin.c:96](../src/p8_admin.c#L96) |
| pokaz data race | `race_demo` – [tools/race_demo.c:38](../tools/race_demo.c#L38) |
| kolejność semaforów w buforze | [src/ring.c:17](../src/ring.c#L17) |
| `pvsim` nie wisi po zamknięciu systemu | `ring_put_timed()` + `farm_alive()` – [tools/pvsim.c:158](../tools/pvsim.c#L158) |

### Zabezpieczenia

| Pytanie | Odpowiedź |
|---|---|
| sprawdzanie hasła (`crypt`) | `check_password()` – [src/p8_admin.c:44](../src/p8_admin.c#L44) |
| logowanie, opóźnienie po błędnym haśle | P8 `handle()` – [src/p8_admin.c:153](../src/p8_admin.c#L153) |
| blokada poleceń bez logowania | [src/p8_admin.c:164](../src/p8_admin.c#L164) |
| hasło bez echa | `getpass()` – [tools/pvctl.c:43](../tools/pvctl.c#L43) |
| podpis HMAC pakietu | `pvsim` – [tools/pvsim.c:155](../tools/pvsim.c#L155) |
| sprawdzenie podpisu | P9 – [src/p9_netgw.c:62](../src/p9_netgw.c#L62) |
| ochrona przed replay | P9 – [src/p9_netgw.c:74](../src/p9_netgw.c#L74), znacznik – [tools/pvsim.c:36](../tools/pvsim.c#L36) |
| prawa 0600 | `ipc_create()` – [src/common.c:43](../src/common.c#L43) |

## Ćwiczenie przed obroną

Zakryj prawą kolumnę i odpowiadaj na głos: *plik → funkcja → co tam się dzieje*. Potem otwórz plik
i znajdź to miejsce w mniej niż 10 sekund (Ctrl+F po nazwie funkcji `run_…`, `ring_…`, `cmd_…`).
