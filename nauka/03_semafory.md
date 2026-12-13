# 3. Semafory POSIX

## Teoria

Semafor = licznik ≥ 0 z dwiema **niepodzielnymi** operacjami:

| Operacja | Działanie |
|---|---|
| `sem_wait(s)` (P) | jeśli `s > 0` → `s--`; jeśli `s == 0` → proces **śpi**, aż ktoś zrobi `sem_post` |
| `sem_post(s)` (V) | `s++`, budzi czekający proces |
| `sem_trywait(s)` | jak `sem_wait`, ale nie czeka (błąd, gdy 0) |
| `sem_timedwait(s, t)` | czeka najwyżej do chwili `t` |

Zastosowania:

- **binarny** (start 1) – mutex, chroni sekcję krytyczną,
- **zliczający** (start N) – liczy zasoby (wolne miejsca w buforze),
- **sygnalizacyjny** (start 0) – jeden proces czeka, drugi go budzi.

Rodzaje POSIX:

| | nazwany | nienazwany |
|---|---|---|
| tworzenie | `sem_open("/nazwa", O_CREAT, 0600, wartość)` | `sem_init(&s, 1, wartość)` |
| gdzie | `/dev/shm/sem.nazwa` | w pamięci dzielonej (drugi argument 1 = między procesami) |
| usuwanie | `sem_close` + `sem_unlink` | `sem_destroy` |

W projekcie są oba rodzaje i wszystkie trzy zastosowania.

## W projekcie

### Semafor nazwany – sekcja krytyczna stanu

Tworzenie – [src/common.c:65](../src/common.c#L65):

```c
state_sem = sem_open(SEM_STATE, O_CREAT, 0600, 1);
```

Użycie – [src/common.c:111](../src/common.c#L111):

```c
void lock_state(void)
{
    /* sem_wait może zostać przerwany sygnałem (EINTR) - wtedy próbujemy ponownie */
    while (sem_wait(state_sem) == -1 && errno == EINTR)
        ;
}

void unlock_state(void)
{
    sem_post(state_sem);
}
```

### Semafory nienazwane w pamięci dzielonej – [src/common.c:57](../src/common.c#L57)

```c
/* 2. semafory NIENAZWANE w pamięci dzielonej (pshared = 1 -> między procesami) */
sem_init(&shm->ring.mutex, 1, 1);
sem_init(&shm->ring.empty, 1, RING_SIZE);
sem_init(&shm->ring.full,  1, 0);
for (int i = 0; i < P_COUNT; i++)
    sem_init(&shm->notify[i], 1, 0);
```

| Semafor | Start | Rola |
|---|---|---|
| `ring.mutex` | 1 | binarny – wyłączny dostęp do bufora |
| `ring.empty` | 16 | zliczający – wolne miejsca |
| `ring.full` | 0 | zliczający – elementy do odczytu |
| `notify[i]` | 0 | sygnalizacyjny – „są nowe dane” |

### Semafor jako sygnał – [src/common.c:131](../src/common.c#L131)

```c
void notify_controllers(void)
{
    sem_post(&shm->notify[P_GRID]);
    sem_post(&shm->notify[P_INVERTER]);
    sem_post(&shm->notify[P_TRACKER]);
    sem_post(&shm->notify[P_THERMAL]);
}

void wait_for_data(int id)
{
    sem_wait(&shm->notify[id]);                    /* śpij do nowych danych (lub sygnału) */
    while (sem_trywait(&shm->notify[id]) == 0)     /* pomiń nadmiarowe powiadomienia      */
        ;
}
```

Sterownik nie sprawdza w kółko „czy coś się zmieniło” (to marnowałoby procesor), tylko śpi na
semaforze. P1 po każdym pomiarze robi `sem_post` i go budzi. `sem_trywait` w pętli zeruje licznik –
po kilku pomiarach wystarczy obudzić się raz.

![Semafory sygnalizacyjne: P1 robi sem_post, każdy sterownik śpi w sem_wait na swoim semaforze](diagrams/semafory_notify.svg)

## Semafor a mutex

Mutex ma właściciela – odblokować go może tylko ten, kto zablokował. Semafor nie: `sem_post` może
zrobić każdy proces, dlatego nadaje się też do sygnalizacji (`notify`, `full`, `empty`).

## Pytania

- *Co się dzieje w `sem_wait`, gdy wartość = 0?* – proces zasypia (stan oczekujący, nie zużywa CPU).
- *Co oznacza drugi argument `sem_init` = 1?* – semafor współdzielony przez procesy; musi leżeć w pamięci dzielonej.
- *Po co pętla z `EINTR` w `lock_state`?* – sygnał może przerwać `sem_wait`; do sekcji krytycznej musimy jednak wejść, więc próbujemy ponownie.
- *Nazwany czy nienazwany?* – nazwany jest dostępny po nazwie dla każdego procesu; nienazwany leży razem z danymi, które chroni (bufor).
