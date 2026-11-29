# 0. Architektura

Program `pvfarm` (nadzorca) tworzy obiekty IPC i przez `fork()` uruchamia procesy P1–P8
(z opcją `-u` także P9). Procesy:
- dzielą **stan** w pamięci dzielonej chronionej **semaforem**,
- przekazują **komunikaty czujników** przez bufor producent–konsument,
- wysyłają **zdarzenia** i **polecenia** kolejkami komunikatów,
- są zatrzymywane / restartowane **sygnałami**.

Czujniki symuluje osobny program `pvsim` – to „otoczenie”, nie część systemu.

```
  pvsim (producent) ──ring_put──┐                          pamięć dzielona /pv_shm
  pvsim -u ──UDP+HMAC──▶ P9 ────┤                    ┌─────────────────────────────┐
                                ▼                    │ meas[], gcb, inv[], trk,    │
                     bufor cykliczny (16)            │ fan, alarm, cond, energy,   │
                                │ ring_get           │ tablica procesów            │
                                ▼                    │  (semafor /pv_state)        │
                       P1 sensors (konsument) ──────▶└─────────────────────────────┘
                                │ sem_post(notify)       ▲ odczyt/zapis
                                ▼                        │
            P2 grid   P3 inverter   P4 tracker   P5 thermal   P6 energy (co 1 s)
                                │ mq_send /pv_events
                                ▼
                          P7 alarm (konsument zdarzeń)

  pvctl ──/pv_cmd──▶ P8 admin ──/pv_reply_<pid>──▶ pvctl
                       │ kill(SIGTERM): restart procesu / zatrzymanie systemu
                       ▼
                  nadzorca: fork(), waitpid(), restart, sprzątanie IPC
```

## Nazwy obiektów IPC – [include/pv.h:16](../include/pv.h#L16)

```c
#define SHM_NAME      "/pv_shm"       /* pamięć dzielona                         */
#define SEM_STATE     "/pv_state"     /* semafor nazwany chroniący stan systemu  */
#define MQ_EVENTS     "/pv_events"    /* kolejka zdarzeń:   P1..P8 -> P7 alarm   */
#define MQ_CMD        "/pv_cmd"       /* kolejka poleceń:   pvctl  -> P8 admin   */
#define MQ_REPLY_FMT  "/pv_reply_%d"  /* kolejka odpowiedzi: P8 -> pvctl (pid)   */
```

W trakcie pracy: `ls -l /dev/shm /dev/mqueue`.

## Wzorzec pętli sterownika (P2–P5)

Wszystkie sterowniki wyglądają tak samo – [src/p2_grid.c:16](../src/p2_grid.c#L16):

```c
while (!stop_flag) {                  // stop_flag ustawia sygnał SIGTERM
    wait_for_data(P_GRID);            // śpij na semaforze, aż P1 opublikuje dane
    lock_state();                     // 1. odczyt wspólnych danych (krótko)
    ...
    unlock_state();
    /* 2. obliczenia na kopiach lokalnych - poza sekcją krytyczną */
    lock_state();                     // 3. zapis wyników (krótko)
    ...
    unlock_state();
    send_event(...);                  // 4. zdarzenia do P7
}
/* przy wyjściu: stan bezpieczny (np. gcb = 0) */
```

## Przepływ jednego komunikatu (wiatr 25 m/s)

1. `pvsim` → `ring_put_timed()` wstawia `{S_WIND, 25}` do bufora ([tools/pvsim.c:158](../tools/pvsim.c#L158)).
2. P1 → `ring_get()`, zakres OK → pod semaforem `meas[S_WIND] = 25` → `notify_controllers()` ([src/p1_sensors.c:27](../src/p1_sensors.c#L27)).
3. P4 budzi się, widzi `wind > 18` → `trk = STOW`, bit `C_WIND`, zdarzenie WARN ([src/p4_tracker.c:38](../src/p4_tracker.c#L38)).
4. P7 odbiera zdarzenie z kolejki, wypisuje je; z maski `cond` wylicza alarm WARN ([src/p7_alarm.c:38](../src/p7_alarm.c#L38)).

## Decyzje do obrony

- **Procesy zamiast wątków** – przedmiot dotyczy IPC; procesy mają osobną pamięć, więc wspólne jest
  tylko to, co jawnie leży w pamięci dzielonej; nadzorca może zrestartować pojedynczy proces.
- **Jeden semafor na cały stan** – prosto i bez ryzyka zakleszczenia; sekcje są bardzo krótkie.
- **Stan w pamięci, zdarzenia w kolejce** – pomiar to „aktualna wartość” (nadpisywana), zdarzenie to
  wiadomość, która nie może zginąć.
- **Gotowe biblioteki** do kryptografii (OpenSSL, libcrypt) – nie piszemy własnych algorytmów.
