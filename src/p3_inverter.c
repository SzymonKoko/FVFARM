/*
 * P3 inverter - falowniki A i B (automat stanów)
 *   vdc > 900 lub idc > 14       -> FAULT, CRIT (do potwierdzenia ack)
 *   ack po ustąpieniu przyczyny  -> FAULT -> STANDBY
 *   tryb != RUN lub tinv > 80    -> OFF
 *   gcb=0, noc lub vdc < 150     -> STANDBY
 *   limit < 100 lub tinv > 70    -> LIMITED
 *   w pozostałych przypadkach    -> MPPT
 */
#include "common.h"

void run_inverter(void)
{
    const int VDC[2] = { S_VDC_A, S_VDC_B };
    const int IDC[2] = { S_IDC_A, S_IDC_B };
    const unsigned FAULT_BIT[2] = { C_INVA_FAULT, C_INVB_FAULT };

    inv_state_t st[2] = { INV_OFF, INV_OFF };
    lock_state();
    unsigned last_ack = shm->ack_count;
    unlock_state();
    log_msg("start - falowniki OFF");

    while (!stop_flag) {
        wait_for_data(P_INVERTER);

        lock_state();
        sys_mode_t mode = shm->mode;
        int gcb = shm->gcb, day = shm->daylight, thermal = shm->thermal_level;
        int limit = shm->admin_limit;
        unsigned ack = shm->ack_count;
        float vdc[2], idc[2];
        int valid[2];
        for (int x = 0; x < 2; x++) {
            vdc[x] = shm->meas[VDC[x]];
            idc[x] = shm->meas[IDC[x]];
            valid[x] = shm->meas_ok[VDC[x]] && shm->meas_ok[IDC[x]];
        }
        unlock_state();

        if (thermal == 1 && limit > 50) limit = 50;   /* przegrzanie -> max 50 % */
        int ack_pressed = (ack != last_ack);
        last_ack = ack;

        inv_state_t nst[2];
        for (int x = 0; x < 2; x++) {
            int fault = valid[x] && (vdc[x] > VDC_MAX || idc[x] > IDC_MAX);

            if (fault)                                    nst[x] = INV_FAULT;
            else if (st[x] == INV_FAULT && !ack_pressed)  nst[x] = INV_FAULT;
            else if (st[x] == INV_FAULT)                  nst[x] = INV_STANDBY;
            else if (mode != MODE_RUN || thermal == 2)    nst[x] = INV_OFF;
            else if (!gcb || !day || !valid[x] || vdc[x] < VDC_MIN) nst[x] = INV_STANDBY;
            else if (limit < 100)                         nst[x] = INV_LIMITED;
            else                                          nst[x] = INV_MPPT;
        }

        lock_state();
        for (int x = 0; x < 2; x++) {
            shm->inv[x] = nst[x];
            shm->inv_limit[x] = (nst[x] == INV_MPPT) ? 100 : (nst[x] == INV_LIMITED) ? limit : 0;
            set_cond(FAULT_BIT[x], nst[x] == INV_FAULT);
        }
        unlock_state();

        for (int x = 0; x < 2; x++) {
            if (nst[x] == st[x]) continue;
            if (nst[x] == INV_FAULT)
                send_event(ALARM_CRIT, "falownik %c AWARIA: vdc=%.0f V idc=%.1f A", 'A' + x, vdc[x], idc[x]);
            else
                send_event(ALARM_NONE, "falownik %c: %s -> %s", 'A' + x, inv_str(st[x]), inv_str(nst[x]));
            st[x] = nst[x];
        }
    }

    lock_state();
    shm->inv[0] = shm->inv[1] = INV_OFF;               /* stan bezpieczny */
    unlock_state();
    log_msg("koniec pracy - falowniki OFF");
}
