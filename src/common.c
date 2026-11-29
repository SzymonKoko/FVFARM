/*
 * common.c - obsługa obiektów IPC POSIX i funkcje pomocnicze
 */
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "common.h"

pv_shm_t *shm = NULL;
sem_t    *state_sem = NULL;
volatile sig_atomic_t stop_flag = 0;
const char *proc_name = "pvfarm";

const sensor_info_t SENSOR_INFO[S_COUNT] = {
    { "g",     "W/m2",   0, 1400 },
    { "tmod",  "C",    -30,   90 },
    { "wind",  "m/s",    0,   40 },
    { "vgrid", "V",      0,  300 },
    { "fgrid", "Hz",    45,   55 },
    { "vdca",  "V",      0, 1000 },
    { "vdcb",  "V",      0, 1000 },
    { "idca",  "A",      0,   15 },
    { "idcb",  "A",      0,   15 },
    { "tinv",  "C",    -30,   90 },
};

/* ======================= tworzenie obiektów IPC (nadzorca) ================= */
int ipc_create(int time_scale)
{
    /* usuń pozostałości po poprzednim, przerwanym uruchomieniu */
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_STATE);
    mq_unlink(MQ_EVENTS);
    mq_unlink(MQ_CMD);

    /* 1. pamięć dzielona: shm_open -> ftruncate -> mmap */
    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0600);
    if (fd == -1) { perror("shm_open"); return -1; }
    if (ftruncate(fd, sizeof(pv_shm_t)) == -1) { perror("ftruncate"); return -1; }
    shm = mmap(NULL, sizeof(pv_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED) { perror("mmap"); return -1; }
    close(fd);

    memset(shm, 0, sizeof(pv_shm_t));
    shm->supervisor_pid = getpid();
    shm->time_scale     = time_scale;
    shm->mode           = MODE_RUN;
    shm->admin_limit    = 100;
    shm->trk            = TRK_STOW;

    /* 2. semafory NIENAZWANE w pamięci dzielonej (pshared = 1 -> między procesami) */
    sem_init(&shm->ring.mutex, 1, 1);
    sem_init(&shm->ring.empty, 1, RING_SIZE);
    sem_init(&shm->ring.full,  1, 0);
    for (int i = 0; i < P_COUNT; i++)
        sem_init(&shm->notify[i], 1, 0);

    /* 3. semafor NAZWANY - binarny, wartość początkowa 1 (wolny) */
    state_sem = sem_open(SEM_STATE, O_CREAT, 0600, 1);
    if (state_sem == SEM_FAILED) { perror("sem_open"); return -1; }

    /* 4. kolejki komunikatów */
    struct mq_attr attr = { .mq_maxmsg = 10, .mq_msgsize = sizeof(pv_event_t) };
    mqd_t q = mq_open(MQ_EVENTS, O_CREAT | O_RDWR, 0600, &attr);
    if (q == (mqd_t)-1) { perror("mq_open events"); return -1; }
    mq_close(q);

    attr.mq_msgsize = sizeof(pv_cmd_t);
    q = mq_open(MQ_CMD, O_CREAT | O_RDWR, 0600, &attr);
    if (q == (mqd_t)-1) { perror("mq_open cmd"); return -1; }
    mq_close(q);
    return 0;
}

/* ======================= dołączenie programu zewnętrznego (pvsim) ========== */
int ipc_attach(void)
{
    int fd = shm_open(SHM_NAME, O_RDWR, 0);          /* bez O_CREAT - musi istnieć */
    if (fd == -1) { perror("shm_open (czy pvfarm działa?)"); return -1; }
    shm = mmap(NULL, sizeof(pv_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (shm == MAP_FAILED) { perror("mmap"); return -1; }
    return 0;
}

/* ======================= usunięcie obiektów IPC (nadzorca) ================= */
void ipc_destroy(void)
{
    sem_destroy(&shm->ring.mutex);
    sem_destroy(&shm->ring.empty);
    sem_destroy(&shm->ring.full);
    for (int i = 0; i < P_COUNT; i++)
        sem_destroy(&shm->notify[i]);
    munmap(shm, sizeof(pv_shm_t));
    shm_unlink(SHM_NAME);

    sem_close(state_sem);
    sem_unlink(SEM_STATE);

    mq_unlink(MQ_EVENTS);
    mq_unlink(MQ_CMD);
}

/* ======================= sekcja krytyczna =================================== */
void lock_state(void)
{
    /* sem_wait może zostać przerwany sygnałem (EINTR) - wtedy próbujemy ponownie */
    while (sem_wait(state_sem) == -1 && errno == EINTR)
        ;
}

void unlock_state(void)
{
    sem_post(state_sem);
}

void set_cond(unsigned bit, int on)
{
    /* odczyt-modyfikacja-zapis wspólnej maski -> wolno tylko pod lock_state() */
    if (on) shm->cond |= bit;
    else    shm->cond &= ~bit;
}

/* ======================= powiadamianie sterowników ========================== */
void notify_controllers(void)
{
    sem_post(&shm->notify[P_GRID]);
    sem_post(&shm->notify[P_INVERTER]);
    sem_post(&shm->notify[P_TRACKER]);
    sem_post(&shm->notify[P_THERMAL]);
}

void wait_for_data(int id)
{
    sem_wait(&shm->notify[id]);                    /* śpij do nowych danych (lub sygnału) */
    while (sem_trywait(&shm->notify[id]) == 0)     /* pomiń nadmiarowe powiadomienia      */
        ;
}

/* ======================= sygnały ============================================ */
static void on_signal(int sig)
{
    (void)sig;
    stop_flag = 1;          /* w handlerze tylko ustawiamy flagę */
}

void setup_signals(int is_child)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sa.sa_flags   = 0;      /* bez SA_RESTART: sem_wait/mq_receive/sleep zostaną przerwane */
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);

    if (is_child)
        sa.sa_handler = SIG_IGN;   /* Ctrl+C obsługuje tylko nadzorca */
    sigaction(SIGINT, &sa, NULL);
}

/* ======================= logi i zdarzenia =================================== */
void log_msg(const char *fmt, ...)
{
    char text[256], ts[16];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);

    time_t t = time(NULL);
    strftime(ts, sizeof ts, "%H:%M:%S", localtime(&t));
    printf("%s [%-10s] %s\n", ts, proc_name, text);
    fflush(stdout);
}

void send_event(alarm_t level, const char *fmt, ...)
{
    static mqd_t q = (mqd_t)-1;
    if (q == (mqd_t)-1)
        q = mq_open(MQ_EVENTS, O_WRONLY | O_NONBLOCK);   /* nie blokuj sterownika */

    pv_event_t ev;
    memset(&ev, 0, sizeof ev);
    ev.level = level;
    snprintf(ev.src, sizeof ev.src, "%s", proc_name);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ev.text, sizeof ev.text, fmt, ap);
    va_end(ap);

    /* priorytet = poziom alarmu -> CRIT zostanie odebrany jako pierwszy */
    if (mq_send(q, (char *)&ev, sizeof ev, level) == -1)
        log_msg("(kolejka zdarzeń pełna) %s", ev.text);
}

/* ======================= timer "przez N sekund" ============================= */
int held_for(hold_t *h, int condition, int seconds)
{
    if (!condition) {                 /* warunek przerwany - liczymy od nowa */
        h->active = 0;
        return 0;
    }
    if (!h->active) {                 /* warunek właśnie zaczął być spełniony */
        h->active = 1;
        h->since  = time(NULL);
    }
    return time(NULL) - h->since >= seconds / shm->time_scale;
}

/* ======================= nazwy stanów ======================================= */
const char *mode_str(sys_mode_t m)
{
    const char *s[] = { "RUN", "MAINTENANCE", "SHUTDOWN" };
    return s[m];
}
const char *inv_str(inv_state_t v)
{
    const char *s[] = { "OFF", "STANDBY", "MPPT", "LIMITED", "FAULT" };
    return s[v];
}
const char *trk_str(trk_state_t v)
{
    const char *s[] = { "TRACKING", "STOW", "NIGHT" };
    return s[v];
}
const char *alarm_str(alarm_t a)
{
    const char *s[] = { "NONE", "WARN", "CRIT" };
    return s[a];
}
