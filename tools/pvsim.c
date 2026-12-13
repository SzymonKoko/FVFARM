/*
 * pvsim - SYMULATOR CZUJNIKÓW (program zewnętrzny wobec systemu sterowania)
 *
 * Co 0,5 s wysyła komunikat od każdego czujnika - jest PRODUCENTEM:
 *   domyślnie : do bufora w pamięci dzielonej (ring_put)
 *   -u HOST   : datagramami UDP podpisanymi HMAC-SHA256 do bramki P9
 *
 * Scenariusze wpisuje się z klawiatury (help).
 * Użycie: ./bin/pvsim [-u host] [-k plik_klucza]
 */
#include <arpa/inet.h>
#include <endian.h>
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include "common.h"

static float val[S_COUNT];     /* aktualne wartości "otoczenia" */

/* czy system sterowania jeszcze działa? (tryb pamięci dzielonej)
 * mode czytamy bez semafora - pvsim nie ma SEM_STATE, a to pojedynczy int */
static int farm_alive(void)
{
    if (shm->mode == MODE_SHUTDOWN) return 0;                 /* zamykanie w toku   */
    return kill(shm->supervisor_pid, 0) == 0 || errno == EPERM; /* nadzorca istnieje? */
}

/* znacznik czasu do pakietu UDP: mikrosekundy, zawsze większy od poprzedniego */
static uint64_t next_ts_us(void)
{
    static uint64_t last = 0;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    uint64_t now = (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
    if (now <= last) now = last + 1;
    return last = now;
}

static void day(void)
{
    val[S_IRR] = 800;   val[S_TMOD] = 45;  val[S_WIND] = 5;
    val[S_VGRID] = 230; val[S_FGRID] = 50;
    val[S_VDC_A] = 620; val[S_VDC_B] = 610;
    val[S_IDC_A] = 8.5; val[S_IDC_B] = 8.2;
    val[S_TINV] = 32;
}

static void night(void)
{
    val[S_IRR] = 0;  val[S_TMOD] = 12;
    val[S_VDC_A] = val[S_VDC_B] = 20;
    val[S_IDC_A] = val[S_IDC_B] = 0;
    val[S_TINV] = 20;
}

static void command(const char *line)
{
    char a[32] = "", b[32] = "";
    sscanf(line, "%31s %31s", a, b);
    if      (!strcmp(a, "day"))       day();
    else if (!strcmp(a, "night"))     night();
    else if (!strcmp(a, "storm"))     val[S_WIND] = 25;
    else if (!strcmp(a, "calm"))      val[S_WIND] = 5;
    else if (!strcmp(a, "gridfault")) val[S_VGRID] = 260;
    else if (!strcmp(a, "gridcrit"))  val[S_VGRID] = 270;
    else if (!strcmp(a, "gridok"))    val[S_VGRID] = 230;
    else if (!strcmp(a, "hot"))       val[S_TINV] = 75;
    else if (!strcmp(a, "overheat"))  val[S_TINV] = 85;
    else if (!strcmp(a, "cool"))      val[S_TINV] = 30;
    else if (!strcmp(a, "dcfault"))   val[!strcmp(b, "b") ? S_VDC_B : S_VDC_A] = 950;
    else if (!strcmp(a, "dcok"))      { val[S_VDC_A] = 620; val[S_VDC_B] = 610; }
    else if (!strcmp(a, "badsensor")) val[S_IRR] = 2000;
    else if (!strcmp(a, "set")) {
        float v = 0;
        sscanf(line, "%*s %*s %f", &v);
        for (int i = 0; i < S_COUNT; i++)
            if (!strcmp(b, SENSOR_INFO[i].name)) val[i] = v;
    } else {
        printf("scenariusze: day night storm calm gridfault gridcrit gridok hot overheat cool\n"
               "             dcfault a|b dcok badsensor set <czujnik> <wartość>\n");
        return;
    }
    printf("[pvsim] %s\n", line);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    const char *host = NULL, *keyfile = KEY_FILE;
    int opt;
    while ((opt = getopt(argc, argv, "u:k:")) != -1) {
        if (opt == 'u') host = optarg;
        else if (opt == 'k') keyfile = optarg;
        else { fprintf(stderr, "Użycie: %s [-u host] [-k klucz]\n", argv[0]); return 1; }
    }
    day();

    int sock = -1;
    struct sockaddr_in dst = { 0 };
    unsigned char key[32];
    if (host) {                                    /* tryb sieciowy */
        FILE *kf = fopen(keyfile, "rb");
        if (!kf || fread(key, 1, sizeof key, kf) != sizeof key) { fprintf(stderr, "brak klucza %s\n", keyfile); return 1; }
        fclose(kf);
        struct hostent *he = gethostbyname(host);
        if (!he) { fprintf(stderr, "nieznany host %s\n", host); return 1; }
        dst.sin_family = AF_INET;
        dst.sin_port = htons(UDP_PORT);
        memcpy(&dst.sin_addr, he->h_addr_list[0], sizeof dst.sin_addr);
        sock = socket(AF_INET, SOCK_DGRAM, 0);
        printf("[pvsim] UDP -> %s:%d\n", host, UDP_PORT);
    } else {                                       /* tryb pamięci dzielonej */
        if (ipc_attach() != 0) return 1;
        printf("[pvsim] pamięć dzielona %s - producent bufora\n", SHM_NAME);
    }
    fflush(stdout);

    setvbuf(stdin, NULL, _IONBF, 0);   /* bez bufora stdio - poll() widzi każdą linię */
    int stdin_open = 1;

    for (;;) {
        /* czekaj na polecenie z klawiatury maks. 0,5 s */
        struct pollfd p = { .fd = 0, .events = POLLIN };
        if (stdin_open && poll(&p, 1, 500) > 0) {
            char line[128];
            if (fgets(line, sizeof line, stdin)) {
                line[strcspn(line, "\n")] = '\0';
                if (!strcmp(line, "quit")) break;
                command(line);
            } else {
                stdin_open = 0;                    /* koniec wejścia - dalej nadajemy */
            }
            continue;
        }
        if (!stdin_open) usleep(500000);

        /* jeden cykl: komunikat od każdego czujnika (z małym szumem) */
        for (int s = 0; s < S_COUNT; s++) {
            sensor_frame_t f = { s, val[s] * (1.0f + (rand() % 21 - 10) / 1000.0f) };
            if (host) {
                udp_packet_t pkt;
                uint32_t bits;
                memcpy(&bits, &f.value, sizeof bits);
                pkt.sensor = (uint8_t)s;
                pkt.ts_us  = htobe64(next_ts_us());   /* ochrona przed powtórzeniem */
                pkt.value  = htonl(bits);
                unsigned int len;
                HMAC(EVP_sha256(), key, sizeof key, (unsigned char *)&pkt,
                     offsetof(udp_packet_t, mac), pkt.mac, &len);
                sendto(sock, &pkt, sizeof pkt, 0, (struct sockaddr *)&dst, sizeof dst);
            } else if (ring_put_timed(&shm->ring, &f, 1000) == -1) {   /* PRODUCENT */
                /* bufor pełny od 1 s: konsument P1 nie odbiera - nie zawieszaj się */
                if (!farm_alive()) break;
                printf("[pvsim] bufor pełny - P1 nie odbiera, pomijam cykl\n");
                fflush(stdout);
                break;
            }
        }
        if (!host && !farm_alive()) {                 /* pvfarm zamknięty */
            printf("[pvsim] pvfarm zakończył pracę - koniec symulatora\n");
            break;
        }
    }
    return 0;
}
