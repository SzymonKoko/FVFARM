/*
 * P6 energy - licznik energii (wartość tylko rośnie)
 *   co 1 s: energy += (vdcA*idcA + vdcB*idcB) * sprawność * 1 s / 3600   [Wh]
 *   tylko gdy gcb=1 i falownik w MPPT lub LIMITED (LIMITED: * limit/100)
 */
#include <stdio.h>
#include <unistd.h>
#include "common.h"

static void save_energy(double wh)
{
    FILE *f = fopen(ENERGY_FILE, "w");
    if (f) {
        fprintf(f, "%.3f\n", wh);
        fclose(f);
    }
}

void run_energy(void)
{
    int seconds = 0;
    log_msg("start - licznik energii");

    while (!stop_flag) {
        sleep(1);

        lock_state();
        double p = 0;
        for (int x = 0; x < 2; x++) {
            if (!shm->gcb) break;
            if (shm->inv[x] != INV_MPPT && shm->inv[x] != INV_LIMITED) continue;
            double vdc = shm->meas[x == 0 ? S_VDC_A : S_VDC_B];
            double idc = shm->meas[x == 0 ? S_IDC_A : S_IDC_B];
            p += vdc * idc * EFFICIENCY * shm->inv_limit[x] / 100.0;
        }
        shm->power_w = p;
        shm->energy_wh += p / 3600.0;          /* [W] * 1 s / 3600 = [Wh] */
        double e = shm->energy_wh;
        unlock_state();

        if (++seconds % 30 == 0)
            save_energy(e);
    }

    lock_state();
    double e = shm->energy_wh;
    unlock_state();
    save_energy(e);
    log_msg("koniec pracy - zapisano %.3f Wh", e);
}
