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

Producent – [tools/pvsim.c:137](../tools/pvsim.c#L137): `ring_put(&shm->ring, &f);`
Drugi producent – [src/p9_netgw.c:62](../src/p9_netgw.c#L62).
Konsument – [src/p1_sensors.c:15](../src/p1_sensors.c#L15): `if (ring_get(&shm->ring, &f) == -1) continue;`

**Dlaczego mutex jest potrzebny?** Producentów może być dwóch naraz (`pvsim` i P9). Bez mutexa obaj
mogliby odczytać ten sam `in` i zapisać komunikat w to samo miejsce.

**Dlaczego ta kolejność (`empty`, potem `mutex`)?** Odwrotnie przy pełnym buforze producent zająłby
mutex i zasnął na `empty`; konsument czekałby na mutex, żeby zwolnić miejsce – **zakleszczenie**.

## Drugi producent–konsument: kolejka zdarzeń

P1–P8 (producenci) → kolejka `/pv_events` → P7 (konsument). Tu bufor i synchronizację zapewnia
jądro – patrz [06_kolejki_komunikatow.md](06_kolejki_komunikatow.md).

## Pokaz

```bash
kill -STOP <pid P1>     # konsument zatrzymany -> bufor się zapełni, pvsim zaśnie na sem_wait(empty)
kill -CONT <pid P1>     # konsument rusza, producent też
```

## Pytania

- *Po co trzy semafory?* – `empty` i `full` liczą miejsca/elementy (czekanie bez marnowania CPU), `mutex` chroni indeksy.
- *Co, gdy producent jest szybszy?* – zapełni 16 miejsc i zaśnie, nic nie zostanie nadpisane.
- *Co, gdy bufor jest pusty?* – konsument śpi w `sem_wait(full)`.
