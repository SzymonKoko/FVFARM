/*
 * P2 grid - kontrola sieci, stycznik GCB
 *   vgrid poza [207..253] lub fgrid poza [49.5..50.5] -> gcb=0, WARN
 *   vgrid poza [184..264] lub fgrid poza [47.5..51.5] -> CRIT
 *   sieć w normie przez 60 s                           -> gcb=1
 *   tryb serwisowy / shutdown                          -> gcb=0
 */
#include "common.h"

void run_grid(void)
{
    hold_t ok_timer = { 0 };
    int gcb = 0, old_warn = 0, old_crit = 0;
    log_msg("start - stycznik otwarty");

    while (!stop_flag) {
        wait_for_data(P_GRID);

        /* odczyt wspólnych danych (krótka sekcja krytyczna) */
        lock_state();
        float v = shm->meas[S_VGRID];
        float f = shm->meas[S_FGRID];
        int valid = shm->meas_ok[S_VGRID] && shm->meas_ok[S_FGRID];
        sys_mode_t mode = shm->mode;
        unlock_state();

        /* algorytm */
        int warn = valid && (v < V_WARN_LO || v > V_WARN_HI || f < F_WARN_LO || f > F_WARN_HI);
        int crit = valid && (v < V_CRIT_LO || v > V_CRIT_HI || f < F_CRIT_LO || f > F_CRIT_HI);
        int normal = valid && !warn;
        int stable = held_for(&ok_timer, normal, GRID_OK_S);

        int new_gcb = gcb;
        if (mode != MODE_RUN || !normal) new_gcb = 0;
        else if (stable)                 new_gcb = 1;

        /* zapis wyników */
        lock_state();
        shm->gcb = new_gcb;
        set_cond(C_GRID_WARN, warn);
        set_cond(C_GRID_CRIT, crit);
        unlock_state();

        if (crit && !old_crit)      send_event(ALARM_CRIT, "sieć KRYTYCZNIE poza zakresem: %.1f V %.2f Hz", v, f);
        else if (warn && !old_warn) send_event(ALARM_WARN, "sieć poza zakresem: %.1f V %.2f Hz", v, f);
        if (new_gcb != gcb)         send_event(ALARM_NONE, "stycznik GCB %s", new_gcb ? "ZAMKNIĘTY" : "OTWARTY");
        gcb = new_gcb;
        old_warn = warn;
        old_crit = crit;
    }

    lock_state(); shm->gcb = 0; unlock_state();     /* stan bezpieczny */
    log_msg("koniec pracy - stycznik otwarty");
}
