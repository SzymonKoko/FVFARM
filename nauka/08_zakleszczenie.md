# 8. Zakleszczenie (deadlock)

## Teoria

Zakleszczenie – procesy czekają na siebie nawzajem i żaden nie może ruszyć.
A trzyma S1 i czeka na S2, B trzyma S2 i czeka na S1.

**Warunki Coffmana** (muszą zajść wszystkie cztery):

1. wzajemne wykluczanie – zasób ma naraz tylko jeden proces,
2. trzymanie i oczekiwanie – proces trzyma zasób i czeka na następny,
3. brak wywłaszczania – zasobu nie da się odebrać,
4. czekanie cykliczne – cykl „kto na kogo czeka”.

Żeby zapobiec, wystarczy złamać jeden z nich.

**Zagłodzenie** to co innego: system działa, ale jeden proces ciągle przegrywa i czeka.

## Gdzie u nas mogłoby wystąpić i jak zapobiegamy

### 1. Kolejność semaforów w buforze – [src/ring.c:17](../src/ring.c#L17)

Błędnie:
```c
sem_wait(&r->mutex);   // zajmij bufor
sem_wait(&r->empty);   // bufor pełny -> śpij, TRZYMAJĄC mutex
```
Konsument nie wejdzie po element (czeka na mutex), więc nikt nie zwolni miejsca.

U nas najpierw `empty`/`full` (nic nie trzymamy), dopiero potem krótki `mutex`, w którym nie ma
żadnego czekania. Łamiemy warunek „trzymanie i oczekiwanie”.

![Graf oczekiwania: zła kolejność semaforów tworzy cykl (zakleszczenie), kolejność z ring.c – nie](diagrams/zakleszczenie.svg)

### 2. Dwa zamki: `/pv_state` i `ring.mutex`

Nigdy nie trzymamy obu naraz. P1 najpierw kończy `ring_get()` (mutex bufora zwolniony), dopiero
potem robi `lock_state()` – [src/p1_sensors.c:15](../src/p1_sensors.c#L15) i
[src/p1_sensors.c:27](../src/p1_sensors.c#L27). Nie ma cyklu.

### 3. Jeden semafor na cały stan

Z jednym zasobem nie da się zbudować cyklu. Cena to mniejsza równoległość, ale sekcje są krótkie.

### 4. Brak czekania w sekcji krytycznej

W sekcjach są tylko przypisania. `send_event`, `printf` i reszta są **po** `unlock_state()`.
Dodatkowo `mq_send` zdarzeń ma `O_NONBLOCK`.

### 5. Proces zabity wewnątrz sekcji krytycznej

Jeśli proces dostanie `SIGKILL`, trzymając `/pv_state`, semafor nigdy nie zostanie zwolniony
i reszta systemu stanie. Dlatego zatrzymujemy procesy sygnałem `SIGTERM` z flagą: proces kończy
pętlę poza sekcją krytyczną.

Na `SIGKILL` nie mamy obrony – to **znane ograniczenie** (jest w dokumentacji Etapu II). Rozwiązanie:
zamiast semafora `pthread_mutex_t` w pamięci dzielonej z atrybutami `PTHREAD_PROCESS_SHARED` i
`PTHREAD_MUTEX_ROBUST`. Gdy właściciel zginie, następny `pthread_mutex_lock()` zwraca `EOWNERDEAD`,
proces naprawia stan i wywołuje `pthread_mutex_consistent()`. Semafor takiej informacji nie daje.

### 6. Producent zewnętrzny czeka z limitem czasu

`pvsim` nie jest częścią systemu – może działać dalej, gdy `pvfarm` się zamknie. Zwykły
`sem_wait(empty)` na pełnym buforze czekałby wtedy w nieskończoność (nikt już nie zwolni miejsca).
Dlatego `pvsim` używa `ring_put_timed()` (`sem_timedwait`, maks. 1 s) i sprawdza, czy nadzorca
żyje – [tools/pvsim.c:158](../tools/pvsim.c#L158). Szczegóły w
[05_producent_konsument.md](05_producent_konsument.md).

### Podsumowanie – zasady z dokumentacji Etapu II

1. W buforze najpierw `empty`/`full`, potem `mutex`.
2. Proces nigdy nie trzyma dwóch semaforów naraz.
3. Zdarzenia do P7 wysyłane po `unlock_state()` i bez blokowania (`O_NONBLOCK`).
4. `pvsim` czeka na miejsce z limitem czasu.
5. Handler sygnału tylko ustawia flagę; nadzorca niszczy semafory dopiero po `wait()` na wszystkie dzieci
   ([src/supervisor.c:128](../src/supervisor.c#L128)).

## Pytania

- *Warunki Coffmana?* – wykluczanie, trzymanie i oczekiwanie, brak wywłaszczania, czekanie cykliczne.
- *Czy u Was może wystąpić zakleszczenie?* – przy poprawnej kolejności nie: jeden zamek stanu, nigdy dwa zamki naraz, najpierw semafor zliczający, potem mutex. Ryzyko: `kill -9` procesu w sekcji krytycznej.
- *Jak to naprawić?* – robust mutex (`PTHREAD_MUTEX_ROBUST`): następny proces dostaje `EOWNERDEAD` i może przejąć zamek.
- *Co przy odwrotnej kolejności w buforze?* – zakleszczenie przy pełnym buforze.
