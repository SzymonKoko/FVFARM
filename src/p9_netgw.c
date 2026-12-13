/*
 * P9 netgw - (opcjonalna) bramka dla czujników sieciowych: UDP -> bufor
 *
 * Czujnik wysyła datagram UDP podpisany HMAC-SHA256 (OpenSSL) wspólnym kluczem
 * z pliku KEY_FILE. Bramka sprawdza podpis - pakiety podrobione lub zmienione
 * są odrzucane - i wkłada ramkę do bufora (drugi PRODUCENT obok pvsim).
 *
 * Ochrona przed POWTÓRZENIEM (replay): podpisany jest też znacznik czasu ts_us.
 * Odrzucamy pakiet, którego ts_us
 *   - nie jest większy od ostatnio przyjętego (kopia starego pakietu), albo
 *   - różni się od zegara bramki o więcej niż UDP_MAX_AGE_US (pakiet stary -
 *     chroni także po restarcie P9, gdy last_ts zaczyna się od zera).
 * Zmiana ts_us przez napastnika psuje podpis HMAC.
 */
#include <arpa/inet.h>
#include <endian.h>
#include <time.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include "common.h"

void run_netgw(void)
{
    unsigned char key[32];
    FILE *kf = fopen(KEY_FILE, "rb");
    if (!kf || fread(key, 1, sizeof key, kf) != sizeof key) {
        log_msg("brak klucza %s (openssl rand -out %s 32)", KEY_FILE, KEY_FILE);
        return;
    }
    fclose(kf);

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(UDP_PORT);
    if (bind(sock, (struct sockaddr *)&addr, sizeof addr) == -1) {
        perror("bind");
        return;
    }
    log_msg("start - nasłuch UDP na porcie %d", UDP_PORT);
    int rejected = 0, replayed = 0;
    uint64_t last_ts = 0;                          /* znacznik ostatniego przyjętego pakietu */

    while (!stop_flag) {
        udp_packet_t pkt;
        struct sockaddr_in from;
        socklen_t len = sizeof from;
        if (recvfrom(sock, &pkt, sizeof pkt, 0, (struct sockaddr *)&from, &len) != sizeof pkt)
            continue;                              /* przerwane sygnałem / zły rozmiar */

        /* weryfikacja podpisu HMAC-SHA256 (OpenSSL) */
        unsigned char mac[32];
        unsigned int mac_len;
        HMAC(EVP_sha256(), key, sizeof key, (unsigned char *)&pkt,
             offsetof(udp_packet_t, mac), mac, &mac_len);
        if (CRYPTO_memcmp(mac, pkt.mac, 32) != 0) {   /* porównanie w stałym czasie */
            if (++rejected <= 3)
                log_msg("ODRZUCONO pakiet z %s - błędny podpis HMAC", inet_ntoa(from.sin_addr));
            continue;
        }

        /* ochrona przed powtórzeniem - podpis jest poprawny, sprawdź świeżość */
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        int64_t now = (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
        uint64_t ts = be64toh(pkt.ts_us);
        int64_t age = now - (int64_t)ts;
        if (ts <= last_ts || age > UDP_MAX_AGE_US || age < -UDP_MAX_AGE_US) {
            if (++replayed <= 3)
                log_msg("ODRZUCONO pakiet z %s - powtórzony lub nieaktualny (wiek %.1f s)",
                        inet_ntoa(from.sin_addr), age / 1e6);
            continue;
        }
        last_ts = ts;

        uint32_t bits = ntohl(pkt.value);
        sensor_frame_t f;
        f.sensor = pkt.sensor;
        memcpy(&f.value, &bits, sizeof f.value);
        ring_put(&shm->ring, &f);                  /* PRODUCENT */
    }
    close(sock);
    log_msg("koniec pracy (odrzucono: %d z błędnym podpisem, %d powtórzonych/nieaktualnych)",
            rejected, replayed);
}
