/*
 * common.h - funkcje wspólne dla wszystkich procesów (src/common.c, src/ring.c)
 */
#ifndef COMMON_H
#define COMMON_H

#include <signal.h>
#include <time.h>
#include "pv.h"

extern pv_shm_t *shm;                     /* zmapowana pamięć dzielona        */
extern sem_t    *state_sem;               /* semafor nazwany SEM_STATE        */
extern volatile sig_atomic_t stop_flag;   /* 1 = otrzymano SIGTERM / SIGINT   */
extern const char *proc_name;             /* nazwa procesu do logów           */

/* pamięć dzielona + semafory + kolejki */
int  ipc_create(int time_scale);   /* nadzorca */
int  ipc_attach(void);             /* pvsim    */
void ipc_destroy(void);            /* nadzorca */

/* sekcja krytyczna */
void lock_state(void);
void unlock_state(void);
void set_cond(unsigned bit, int on);   /* tylko pomiędzy lock_state()/unlock_state() */

/* bufor producent-konsument (ring.c) */
int  ring_put(ring_t *r, const sensor_frame_t *f);
int  ring_put_timed(ring_t *r, const sensor_frame_t *f, int ms);
int  ring_get(ring_t *r, sensor_frame_t *f);

/* P1 budzi sterowniki, sterowniki czekają na nowe dane */
void notify_controllers(void);
void wait_for_data(int id);

/* sygnały: handler ustawia stop_flag */
void setup_signals(int is_child);

/* logi i zdarzenia */
void log_msg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void send_event(alarm_t level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* "warunek spełniony nieprzerwanie przez N sekund" */
typedef struct { int active; time_t since; } hold_t;
int held_for(hold_t *h, int condition, int seconds);

const char *mode_str(sys_mode_t m);
const char *inv_str(inv_state_t s);
const char *trk_str(trk_state_t s);
const char *alarm_str(alarm_t a);

/* procesy systemu */
void run_sensors(void);
void run_grid(void);
void run_inverter(void);
void run_tracker(void);
void run_thermal(void);
void run_energy(void);
void run_alarm(void);
void run_admin(void);
void run_netgw(void);

#endif
