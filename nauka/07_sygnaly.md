# 7. Sygnały

## Teoria

Sygnał – asynchroniczne powiadomienie procesu (od jądra lub `kill(pid, sig)`). Proces może wykonać
akcję domyślną, zignorować sygnał (`SIG_IGN`) albo obsłużyć go funkcją (handler, `sigaction`).

| Sygnał | U nas |
|---|---|
| `SIGTERM` | „zakończ się” – nadzorca do dzieci, P8 do nadzorcy lub do procesu przy restarcie |
| `SIGINT` (Ctrl+C) | obsługuje tylko nadzorca, dzieci ignorują |
| `SIGKILL` | nie da się go przechwycić – proces ginie od razu |
| `SIGCHLD` | jądro wysyła rodzicowi po zakończeniu dziecka (u nas `waitpid` co sekundę) |

W handlerze wolno robić bardzo mało (np. nie `printf`). Najbezpieczniej: **ustawić flagę**.

## W projekcie – [src/common.c:147](../src/common.c#L147)

```c
static void on_signal(int sig)
{
    (void)sig;
    stop_flag = 1;          /* w handlerze tylko ustawiamy flagę */
}

void setup_signals(int is_child)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sa.sa_flags   = 0;      /* bez SA_RESTART: sem_wait/mq_receive/sleep zostaną przerwane */
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);

    if (is_child)
        sa.sa_handler = SIG_IGN;   /* Ctrl+C obsługuje tylko nadzorca */
    sigaction(SIGINT, &sa, NULL);
}
```

- `stop_flag` ma typ `volatile sig_atomic_t` – bezpieczny zapis w handlerze.
- Każda pętla procesu to `while (!stop_flag) { ... }`.
- `sa_flags = 0` (bez `SA_RESTART`): sygnał przerywa `sem_wait`, `mq_receive`, `sleep`, `recvfrom`
  (zwracają −1, `errno = EINTR`), więc proces od razu wraca do pętli i widzi flagę.
- Dzieci ignorują Ctrl+C, bo trafia on do wszystkich procesów w terminalu. Zamykaniem steruje nadzorca.

**Dlaczego flaga, a nie natychmiastowe zakończenie?** Proces kończy bieżący obieg pętli (nie ginie
w środku sekcji krytycznej, trzymając semafor) i ustawia **stan bezpieczny**, np. P2 –
[src/p2_grid.c:52](../src/p2_grid.c#L52):

```c
lock_state(); shm->gcb = 0; unlock_state();     /* stan bezpieczny */
```

## Kto wysyła sygnały

| Kto → do kogo | Po co | Kod |
|---|---|---|
| P8 → nadzorca | `shutdown` | [src/p8_admin.c:197](../src/p8_admin.c#L197) |
| P8 → proces | `restart <proces>` | [src/p8_admin.c:138](../src/p8_admin.c#L138) |
| nadzorca → dzieci | zamykanie systemu | [src/supervisor.c:126](../src/supervisor.c#L126) |

## Ścieżka `shutdown`

![Ścieżka shutdown: pvctl → P8 → SIGTERM do nadzorcy → SIGTERM do dzieci → stany bezpieczne → wait i sprzątanie IPC](diagrams/shutdown.svg)

1. `pvctl shutdown` → P8 → `kill(nadzorca, SIGTERM)`.
2. Nadzorca: handler ustawia `stop_flag`, `sleep(1)` zostaje przerwany, pętla się kończy.
3. Nadzorca: `mode = SHUTDOWN`, `SIGTERM` do każdego dziecka.
4. Dzieci kończą pętle i ustawiają stany bezpieczne (falowniki OFF, GCB = 0, STOW, wentylacja OFF); P6 zapisuje energię.
5. Nadzorca: `while (wait(NULL) > 0);` – czeka na wszystkie dzieci, potem `ipc_destroy()`.

## Pytania

- *Co robicie w handlerze?* – tylko ustawiamy flagę.
- *SIGTERM vs SIGKILL?* – SIGTERM można obsłużyć i posprzątać; SIGKILL zabija od razu (np. z zajętym semaforem).
- *Po co brak `SA_RESTART`?* – żeby sygnał przerwał czekanie w `sem_wait` / `mq_receive` i proces mógł się zakończyć.
