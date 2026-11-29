/*
 * P4 tracker - trackery i rozpoznawanie dnia/nocy
 *   g > 50 przez 60 s (tryb RUN) -> dzień, TRACKING
 *   g < 20 przez 300 s           -> noc, NIGHT
 *   wiatr > 18                   -> STOW, WARN
 *   wiatr < 12 przez 600 s       -> koniec STOW
 *   tryb serwisowy / shutdown    -> STOW
 */
#include "common.h"

void run_tracker(void)
{
    hold_t day_timer = { 0 }, night_timer = { 0 }, calm_timer = { 0 };
    int daylight = 0, storm = 0;
    trk_state_t trk = TRK_STOW;
    log_msg("start - trackery STOW");

    while (!stop_flag) {
        wait_for_data(P_TRACKER);

        lock_state();
        float g = shm->meas[S_IRR], wind = shm->meas[S_WIND];
        int g_ok = shm->meas_ok[S_IRR], wind_ok = shm->meas_ok[S_WIND];
        sys_mode_t mode = shm->mode;
        unlock_state();

        /* dzień / noc - z opóźnieniem, żeby chmura nie przełączała farmy */
        int day_now   = held_for(&day_timer,   g_ok && g > DAY_G_ON && mode == MODE_RUN, DAY_HOLD_S);
        int night_now = held_for(&night_timer, g_ok && g < NIGHT_G_OFF, NIGHT_HOLD_S);
        if (!daylight && day_now) {
            daylight = 1;
            send_event(ALARM_NONE, "DZIEŃ (g=%.0f W/m2)", g);
        } else if (daylight && night_now) {
            daylight = 0;
            send_event(ALARM_NONE, "NOC (g=%.0f W/m2)", g);
        }

        /* wiatr */
        if (wind_ok && wind > WIND_STOW && !storm) {
            storm = 1;
            send_event(ALARM_WARN, "silny wiatr %.1f m/s - pozycja STOW", wind);
        }
        if (held_for(&calm_timer, wind_ok && wind < WIND_CALM, WIND_CALM_S) && storm) {
            storm = 0;
            send_event(ALARM_NONE, "wiatr ustał (%.1f m/s)", wind);
        }

        trk_state_t new_trk;
        if (mode != MODE_RUN || storm || !wind_ok) new_trk = TRK_STOW;
        else if (daylight)                         new_trk = TRK_TRACKING;
        else                                       new_trk = TRK_NIGHT;

        lock_state();
        shm->daylight = daylight;
        shm->trk = new_trk;
        set_cond(C_WIND, storm);
        unlock_state();

        if (new_trk != trk)
            send_event(ALARM_NONE, "trackery: %s -> %s", trk_str(trk), trk_str(new_trk));
        trk = new_trk;
    }

    lock_state(); shm->trk = TRK_STOW; unlock_state();
    log_msg("koniec pracy - trackery STOW");
}
