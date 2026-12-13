# 5. Producent–konsument

## Teoria

Producent tworzy dane, konsument je zużywa, między nimi bufor o pojemności N:

1. konsument nie może brać z pustego bufora,
2. producent nie może pisać do pełnego (nie nadpisuje danych),
3. operacje na buforze nie mogą się przeplatać.

Klasyczne rozwiązanie – trzy semafory:

```
PRODUCENT                      KONSUMENT
sem_wait(empty)                sem_wait(full)
sem_wait(mutex)                sem_wait(mutex)
  buf[in] = x; in++              x = buf[out]; out++
sem_post(mutex)                sem_post(mutex)
sem_post(full)                 sem_post(empty)
```

**Bufor cykliczny:** tablica N elementów, indeksy `in` i `out` zawijane modulo N.

Zaleta względem „jednej zmiennej w pamięci”: **żaden komunikat nie ginie**, konsument dostaje
wszystkie po kolei, a nikt nie czeka aktywnie.

## W projekcie

![Bufor cykliczny 16 miejsc w /pv_shm: producenci piszą pod in, P1 czyta spod out; semafory liczą wolne i zajęte miejsca](diagrams/bufor_cykliczny.svg)

Bufor – [include/pv.h:76](../include/pv.h#L76):

```c
#define RING_SIZE 16

typedef struct {
    sem_t mutex;             /* binarny (1): wyłączny dostęp do bufora   */
    sem_t empty;             /* zliczający (16): liczba wolnych miejsc   */
    sem_t full;              /* zliczający (0): liczba elementów         */
    int   in;                /* indeks zapisu (producent)                */
    int   out;               /* indeks odczytu (konsument)               */
    sensor_frame_t buf[RING_SIZE];
} ring_t;
```

Implementacja – [src/ring.c:17](../src/ring.c#L17):

```c
int ring_put(ring_t *r, const sensor_frame_t *f)
{
    if (sem_wait(&r->empty) == -1)          /* czekaj na wolne miejsce     */
        return -1;                          /* przerwane sygnałem          */
    while (sem_wait(&r->mutex) == -1 && errno == EINTR)
        ;                                   /* wejście do sekcji krytycznej */

    r->buf[r->in] = *f;
    r->in = (r->in + 1) % RING_SIZE;

    sem_post(&r->mutex);                    /* wyjście z sekcji krytycznej */
    sem_post(&r->full);                     /* +1 element                  */
    return 0;
}

int ring_get(ring_t *r, sensor_frame_t *f)
{
    if (sem_wait(&r->full) == -1)           /* czekaj na element           */
        return -1;
    while (sem_wait(&r->mutex) == -1 && errno == EINTR)
        ;

    *f = r->buf[r->out];
    r->out = (r->out + 1) % RING_SIZE;

    sem_post(&r->mutex);
    sem_post(&r->empty);                    /* +1 wolne miejsce            */
    return 0;
}
```

Producent – [tools/pvsim.c:158](../tools/pvsim.c#L158): `ring_put_timed(&shm->ring, &f, 1000)` (z limitem czasu – patrz niżej)
Drugi producent – [src/p9_netgw.c:86](../src/p9_netgw.c#L86).
Konsument – [src/p1_sensors.c:15](../src/p1_sensors.c#L15): `if (ring_get(&shm->ring, &f) == -1) continue;`

**Dlaczego mutex jest potrzebny?** Producentów może być dwóch naraz (`pvsim` i P9). Bez mutexa obaj
mogliby odczytać ten sam `in` i zapisać komunikat w to samo miejsce.

**Dlaczego ta kolejność (`empty`, potem `mutex`)?** Odwrotnie przy pełnym buforze producent zająłby
mutex i zasnął na `empty`; konsument czekałby na mutex, żeby zwolnić miejsce – **zakleszczenie**.

**Producent z limitem czasu (`ring_put_timed`).** `pvsim` jest programem zewnętrznym – gdy P1
nie żyje albo cały `pvfarm` został zamknięty, bufor zostaje pełny na zawsze i zwykły
`sem_wait(empty)` zawiesiłby symulator. Dlatego `pvsim` używa wersji z limitem czasu –
[src/ring.c:38](../src/ring.c#L38):

```c
clock_gettime(CLOCK_REALTIME, &t);              /* sem_timedwait: czas bezwzględny */
t.tv_sec  += ms / 1000;
...
if (sem_timedwait(&r->empty, &t) == -1)         /* ETIMEDOUT lub EINTR */
    return -1;
```

Reszta jest taka sama jak w `ring_put()`. `sem_timedwait` przyjmuje **czas bezwzględny** (godzinę,
do której czekać), a nie „ile sekund”, dlatego najpierw doliczamy `ms` do aktualnego zegara.

Po przekroczeniu czasu `pvsim` sprawdza, czy system działa – [tools/pvsim.c:29](../tools/pvsim.c#L29)
(`shm->mode != MODE_SHUTDOWN` i `kill(supervisor_pid, 0)`, czyli „czy nadzorca istnieje”): jeśli nie –
kończy pracę, jeśli tak – pomija cykl i dalej przyjmuje polecenia z klawiatury. P9 (część systemu)
zostaje przy zwykłym `ring_put()` – przerywa go SIGTERM.

## Drugi producent–konsument: kolejka zdarzeń

P1–P8 (producenci) → kolejka `/pv_events` → P7 (konsument). Tu bufor i synchronizację zapewnia
jądro – patrz [06_kolejki_komunikatow.md](06_kolejki_komunikatow.md).

## Pokaz

```bash
kill -STOP <pid P1>     # konsument zatrzymany -> bufor się zapełni; pvsim co 1 s: "bufor pełny - P1 nie odbiera"
kill -CONT <pid P1>     # konsument rusza, producent też
```

## Pytania

- *Po co trzy semafory?* – `empty` i `full` liczą miejsca/elementy (czekanie bez marnowania CPU), `mutex` chroni indeksy.
- *Co, gdy producent jest szybszy?* – zapełni 16 miejsc i zaśnie, nic nie zostanie nadpisane.
- *Co, gdy konsument w ogóle nie odbiera?* – `pvsim` czeka maks. 1 s (`sem_timedwait`), potem pomija cykl albo kończy pracę, gdy `pvfarm` nie działa.
- *Co, gdy bufor jest pusty?* – konsument śpi w `sem_wait(full)`.
