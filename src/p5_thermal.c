/*
 * P5 thermal - wentylacja kontenera falowników
 *   tinv > 40 -> wentylator ON,  tinv < 35 -> OFF (histereza)
 *   tinv > 70 -> thermal_level 1 (P3 ogranicza moc do 50 %), WARN
 *   tinv > 80 -> thermal_level 2 (P3 wyłącza falowniki),     CRIT
 *   tmod > 85 -> WARN
 */
#include "common.h"

void run_thermal(void)
{
    int fan = 0, level = 0, tmod_hot = 0;
    log_msg("start - wentylacja OFF");

    while (!stop_flag) {
        wait_for_data(P_THERMAL);

        lock_state();
        float tinv = shm->meas[S_TINV], tmod = shm->meas[S_TMOD];
        int tinv_ok = shm->meas_ok[S_TINV], tmod_ok = shm->meas_ok[S_TMOD];
        unlock_state();
        if (!tinv_ok) continue;                /* brak pomiaru - nic nie zmieniamy */

        int new_fan = fan;                     /* histereza: między 35 a 40 bez zmian */
        if (tinv > FAN_ON_T)  new_fan = 1;
        if (tinv < FAN_OFF_T) new_fan = 0;

        int new_level = 0;
        if (tinv > TINV_DERATE_T) new_level = 1;
        if (tinv > TINV_TRIP_T)   new_level = 2;
        int new_tmod = tmod_ok && tmod > TMOD_WARN_T;

        lock_state();
        shm->fan = new_fan;
        shm->thermal_level = new_level;
        set_cond(C_TINV_HOT,  new_level >= 1);
        set_cond(C_TINV_TRIP, new_level == 2);
        set_cond(C_TMOD_HOT,  new_tmod);
        unlock_state();

        if (new_fan != fan)
            send_event(ALARM_NONE, "wentylacja %s (tinv=%.1f C)", new_fan ? "ON" : "OFF", tinv);
        if (new_level == 2 && level != 2)
            send_event(ALARM_CRIT, "tinv=%.1f C > 80 - falowniki OFF", tinv);
        else if (new_level == 1 && level != 1)
            send_event(ALARM_WARN, "tinv=%.1f C > 70 - ograniczenie mocy do 50 %%", tinv);
        if (new_tmod && !tmod_hot)
            send_event(ALARM_WARN, "temperatura paneli %.1f C > 85", tmod);
        fan = new_fan;
        level = new_level;
        tmod_hot = new_tmod;
    }

    lock_state(); shm->fan = 0; unlock_state();
    log_msg("koniec pracy - wentylacja OFF");
}
