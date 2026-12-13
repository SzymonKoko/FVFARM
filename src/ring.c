/*
 * ring.c - PRODUCENT-KONSUMENT: bufor cykliczny na trzech semaforach
 *
 *   producent (pvsim, P9 netgw)        konsument (P1 sensors)
 *   sem_wait(empty)                    sem_wait(full)
 *   sem_wait(mutex)                    sem_wait(mutex)
 *     buf[in] = x; in++                  x = buf[out]; out++
 *   sem_post(mutex)                    sem_post(mutex)
 *   sem_post(full)                     sem_post(empty)
 *
 * Kolejność: najpierw empty/full, potem mutex. Odwrotnie -> zakleszczenie
 * (producent czekałby na wolne miejsce, trzymając mutex potrzebny konsumentowi).
 */
#include <errno.h>
#include "common.h"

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

/*
 * Jak ring_put, ale czeka na wolne miejsce najwyżej ms milisekund.
 * Dla producenta zewnętrznego (pvsim): gdy konsument P1 nie żyje, bufor jest
 * pełny na zawsze - zwykły sem_wait(empty) zawiesiłby program.
 * Zwraca -1 i errno = ETIMEDOUT, gdy miejsca nie było.
 */
int ring_put_timed(ring_t *r, const sensor_frame_t *f, int ms)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);              /* sem_timedwait: czas bezwzględny */
    t.tv_sec  += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }

    if (sem_timedwait(&r->empty, &t) == -1)         /* ETIMEDOUT lub EINTR */
        return -1;
    while (sem_wait(&r->mutex) == -1 && errno == EINTR)
        ;

    r->buf[r->in] = *f;
    r->in = (r->in + 1) % RING_SIZE;

    sem_post(&r->mutex);
    sem_post(&r->full);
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
