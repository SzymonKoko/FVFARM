/*
 * P7 alarm - KONSUMENT kolejki zdarzeń + sygnalizator alarmu
 *
 * Procesy P1..P8 wysyłają zdarzenia do kolejki MQ_EVENTS, P7 je odbiera,
 * wypisuje i zapisuje do dziennika. Poziom alarmu wynika z maski przyczyn:
 *   jest bit krytyczny -> CRIT,  jest dowolny bit -> WARN,  brak -> NONE
 */
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include "common.h"

void run_alarm(void)
{
    const char *TAG[] = { "INFO", "WARN", "CRIT" };
    mqd_t q = mq_open(MQ_EVENTS, O_RDONLY);
    FILE *logf = fopen(ALARM_LOG, "a");
    alarm_t alarm = ALARM_NONE;
    log_msg("start - odbiór zdarzeń z %s", MQ_EVENTS);

    while (!stop_flag) {
        /* KONSUMENT: odbierz zdarzenie, czekaj maks. 0,5 s */
        pv_event_t ev;
        struct timespec timeout;
        clock_gettime(CLOCK_REALTIME, &timeout);
        timeout.tv_nsec += 500000000;
        if (timeout.tv_nsec >= 1000000000) { timeout.tv_sec++; timeout.tv_nsec -= 1000000000; }

        if (mq_timedreceive(q, (char *)&ev, sizeof ev, NULL, &timeout) > 0) {
            log_msg("%s <%s> %s", TAG[ev.level], ev.src, ev.text);
            if (logf) {
                fprintf(logf, "%ld %s %s %s\n", (long)time(NULL), TAG[ev.level], ev.src, ev.text);
                fflush(logf);
            }
        }

        /* poziom alarmu z maski przyczyn */
        lock_state();
        unsigned cond = shm->cond;
        alarm_t now = (cond & C_CRIT_MASK) ? ALARM_CRIT : (cond ? ALARM_WARN : ALARM_NONE);
        shm->alarm = now;
        unlock_state();

        if (now != alarm)
            log_msg("SYGNALIZATOR ALARMU: %s -> %s", alarm_str(alarm), alarm_str(now));
        alarm = now;
    }

    if (logf) fclose(logf);
    mq_close(q);
    log_msg("koniec pracy");
}
