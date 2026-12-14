# Dokumentacja projektu

**Tytuł:** Farma fotowoltaiczna (PV farm control)

**Identyfikator grupy:** L1

**Skład grupy:** Szymon Koko, Maciej Janaszkiewicz, Arkadiusz Gajda

## 1. Opis problemu

System sterowania małą farmą fotowoltaiczną podłączoną do sieci: dwa pola paneli (stringi A i B)
na trackerach, dwa falowniki w kontenerze z wentylacją, stycznik przyłączeniowy (GCB). W dzień
falowniki produkują, a trackery śledzą słońce; w nocy produkcja jest wyłączona, trackery w pozycji
nocnej. Silny wiatr → pozycja bezpieczna. Sieć poza zakresem → odłączenie farmy. Przegrzanie
kontenera → wentylacja, potem ograniczenie mocy lub wyłączenie falowników. System liczy energię
i sygnalizuje alarmy. Administrator może ograniczać moc, włączać tryb serwisowy i zatrzymać system.

## 2. Aktorzy (komunikaty)

| Aktor | Symbol | Zakres |
|---|---|---|
| pyranometr | `g` | 0..1400 W/m² |
| temperatura paneli | `tmod` | −30..90 °C |
| anemometr | `wind` | 0..40 m/s |
| napięcie sieci | `vgrid` | 0..300 V |
| częstotliwość sieci | `fgrid` | 45..55 Hz |
| napięcie DC A / B | `vdca`, `vdcb` | 0..1000 V |
| prąd DC A / B | `idca`, `idcb` | 0..15 A |
| temperatura kontenera | `tinv` | −30..90 °C |
| operator | – | `login`, `status`, `ps`, `limit <0..100>`, `maintenance on/off`, `ack`, `restart <proces>`, `shutdown` |

## 3. Obiekty (stany)

| Obiekt | Stany | Zmienia |
|---|---|---|
| stycznik GCB | {otwarty, zamknięty} | P2 |
| falownik A, B | {OFF, STANDBY, MPPT, LIMITED, FAULT} | P3 |
| trackery | {TRACKING, STOW, NIGHT} | P4 |
| wentylacja | {ON, OFF} | P5 |
| licznik energii [Wh] | tylko rośnie | P6 |
| sygnalizator alarmu | {NONE, WARN, CRIT} | P7 |
| tryb systemu | {RUN, MAINTENANCE, SHUTDOWN} | P8 / nadzorca |

## 4. Algorytm

- `g > 50` przez 60 s (tryb RUN) → dzień, `trk=TRACKING`, falowniki → MPPT
- `g < 20` przez 300 s → noc, falowniki STANDBY, `trk=NIGHT`
- `wind > 18` → `trk=STOW`, WARN; `wind < 12` przez 600 s → powrót
- `vgrid ∉ [207..253]` lub `fgrid ∉ [49.5..50.5]` → `gcb=0`, falowniki STANDBY, WARN
- `vgrid ∉ [184..264]` lub `fgrid ∉ [47.5..51.5]` → CRIT
- sieć w normie przez 60 s → `gcb=1`
- `vdcX > 900` lub `idcX > 14` → `invX=FAULT`, CRIT; `vdcX < 150` → STANDBY
- `limit N` (<100) → LIMITED N %, `limit 100` → MPPT
- `ack` po ustąpieniu przyczyny → FAULT → STANDBY (a dalej normalnie), alarm gaśnie
- `tinv > 40` → wentylacja ON, `tinv < 35` → OFF
- `tinv > 70` → LIMITED 50 %, WARN; `tinv > 80` → falowniki OFF, CRIT; `tmod > 85` → WARN
- co 1 s: `energy += (vdcA·idcA + vdcB·idcB) · 0.97 / 3600` gdy `gcb=1` i falownik produkuje
- `maintenance on` → falowniki OFF, `gcb=0`, `trk=STOW`; `off` → RUN
- `shutdown` → falowniki OFF, `gcb=0`, `trk=STOW`, wentylacja OFF, zapis energii, koniec procesów

Alarm = najwyższy poziom spośród aktywnych przyczyn (maska bitów `cond`). Opcja `-t N` skraca czasy
„przez X s” N razy (na potrzeby pokazu).

## 5. Współbieżność

### Procesy

| Proces | Zadanie | Mechanizmy |
|---|---|---|
| nadzorca | tworzy IPC, `fork()`, `waitpid()`, restart, sprzątanie | shm, semafory, sygnały |
| P1 sensors | **konsument** komunikatów czujników, sprawdzanie zakresów | bufor + semafory |
| P2 grid | stycznik GCB | shm, semafor |
| P3 inverter | falowniki | shm, semafor |
| P4 tracker | trackery, dzień/noc | shm, semafor |
| P5 thermal | wentylacja | shm, semafor |
| P6 energy | licznik energii co 1 s | shm, semafor |
| P7 alarm | **konsument** zdarzeń, sygnalizator | kolejka komunikatów |
| P8 admin | polecenia operatora | kolejki, sygnały |
| P9 netgw (opcja) | UDP → bufor (**producent**) | gniazdo, OpenSSL |
| pvsim (zewn.) | symulacja czujników (**producent**) | bufor |
| pvctl (zewn.) | konsola operatora | kolejki |

### Wymiana danych

| Dane | Mechanizm | Dostęp |
|---|---|---|
| komunikaty czujników | bufor cykliczny w shm, semafory `mutex/empty/full` | producent zapis, konsument odczyt, wyłączny |
| pomiary, stany, tryb, alarm, tablica procesów | struktura w shm, semafor nazwany `/pv_state` | jeden pisarz na pole, wielu czytelników, wyłączny |
| „są nowe dane” | semafory `notify[]` | P1 → P2..P5 |
| zdarzenia | kolejka `/pv_events` | P1..P8 → P7 |
| polecenia / odpowiedzi | kolejki `/pv_cmd`, `/pv_reply_<pid>` | pvctl ↔ P8 |
| zatrzymanie, restart | sygnał `SIGTERM` | nadzorca, P8 |

### Możliwe problemy i rozwiązania

| Problem | Gdzie | Rozwiązanie |
|---|---|---|
| data race | jednoczesny zapis/odczyt pól shm, maska `cond` (`|=` z kilku procesów), indeksy bufora | sekcja krytyczna: semafor binarny `/pv_state`, `ring.mutex`; demonstracja `race_demo` |
| przepełniony / pusty bufor | producent szybszy niż konsument | semafory zliczające `empty`, `full` |
| zakleszczenie | zła kolejność semaforów w buforze; dwa zamki; `pvsim` na pełnym buforze po zamknięciu systemu | najpierw `empty/full`, potem `mutex`; nigdy dwóch zamków naraz; zdarzenia po `unlock_state()`; `pvsim` czeka z limitem czasu (`sem_timedwait`) |
| proces zabity w sekcji krytycznej | `kill -9` | zatrzymanie przez `SIGTERM` + flagę – proces kończy pętlę poza sekcją |
| zombie | zakończone dziecko | `waitpid(WNOHANG)` co sekundę |
| zablokowanie sterownika na pełnej kolejce | `mq_send` | `O_NONBLOCK` |

## 6. Konfiguracja sieciowa (opcja)

`pvfarm -u` uruchamia P9, który słucha na UDP `0.0.0.0:5555`. `pvsim -u <IP>` wysyła co 0,5 s
10 datagramów (po jednym na czujnik): `sensor`, `ts_us` (znacznik czasu, htobe64), `value` (htonl), `mac[32]`.
UDP – bo pomiary są cykliczne: zgubiony pakiet zastąpi kolejny, a brak retransmisji daje małe opóźnienie.

## 7. Zabezpieczenia (opcja)

- Hasło administratora: plik `pvfarm.cred` w formacie `/etc/shadow` – `admin:$6$sól$hash`
  (SHA-512-crypt z losową solą), tworzony `openssl passwd -6`, sprawdzany funkcją `crypt()`.
  Błędne hasło → zdarzenie WARN i 1 s opóźnienia. Polecenia tylko po zalogowaniu.
- Pakiety UDP podpisane HMAC-SHA256 (OpenSSL `HMAC()`), klucz 256-bit z `openssl rand`,
  porównanie `CRYPTO_memcmp`. Pakiety podrobione/zmienione są odrzucane.
- Ochrona przed powtórzeniem (replay): podpisany znacznik czasu `ts_us`; P9 odrzuca pakiety
  nie nowsze od ostatnio przyjętego oraz starsze/nowsze niż 2 s od swojego zegara.
- Obiekty IPC i pliki z prawami 0600.
- Ograniczenia: UDP nie jest szyfrowany (pełne rozwiązanie: DTLS); wymagane zsynchronizowane zegary (±2 s).

## 8. Ograniczenia

- Jeśli proces zginie (`kill -9`) w trakcie trzymania `/pv_state`, semafor zostanie zajęty i system
  stanie. Rozwiązaniem byłby `pthread_mutex` z atrybutem `PTHREAD_MUTEX_ROBUST`.
- Gdy symulator przestanie wysyłać dane, system pracuje na ostatnich pomiarach (brak limitu czasu
  ważności pomiaru).
- Pakiety UDP są podpisane, ale nie szyfrowane (pełne rozwiązanie: DTLS).
