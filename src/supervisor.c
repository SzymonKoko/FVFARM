/*
 * supervisor.c - PROCES GŁÓWNY (nadzorca) systemu pvfarm
 *
 *  1. tworzy obiekty IPC,
 *  2. uruchamia procesy P1..P8 (+P9) przez fork() i wpisuje je do tablicy procesów,
 *  3. co sekundę odbiera zakończone procesy (waitpid) i uruchamia je ponownie,
 *  4. po SIGINT / SIGTERM zatrzymuje procesy i usuwa obiekty IPC.
 *
 * Użycie: ./bin/pvfarm [-t przyspieszenie] [-u]
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "common.h"

#define MAX_RESTARTS 5

static const char *NAMES[P_COUNT] = {
    "sensors", "grid", "inverter", "tracker", "thermal",
    "energy", "alarm", "admin", "netgw"
};
static void (*const FUNCS[P_COUNT])(void) = {
    run_sensors, run_grid, run_inverter, run_tracker, run_thermal,
    run_energy, run_alarm, run_admin, run_netgw
};

/* uruchomienie procesu nr id */
static void start_process(int id)
{
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }
    if (pid == 0) {                  /* ---- proces potomny ---- */
        proc_name = NAMES[id];
        setup_signals(1);
        FUNCS[id]();                 /* pętla główna procesu    */
        exit(0);
    }
    /* ---- proces macierzysty (nadzorca) ---- */
    lock_state();
    snprintf(shm->proc[id].name, sizeof shm->proc[id].name, "%s", NAMES[id]);
    shm->proc[id].pid   = pid;
    shm->proc[id].state = PS_RUNNING;
    unlock_state();
    log_msg("fork(): P%d %s, pid=%d", id + 1, NAMES[id], pid);
}

/* odebranie zakończonych procesów (inaczej zostałyby zombie) */
static void collect_children(void)
{
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        int id = -1;
        for (int i = 0; i < P_COUNT; i++)
            if (shm->proc[i].pid == pid) id = i;
        if (id < 0) continue;

        if (WIFSIGNALED(status))
            log_msg("P%d %s (pid %d) zabity sygnałem %d", id + 1, NAMES[id], pid, WTERMSIG(status));
        else
            log_msg("P%d %s (pid %d) zakończony, kod %d", id + 1, NAMES[id], pid, WEXITSTATUS(status));

        lock_state();
        shm->proc[id].state = PS_EXITED;
        int restarts = shm->proc[id].restarts;
        unlock_state();

        if (stop_flag) continue;              /* trwa zamykanie - bez restartu */
        if (restarts >= MAX_RESTARTS) {
            log_msg("P%d %s: za dużo restartów - pozostaje wyłączony", id + 1, NAMES[id]);
            lock_state(); shm->proc[id].state = PS_FAILED; unlock_state();
            continue;
        }
        lock_state(); shm->proc[id].restarts++; unlock_state();
        start_process(id);
    }
}

int main(int argc, char **argv)
{
    int time_scale = 1, use_udp = 0, opt;
    while ((opt = getopt(argc, argv, "t:u")) != -1) {
        if (opt == 't') time_scale = atoi(optarg);
        else if (opt == 'u') use_udp = 1;
        else { fprintf(stderr, "Użycie: %s [-t N] [-u]\n", argv[0]); return 1; }
    }
    if (time_scale < 1) time_scale = 1;
    proc_name = "supervisor";
    setup_signals(0);

    if (ipc_create(time_scale) != 0) return 1;
    log_msg("utworzono: pamięć %s, semafor %s, kolejki %s %s",
            SHM_NAME, SEM_STATE, MQ_EVENTS, MQ_CMD);

    FILE *f = fopen(ENERGY_FILE, "r");     /* licznik energii z poprzedniej pracy */
    if (f) {
        if (fscanf(f, "%lf", &shm->energy_wh) != 1) shm->energy_wh = 0;
        fclose(f);
    }

    for (int i = 0; i < P_COUNT; i++)
        if (i != P_NETGW || use_udp)
            start_process(i);
    log_msg("system uruchomiony (pid %d), Ctrl+C - zatrzymanie", getpid());

    /* ---- pętla nadzorcy: sygnał przerwie sleep() i ustawi stop_flag ---- */
    while (!stop_flag) {
        sleep(1);
        collect_children();
    }

    /* ---- zatrzymanie systemu ---- */
    log_msg("zatrzymywanie: tryb SHUTDOWN, SIGTERM do wszystkich procesów");
    lock_state();
    shm->mode = MODE_SHUTDOWN;
    unlock_state();
    for (int i = 0; i < P_COUNT; i++)
        if (shm->proc[i].state == PS_RUNNING)
            kill(shm->proc[i].pid, SIGTERM);

    while (wait(NULL) > 0)                 /* czekaj, aż zakończą się wszystkie dzieci */
        ;
    log_msg("wszystkie procesy zakończone");
    ipc_destroy();
    log_msg("obiekty IPC usunięte - koniec");
    return 0;
}
