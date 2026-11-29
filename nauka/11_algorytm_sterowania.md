# 11. Algorytm sterowania

## Trzy techniki

### Automat stanów – falownik, [src/p3_inverter.c:47](../src/p3_inverter.c#L47)

```c
int fault = valid[x] && (vdc[x] > VDC_MAX || idc[x] > IDC_MAX);

if (fault)                                    nst[x] = INV_FAULT;
else if (st[x] == INV_FAULT && !ack_pressed)  nst[x] = INV_FAULT;
else if (st[x] == INV_FAULT)                  nst[x] = INV_STANDBY;
else if (mode != MODE_RUN || thermal == 2)    nst[x] = INV_OFF;
else if (!gcb || !day || !valid[x] || vdc[x] < VDC_MIN) nst[x] = INV_STANDBY;
else if (limit < 100)                         nst[x] = INV_LIMITED;
else                                          nst[x] = INV_MPPT;
```

Kolejność warunków = priorytet: najpierw awaria i bezpieczeństwo, na końcu normalna praca.

```
 FAULT ──ack (przyczyna ustąpiła)──▶ STANDBY ◀── gcb=0 / noc / vdc<150
   ▲                                    │ ▲
   │ vdc>900 / idc>14                   ▼ │
   └──────────────── MPPT ◀──▶ LIMITED (limit<100 lub tinv>70)
                       │
                       └──▶ OFF (serwis / shutdown / tinv>80)
```

### Histereza – wentylator, [src/p5_thermal.c:24](../src/p5_thermal.c#L24)

```c
int new_fan = fan;                     /* histereza: między 35 a 40 bez zmian */
if (tinv > FAN_ON_T)  new_fan = 1;
if (tinv < FAN_OFF_T) new_fan = 0;
```

Bez histerezy przy ~40 °C wentylator przełączałby się kilka razy na sekundę.
To samo dla wiatru: STOW > 18 m/s, powrót < 12 m/s.

### Timer „przez N sekund” – [src/common.c:203](../src/common.c#L203)

```c
int held_for(hold_t *h, int condition, int seconds)
{
    if (!condition) {                 /* warunek przerwany - liczymy od nowa */
        h->active = 0;
        return 0;
    }
    if (!h->active) {                 /* warunek właśnie zaczął być spełniony */
        h->active = 1;
        h->since  = time(NULL);
    }
    return time(NULL) - h->since >= seconds / shm->time_scale;
}
```

Realizuje „g > 50 przez 60 s”, „sieć w normie przez 60 s”, „wiatr < 12 przez 600 s”. Każde
przerwanie warunku zeruje odliczanie – chmura nie przełączy farmy w tryb nocny.
`time_scale` (opcja `-t`) skraca czasy na pokaz.

## Reguły z tematu → kod

| Reguła | Kod |
|---|---|
| dzień / noc | [src/p4_tracker.c:28](../src/p4_tracker.c#L28) |
| wiatr > 18 → STOW, < 12 przez 600 s → powrót | [src/p4_tracker.c:38](../src/p4_tracker.c#L38) |
| sieć WARN / CRIT, 60 s normy → GCB | [src/p2_grid.c:28](../src/p2_grid.c#L28) |
| falowniki: FAULT, ack, OFF, STANDBY, LIMITED | [src/p3_inverter.c:41](../src/p3_inverter.c#L41) |
| wentylacja, 70 / 80 °C, tmod > 85 | [src/p5_thermal.c:24](../src/p5_thermal.c#L24) |
| licznik energii | [src/p6_energy.c:24](../src/p6_energy.c#L24) |
| poziom alarmu | [src/p7_alarm.c:37](../src/p7_alarm.c#L37) |
| limit, serwis, ack, shutdown | [src/p8_admin.c:162](../src/p8_admin.c#L162) |

## Licznik energii – [src/p6_energy.c:24](../src/p6_energy.c#L24)

```c
while (!stop_flag) {
    sleep(1);
    lock_state();
    ...
        p += vdc * idc * EFFICIENCY * shm->inv_limit[x] / 100.0;
    ...
    shm->energy_wh += p / 3600.0;          /* [W] * 1 s / 3600 = [Wh] */
```

Wartość tylko rośnie, zapis do pliku co 30 s i przy zamknięciu.

## Alarm – [src/p7_alarm.c:37](../src/p7_alarm.c#L37)

```c
alarm_t now = (cond & C_CRIT_MASK) ? ALARM_CRIT : (cond ? ALARM_WARN : ALARM_NONE);
```

Każdy proces ustawia w masce `cond` bity swoich aktywnych przyczyn. Awaria falownika trwa (bit
ustawiony) do polecenia `ack`, więc alarm CRIT też trwa do potwierdzenia.

## Stany bezpieczne

| Sytuacja | Reakcja |
|---|---|
| start systemu | trackery STOW, falowniki OFF, stycznik otwarty |
| zły pomiar wiatru | STOW |
| zły pomiar sieci | stycznik otwarty |
| zakończenie procesu | jego obiekt w stan bezpieczny (GCB = 0, falowniki OFF, STOW, wentylacja OFF) |
