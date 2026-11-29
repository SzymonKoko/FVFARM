/*
 * P1 sensors - KONSUMENT bufora czujników.
 * Odbiera komunikaty od czujników, sprawdza zakresy i udostępnia pomiary
 * pozostałym procesom (shm->meas[]).
 */
#include "common.h"

void run_sensors(void)
{
    unsigned bad = 0;     /* bit i = czujnik i poza zakresem */
    log_msg("start - konsument bufora czujników");

    while (!stop_flag) {
        sensor_frame_t f;
        if (ring_get(&shm->ring, &f) == -1)      /* KONSUMENT: pobierz komunikat */
            continue;                            /* przerwane sygnałem           */
        if (f.sensor < 0 || f.sensor >= S_COUNT)
            continue;

        const sensor_info_t *s = &SENSOR_INFO[f.sensor];
        int ok = f.value >= s->min && f.value <= s->max;
        int was_bad = bad & (1u << f.sensor);
        if (ok) bad &= ~(1u << f.sensor);
        else    bad |=  (1u << f.sensor);

        /* ---- sekcja krytyczna: publikacja pomiaru ---- */
        lock_state();
        if (ok) shm->meas[f.sensor] = f.value;
        shm->meas_ok[f.sensor] = ok;
        set_cond(C_SENSOR, bad != 0);
        unlock_state();

        if (!ok && !was_bad)
            send_event(ALARM_WARN, "czujnik %s poza zakresem: %.1f %s", s->name, f.value, s->unit);
        if (ok && was_bad)
            send_event(ALARM_NONE, "czujnik %s wrócił do zakresu", s->name);

        notify_controllers();                    /* obudź P2..P5 */
    }
    log_msg("koniec pracy");
}
