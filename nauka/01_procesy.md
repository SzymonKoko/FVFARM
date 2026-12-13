# 1. Procesy – fork, waitpid, zombie, tablica procesów

## Teoria

**Proces** = uruchomiony program z własną pamięcią i numerem PID. Stany procesu w jądrze:
gotowy, wykonywany, **oczekujący** (np. w `sem_wait`), **zombie** (zakończony, czeka na odczyt
kodu wyjścia przez rodzica). W `ps`: `R`, `S`, `Z`.

**`fork()`** tworzy kopię procesu i zwraca:

- w rodzicu: PID dziecka,
- w dziecku: 0,
- przy błędzie: −1.

Dziecko dostaje kopię pamięci rodzica, ale pamięć zmapowana z `MAP_SHARED` (nasza pamięć dzielona)
jest **wspólna** – dlatego nadzorca tworzy ją przed `fork()`.

**`waitpid()`** odbiera kod wyjścia zakończonego dziecka. Bez tego dziecko zostaje **zombie**.

![Cykl życia procesu w projekcie: fork → praca → zombie → waitpid → restart (maks. 5 razy)](diagrams/fork_waitpid.svg)

## W projekcie

### Uruchomienie procesu – [src/supervisor.c:32](../src/supervisor.c#L32)

```c
static void start_process(int id)
{
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }
    if (pid == 0) {                  /* ---- proces potomny ---- */
        proc_name = NAMES[id];
        setup_signals(1);
        FUNCS[id]();                 /* pętla główna procesu    */
        exit(0);
    }
    /* ---- proces macierzysty (nadzorca) ---- */
    lock_state();
    snprintf(shm->proc[id].name, sizeof shm->proc[id].name, "%s", NAMES[id]);
    shm->proc[id].pid   = pid;
    shm->proc[id].state = PS_RUNNING;
    unlock_state();
    ...
}
```

`FUNCS` to tablica funkcji (`run_sensors`, `run_grid`, …) – każde dziecko wykonuje swoją.
Wszystko jest w jednym programie, więc nie potrzebujemy `exec()`.

### Tablica procesów – [include/pv.h:109](../include/pv.h#L109)

```c
typedef enum { PS_NONE, PS_RUNNING, PS_EXITED, PS_FAILED } proc_state_t;

typedef struct {
    char         name[16];
    pid_t        pid;
    proc_state_t state;
    int          restarts;
} proc_info_t;
```

Leży w pamięci dzielonej (`shm->proc[]`), więc P8 może ją pokazać operatorowi (`ps` w `pvctl`):

```
ID  NAZWA     PID     STAN     RESTARTY
P1  sensors   3898    RUNNING  0
...
P5  thermal   4425    RUNNING  1
```

### Odbieranie zakończonych procesów i restart – [src/supervisor.c:55](../src/supervisor.c#L55)

```c
while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    ...
    if (WIFSIGNALED(status))
        log_msg("P%d %s (pid %d) zabity sygnałem %d", ...);
    else
        log_msg("P%d %s (pid %d) zakończony, kod %d", ...);
    ...
    lock_state(); shm->proc[id].restarts++; unlock_state();
    start_process(id);
}
```

- `-1` = dowolne dziecko, `WNOHANG` = nie czekaj, jeśli nikt się nie zakończył.
- W pętli, bo naraz mogło zakończyć się kilka procesów.
- Limit 5 restartów – potem stan `PS_FAILED`.

Pętla nadzorcy sprawdza to co sekundę – [src/supervisor.c:114](../src/supervisor.c#L114):

```c
while (!stop_flag) {
    sleep(1);
    collect_children();
}
```

### Restart na polecenie operatora – [src/p8_admin.c:138](../src/p8_admin.c#L138)

`restart thermal` → P8 wysyła `kill(pid, SIGTERM)` → P5 kończy pętlę, wyłącza wentylator, wychodzi →
nadzorca w `waitpid` widzi koniec → `start_process()` → nowy PID, `RESTARTY = 1`.

### Zamknięcie – [src/supervisor.c:119](../src/supervisor.c#L119)

`SIGTERM` do wszystkich dzieci, potem `while (wait(NULL) > 0);` – czekamy na każde dziecko,
na końcu `ipc_destroy()`.

## Pokaz

```bash
ps -o pid,ppid,stat,cmd -C pvfarm     # 1 nadzorca + 8 dzieci, stan S (śpią na semaforach)
kill -9 <pid P5>                       # nadzorca: "zabity sygnałem 9", restart
```

## Pytania

- *Co zwraca `fork()`?* – PID dziecka w rodzicu, 0 w dziecku, −1 przy błędzie.
- *Co to zombie?* – zakończony proces, którego kodu wyjścia rodzic nie odebrał; usuwa go `waitpid`.
- *Skąd dziecko ma dostęp do pamięci dzielonej?* – mapowanie `MAP_SHARED` zrobione przed `fork()` jest dziedziczone.
- *Co jeśli nadzorca padnie?* – dzieci przejmuje proces nr 1, obiekty IPC zostają w `/dev/shm`; przy następnym starcie `ipc_create()` je usuwa.
