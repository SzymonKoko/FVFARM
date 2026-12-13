/*
 * pv.h - wspólne definicje systemu sterowania farmą fotowoltaiczną
 *
 *  - nazwy obiektów IPC (POSIX),
 *  - progi algorytmu z tematu projektu,
 *  - typy komunikatów,
 *  - układ pamięci dzielonej (struktura pv_shm_t).
 */
#ifndef PV_H
#define PV_H

#include <semaphore.h>
#include <stdint.h>
#include <sys/types.h>

/* ---------- nazwy obiektów IPC (widoczne w /dev/shm i /dev/mqueue) ---------- */
#define SHM_NAME      "/pv_shm"       /* pamięć dzielona                         */
#define SEM_STATE     "/pv_state"     /* semafor nazwany chroniący stan systemu  */
#define MQ_EVENTS     "/pv_events"    /* kolejka zdarzeń:   P1..P8 -> P7 alarm   */
#define MQ_CMD        "/pv_cmd"       /* kolejka poleceń:   pvctl  -> P8 admin   */
#define MQ_REPLY_FMT  "/pv_reply_%d"  /* kolejka odpowiedzi: P8 -> pvctl (pid)   */

/* ---------- pliki ---------- */
#define CRED_FILE     "pvfarm.cred"        /* admin:$6$sól$hash  (openssl passwd -6) */
#define KEY_FILE      "pvfarm.key"         /* klucz HMAC (openssl rand -out ... 32)  */
#define ENERGY_FILE   "pvfarm_energy.dat"
#define ALARM_LOG     "pvfarm_alarms.log"
#define UDP_PORT      5555

/* ---------- progi algorytmu (temat projektu) ---------- */
#define DAY_G_ON        50.0f   /* g > 50 przez 60 s  -> dzień        */
#define DAY_HOLD_S      60
#define NIGHT_G_OFF     20.0f   /* g < 20 przez 300 s -> noc          */
#define NIGHT_HOLD_S    300
#define WIND_STOW       18.0f   /* wiatr > 18 -> STOW                 */
#define WIND_CALM       12.0f   /* wiatr < 12 przez 600 s -> powrót   */
#define WIND_CALM_S     600
#define V_WARN_LO       207.0f
#define V_WARN_HI       253.0f
#define V_CRIT_LO       184.0f
#define V_CRIT_HI       264.0f
#define F_WARN_LO       49.5f
#define F_WARN_HI       50.5f
#define F_CRIT_LO       47.5f
#define F_CRIT_HI       51.5f
#define GRID_OK_S       60      /* sieć w normie przez 60 s -> GCB=1  */
#define VDC_MAX         900.0f
#define IDC_MAX         14.0f
#define VDC_MIN         150.0f
#define FAN_ON_T        40.0f
#define FAN_OFF_T       35.0f
#define TINV_DERATE_T   70.0f   /* -> moc 50 %         */
#define TINV_TRIP_T     80.0f   /* -> falowniki OFF    */
#define TMOD_WARN_T     85.0f
#define EFFICIENCY      0.97

/* ---------- czujniki (aktorzy) ---------- */
enum { S_IRR, S_TMOD, S_WIND, S_VGRID, S_FGRID,
       S_VDC_A, S_VDC_B, S_IDC_A, S_IDC_B, S_TINV, S_COUNT };

typedef struct {
    const char *name;
    const char *unit;
    float min, max;          /* dopuszczalny zakres (sprawdza P1) */
} sensor_info_t;

extern const sensor_info_t SENSOR_INFO[S_COUNT];

/* komunikat od czujnika = element bufora producent-konsument */
typedef struct {
    int   sensor;
    float value;
} sensor_frame_t;

/* ---------- bufor cykliczny producent-konsument ---------- */
#define RING_SIZE 16

typedef struct {
    sem_t mutex;             /* binarny (1): wyłączny dostęp do bufora   */
    sem_t empty;             /* zliczający (16): liczba wolnych miejsc   */
    sem_t full;              /* zliczający (0): liczba elementów         */
    int   in;                /* indeks zapisu (producent)                */
    int   out;               /* indeks odczytu (konsument)               */
    sensor_frame_t buf[RING_SIZE];
} ring_t;

/* ---------- stany obiektów ---------- */
typedef enum { MODE_RUN, MODE_MAINTENANCE, MODE_SHUTDOWN } sys_mode_t;
typedef enum { INV_OFF, INV_STANDBY, INV_MPPT, INV_LIMITED, INV_FAULT } inv_state_t;
typedef enum { TRK_TRACKING, TRK_STOW, TRK_NIGHT } trk_state_t;
typedef enum { ALARM_NONE, ALARM_WARN, ALARM_CRIT } alarm_t;

/* przyczyny alarmów - bity maski "cond" */
#define C_SENSOR     0x001   /* WARN: czujnik poza zakresem */
#define C_WIND       0x002   /* WARN */
#define C_GRID_WARN  0x004   /* WARN */
#define C_GRID_CRIT  0x008   /* CRIT */
#define C_INVA_FAULT 0x010   /* CRIT */
#define C_INVB_FAULT 0x020   /* CRIT */
#define C_TINV_HOT   0x040   /* WARN */
#define C_TINV_TRIP  0x080   /* CRIT */
#define C_TMOD_HOT   0x100   /* WARN */
#define C_CRIT_MASK  (C_GRID_CRIT | C_INVA_FAULT | C_INVB_FAULT | C_TINV_TRIP)

/* ---------- tablica procesów ---------- */
enum { P_SENSORS, P_GRID, P_INVERTER, P_TRACKER, P_THERMAL,
       P_ENERGY, P_ALARM, P_ADMIN, P_NETGW, P_COUNT };

typedef enum { PS_NONE, PS_RUNNING, PS_EXITED, PS_FAILED } proc_state_t;

typedef struct {
    char         name[16];
    pid_t        pid;
    proc_state_t state;
    int          restarts;
} proc_info_t;

/* ---------- PAMIĘĆ DZIELONA ---------- */
typedef struct {
    pid_t       supervisor_pid;   /* stałe - ustawiane przed fork()  */
    int         time_scale;

    /* --- chronione semaforem SEM_STATE (lock_state/unlock_state) --- */
    float       meas[S_COUNT];    /* pomiary                  (pisze P1) */
    int         meas_ok[S_COUNT]; /* 1 = pomiar poprawny      (pisze P1) */
    sys_mode_t  mode;             /* tryb systemu             (pisze P8) */
    int         daylight;         /* 1 = dzień                (pisze P4) */
    int         gcb;              /* stycznik 0/1             (pisze P2) */
    inv_state_t inv[2];           /* falowniki A, B           (pisze P3) */
    int         inv_limit[2];     /* limit mocy [%]           (pisze P3) */
    int         admin_limit;      /* limit od operatora [%]   (pisze P8) */
    trk_state_t trk;              /* trackery                 (pisze P4) */
    int         fan;              /* wentylacja 0/1           (pisze P5) */
    int         thermal_level;    /* 0 / 1 (>70C) / 2 (>80C)  (pisze P5) */
    alarm_t     alarm;            /* sygnalizator alarmu      (pisze P7) */
    unsigned    cond;             /* maska przyczyn C_*  (piszą P1..P5)  */
    unsigned    ack_count;        /* licznik poleceń ack      (pisze P8) */
    double      energy_wh;        /* licznik energii          (pisze P6) */
    double      power_w;          /*                          (pisze P6) */
    proc_info_t proc[P_COUNT];    /* tablica procesów     (nadzorca)     */

    /* --- semafory NIENAZWANE umieszczone w pamięci dzielonej --- */
    sem_t       notify[P_COUNT];  /* "są nowe dane" - P1 budzi sterowniki */
    ring_t      ring;             /* bufor producent-konsument            */
} pv_shm_t;

/* ---------- komunikaty w kolejkach ---------- */
typedef struct {            /* MQ_EVENTS */
    int  level;             /* ALARM_NONE = informacja, WARN, CRIT */
    char src[16];
    char text[112];
} pv_event_t;

typedef struct {            /* MQ_CMD */
    pid_t client;           /* pid klienta -> nazwa kolejki odpowiedzi */
    char  line[128];
} pv_cmd_t;

typedef struct {            /* MQ_REPLY_FMT */
    int  ok;
    char text[2000];
} pv_reply_t;

/* ---------- pakiet UDP od czujnika sieciowego (opcja) ---------- */
#define UDP_MAX_AGE_US  2000000   /* pakiet starszy/nowszy niż 2 s od zegara bramki -> odrzucony */

typedef struct __attribute__((packed)) {
    uint8_t  sensor;
    uint64_t ts_us;          /* znacznik czasu nadawcy [us od 1970], ściśle rosnący, htobe64 */
    uint32_t value;          /* float jako 32 bity, htonl */
    uint8_t  mac[32];        /* HMAC-SHA256 (OpenSSL) z pól powyżej - także z ts_us */
} udp_packet_t;

#endif
