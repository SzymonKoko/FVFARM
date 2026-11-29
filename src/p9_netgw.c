/*
 * P9 netgw - (opcjonalna) bramka dla czujników sieciowych: UDP -> bufor
 *
 * Czujnik wysyła datagram UDP podpisany HMAC-SHA256 (OpenSSL) wspólnym kluczem
 * z pliku KEY_FILE. Bramka sprawdza podpis - pakiety podrobione lub zmienione
 * są odrzucane - i wkłada ramkę do bufora (drugi PRODUCENT obok pvsim).
 */
#include <arpa/inet.h>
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
    int rejected = 0;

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

        uint32_t bits = ntohl(pkt.value);
        sensor_frame_t f;
        f.sensor = pkt.sensor;
        memcpy(&f.value, &bits, sizeof f.value);
        ring_put(&shm->ring, &f);                  /* PRODUCENT */
    }
    close(sock);
    log_msg("koniec pracy (odrzucono %d pakietów)", rejected);
}
