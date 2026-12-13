# 6. Kolejki komunikatów POSIX

## Teoria

Kolejka komunikatów to obiekt jądra przechowujący wiadomości. Jądro samo zapewnia synchronizację:
odbiorca śpi, gdy kolejka jest pusta, a nadawca, gdy pełna (albo dostaje błąd przy `O_NONBLOCK`).
Wiadomość zawsze dociera w całości, a te o wyższym **priorytecie** są odbierane pierwsze.

| Funkcja | Działanie |
|---|---|
| `mq_open(nazwa, O_CREAT \| O_RDWR, 0600, &attr)` | tworzy/otwiera; `attr`: pojemność i rozmiar wiadomości |
| `mq_send(q, buf, len, prio)` | wysyła |
| `mq_receive(q, buf, len, NULL)` | odbiera (czeka, gdy pusto) |
| `mq_timedreceive(...)` | odbiera z limitem czasu |
| `mq_close` / `mq_unlink` | zamyka / usuwa |

W Linuksie: `/dev/mqueue/`.

| | Pamięć dzielona | Kolejka |
|---|---|---|
| przesyła | stan (aktualna wartość) | wiadomości (każda dociera) |
| synchronizacja | semafory (sami) | wbudowana |

Dlatego pomiary trzymamy w pamięci dzielonej, a zdarzenia i polecenia przesyłamy kolejkami.

## W projekcie

### `/pv_events` – zdarzenia do P7

![Kolejka /pv_events: wiele procesów wysyła zdarzenia, P7 odbiera najpierw te o najwyższym priorytecie](diagrams/kolejka_zdarzen.svg)

Tworzenie – [src/common.c:69](../src/common.c#L69):

```c
struct mq_attr attr = { .mq_maxmsg = 10, .mq_msgsize = sizeof(pv_event_t) };
mqd_t q = mq_open(MQ_EVENTS, O_CREAT | O_RDWR, 0600, &attr);
```

Wysyłanie (dowolny proces) – [src/common.c:182](../src/common.c#L182):

```c
static mqd_t q = (mqd_t)-1;
if (q == (mqd_t)-1)
    q = mq_open(MQ_EVENTS, O_WRONLY | O_NONBLOCK);   /* nie blokuj sterownika */
...
/* priorytet = poziom alarmu -> CRIT zostanie odebrany jako pierwszy */
if (mq_send(q, (char *)&ev, sizeof ev, level) == -1)
    log_msg("(kolejka zdarzeń pełna) %s", ev.text);
```

- `O_NONBLOCK` – sterownik nie może stanąć, bo P7 nie nadąża,
- priorytet = poziom alarmu – CRIT wyprzedza informacje.

Odbiór (P7) – [src/p7_alarm.c:29](../src/p7_alarm.c#L29):

```c
if (mq_timedreceive(q, (char *)&ev, sizeof ev, NULL, &timeout) > 0) {
    log_msg("%s <%s> %s", TAG[ev.level], ev.src, ev.text);
    ...
}
```

Z limitem 0,5 s, żeby P7 regularnie przeliczał poziom alarmu, nawet gdy nie ma zdarzeń.

### `/pv_cmd` + `/pv_reply_<pid>` – operator

![Wspólna kolejka poleceń /pv_cmd i osobna kolejka odpowiedzi dla każdego klienta pvctl](diagrams/kolejka_polecen.svg)

Klient tworzy własną kolejkę odpowiedzi z PID w nazwie – [tools/pvctl.c:22](../tools/pvctl.c#L22):

```c
snprintf(reply_name, sizeof reply_name, MQ_REPLY_FMT, getpid());
struct mq_attr attr = { .mq_maxmsg = 2, .mq_msgsize = sizeof(pv_reply_t) };
mqd_t repq = mq_open(reply_name, O_CREAT | O_RDONLY, 0600, &attr);
```

Dzięki temu kilku operatorów może pracować naraz. P8 odbiera polecenia – [src/p8_admin.c:193](../src/p8_admin.c#L193):

```c
if (mq_receive(q, (char *)&c, sizeof c, NULL) == -1)
    continue;                              /* przerwane sygnałem */
handle(&c);
```

## Pytania

- *Kolejka a pamięć dzielona?* – kolejka przenosi wiadomości z wbudowaną synchronizacją; pamięć dzielona daje wspólny stan, synchronizujemy sami.
- *Co, gdy kolejka jest pełna?* – `mq_send` czeka; u nas zdarzenia mają `O_NONBLOCK`, więc dostajemy błąd i wypisujemy komunikat lokalnie.
- *Po co priorytety?* – ważniejsze komunikaty są obsługiwane pierwsze.
