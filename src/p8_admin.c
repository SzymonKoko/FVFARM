/*
 * P8 admin - moduł zarządzania (polecenia operatora)
 *
 * pvctl --(kolejka MQ_CMD)--> P8 --(kolejka /pv_reply_<pid>)--> pvctl
 *
 * Polecenia: login <user> <hasło>, logout, status, ps, limit <0..100>,
 *            maintenance on|off, ack, restart <proces>, shutdown
 * Hasła sprawdza funkcja crypt() z biblioteki libcrypt - porównuje z hashem
 * zapisanym w pliku CRED_FILE (wygenerowanym poleceniem: openssl passwd -6).
 */
#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "common.h"

#define MAX_USERS 8
static pid_t logged_in[MAX_USERS];   /* pid klientów, którzy się zalogowali */

static void reply(pid_t client, int ok, const char *fmt, ...)
{
    pv_reply_t r;
    r.ok = ok;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r.text, sizeof r.text, fmt, ap);
    va_end(ap);

    char name[32];
    snprintf(name, sizeof name, MQ_REPLY_FMT, client);
    mqd_t q = mq_open(name, O_WRONLY | O_NONBLOCK);
    if (q != (mqd_t)-1) {
        mq_send(q, (char *)&r, sizeof r, 0);
        mq_close(q);
    }
}

/* sprawdzenie hasła: linia pliku "login:$6$sól$hash" */
static int check_password(const char *user, const char *pass)
{
    FILE *f = fopen(CRED_FILE, "r");
    if (!f) return 0;
    char line[256];
    int ok = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *hash = strchr(line, ':');
        if (!hash) continue;
        *hash++ = '\0';
        if (strcmp(line, user) != 0) continue;
        /* crypt() bierze algorytm i sól z zapisanego hasha i liczy hash podanego hasła */
        char *h = crypt(pass, hash);
        ok = h != NULL && strcmp(h, hash) == 0;
        break;
    }
    fclose(f);
    return ok;
}

/* "limit N": cały argument musi być liczbą całkowitą 0..100 ("abc", "60x" -> błąd) */
static int parse_limit(const char *s, int *out)
{
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || errno != 0 || v < 0 || v > 100)
        return 0;
    *out = (int)v;
    return 1;
}

static int is_logged(pid_t client)
{
    for (int i = 0; i < MAX_USERS; i++)
        if (logged_in[i] == client) return 1;
    return 0;
}

static void set_logged(pid_t client, int on)
{
    for (int i = 0; i < MAX_USERS; i++) {
        if (on && logged_in[i] == 0) { logged_in[i] = client; return; }
        if (!on && logged_in[i] == client) logged_in[i] = 0;
    }
}

static void cmd_status(pid_t client)
{
    char b[1900];
    int n = 0;
    lock_state();
    pv_shm_t s = *shm;                   /* kopia - krótka sekcja krytyczna */
    unlock_state();

    n += snprintf(b + n, sizeof b - n, "Tryb systemu : %s\n", mode_str(s.mode));
    n += snprintf(b + n, sizeof b - n, "Stycznik GCB : %s\n", s.gcb ? "ZAMKNIETY" : "OTWARTY");
    n += snprintf(b + n, sizeof b - n, "Falownik A   : %-8s %d %%\n", inv_str(s.inv[0]), s.inv_limit[0]);
    n += snprintf(b + n, sizeof b - n, "Falownik B   : %-8s %d %%\n", inv_str(s.inv[1]), s.inv_limit[1]);
    n += snprintf(b + n, sizeof b - n, "Trackery     : %s (%s)\n", trk_str(s.trk), s.daylight ? "dzien" : "noc");
    n += snprintf(b + n, sizeof b - n, "Wentylacja   : %s\n", s.fan ? "ON" : "OFF");
    n += snprintf(b + n, sizeof b - n, "Alarm        : %s (przyczyny 0x%03x)\n", alarm_str(s.alarm), s.cond);
    n += snprintf(b + n, sizeof b - n, "Moc / energia: %.0f W / %.3f Wh\n", s.power_w, s.energy_wh);
    for (int i = 0; i < S_COUNT; i++)
        n += snprintf(b + n, sizeof b - n, "  %-6s = %7.1f %s%s\n", SENSOR_INFO[i].name, s.meas[i],
                      SENSOR_INFO[i].unit, s.meas_ok[i] ? "" : "  (brak/błąd)");
    reply(client, 1, "%s", b);
}

static void cmd_ps(pid_t client)
{
    const char *ST[] = { "-", "RUNNING", "EXITED", "FAILED" };
    char b[1000];
    int n = snprintf(b, sizeof b, "ID  NAZWA     PID     STAN     RESTARTY\n");
    lock_state();
    for (int i = 0; i < P_COUNT; i++) {
        proc_info_t *p = &shm->proc[i];
        if (p->state != PS_NONE)
            n += snprintf(b + n, sizeof b - n, "P%-2d %-9s %-7d %-8s %d\n",
                          i + 1, p->name, p->pid, ST[p->state], p->restarts);
    }
    unlock_state();
    reply(client, 1, "%s", b);
}

static void cmd_restart(pid_t client, const char *name)
{
    for (int i = 0; i < P_COUNT; i++) {
        lock_state();
        proc_info_t p = shm->proc[i];
        unlock_state();
        if (strcmp(p.name, name) != 0) continue;
        if (i == P_ADMIN || p.state != PS_RUNNING) break;
        kill(p.pid, SIGTERM);              /* nadzorca uruchomi go ponownie */
        send_event(ALARM_NONE, "restart procesu %s", name);
        reply(client, 1, "wysłano SIGTERM do %s (pid %d)", name, p.pid);
        return;
    }
    reply(client, 0, "nie można zrestartować: %s", name);
}

static void handle(pv_cmd_t *c)
{
    char cmd[32] = "", a1[64] = "", a2[64] = "";
    int lim;
    sscanf(c->line, "%31s %63s %63s", cmd, a1, a2);

    if (strcmp(cmd, "login") == 0) {
        if (check_password(a1, a2)) {
            set_logged(c->client, 1);
            send_event(ALARM_NONE, "zalogowano: %s", a1);
            reply(c->client, 1, "zalogowano jako %s", a1);
        } else {
            send_event(ALARM_WARN, "nieudane logowanie: %s", a1);
            sleep(1);                      /* utrudnia zgadywanie haseł */
            reply(c->client, 0, "błędny login lub hasło");
        }
        return;
    }
    if (!is_logged(c->client)) {
        reply(c->client, 0, "najpierw: login <user>");
        return;
    }

    if (strcmp(cmd, "logout") == 0) {
        set_logged(c->client, 0);
        reply(c->client, 1, "wylogowano");
    } else if (strcmp(cmd, "status") == 0) {
        cmd_status(c->client);
    } else if (strcmp(cmd, "ps") == 0) {
        cmd_ps(c->client);
    } else if (strcmp(cmd, "limit") == 0) {
        if (!parse_limit(a1, &lim)) {
            reply(c->client, 0, "użycie: limit <0..100>");
            return;
        }
        lock_state(); shm->admin_limit = lim; unlock_state();
        send_event(ALARM_NONE, "limit mocy %d %%", lim);
        reply(c->client, 1, "limit mocy = %d %%", lim);
    } else if (strcmp(cmd, "maintenance") == 0 && (!strcmp(a1, "on") || !strcmp(a1, "off"))) {
        lock_state(); shm->mode = strcmp(a1, "on") == 0 ? MODE_MAINTENANCE : MODE_RUN; unlock_state();
        send_event(ALARM_NONE, "tryb serwisowy %s", a1);
        reply(c->client, 1, "tryb serwisowy %s", a1);
    } else if (strcmp(cmd, "ack") == 0) {
        lock_state(); shm->ack_count++; unlock_state();
        send_event(ALARM_NONE, "potwierdzenie alarmu (ack)");
        reply(c->client, 1, "alarm potwierdzony");
    } else if (strcmp(cmd, "restart") == 0) {
        cmd_restart(c->client, a1);
    } else if (strcmp(cmd, "shutdown") == 0) {
        send_event(ALARM_WARN, "SHUTDOWN na polecenie operatora");
        reply(c->client, 1, "system jest zatrzymywany");
        kill(shm->supervisor_pid, SIGTERM);    /* sygnał do nadzorcy */
    } else {
        reply(c->client, 0, "polecenia: status ps limit maintenance ack restart shutdown logout");
    }
    notify_controllers();     /* niech sterowniki od razu uwzględnią zmianę */
}

void run_admin(void)
{
    mqd_t q = mq_open(MQ_CMD, O_RDONLY);
    log_msg("start - polecenia operatora z %s", MQ_CMD);

    while (!stop_flag) {
        pv_cmd_t c;
        if (mq_receive(q, (char *)&c, sizeof c, NULL) == -1)
            continue;                              /* przerwane sygnałem */
        c.line[sizeof c.line - 1] = '\0';
        handle(&c);
    }
    mq_close(q);
    log_msg("koniec pracy");
}
