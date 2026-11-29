# 9. Sieć – czujniki przez UDP (opcja)

## Teoria

**Gniazdo (socket)** – punkt końcowy komunikacji sieciowej (adres IP + port).

| | TCP | UDP |
|---|---|---|
| połączenie | tak | nie |
| gwarancja dostarczenia | tak (retransmisje) | nie |
| opóźnienie | zmienne | małe |
| wiadomości | strumień bajtów | osobne datagramy |

**Dlaczego UDP dla czujników?** Pomiary są cykliczne: zgubiony pomiar zastąpi następny za 0,5 s.
Ponowne wysyłanie starego pomiaru (TCP) tylko opóźniałoby nowe dane.

```
P9 netgw (odbiorca)              pvsim -u (nadawca)
socket(AF_INET, SOCK_DGRAM)      socket(AF_INET, SOCK_DGRAM)
bind(0.0.0.0:5555)
recvfrom()   ◀──── datagram ──── sendto(IP:5555)
```

`htonl()` / `ntohl()` – zamiana kolejności bajtów na sieciową i z powrotem (różne procesory
zapisują liczby różnie).

## W projekcie

`pvfarm -u` uruchamia P9, który odbiera datagramy i wkłada je do **tego samego bufora** co `pvsim`.
Dla P1 nic się nie zmienia – transport jest oddzielony od sterowania.

Pakiet – [include/pv.h:167](../include/pv.h#L167):

```c
typedef struct __attribute__((packed)) {
    uint8_t  sensor;
    uint64_t ts_us;          /* znacznik czasu nadawcy [us od 1970], ściśle rosnący, htobe64 */
    uint32_t value;          /* float jako 32 bity, htonl */
    uint8_t  mac[32];        /* HMAC-SHA256 (OpenSSL) z pól powyżej - także z ts_us */
} udp_packet_t;
```

`packed` – bez pustych bajtów między polami, układ identyczny u nadawcy i odbiorcy (45 bajtów).
`ts_us` chroni przed powtórzeniem pakietu – opis w [10_kryptografia.md](10_kryptografia.md).

Odbiorca – [src/p9_netgw.c:37](../src/p9_netgw.c#L37):

```c
int sock = socket(AF_INET, SOCK_DGRAM, 0);
struct sockaddr_in addr = { 0 };
addr.sin_family = AF_INET;
addr.sin_addr.s_addr = htonl(INADDR_ANY);
addr.sin_port = htons(UDP_PORT);
if (bind(sock, (struct sockaddr *)&addr, sizeof addr) == -1) {
...
if (recvfrom(sock, &pkt, sizeof pkt, 0, (struct sockaddr *)&from, &len) != sizeof pkt)
    continue;                              /* przerwane sygnałem / zły rozmiar */
```

Nadawca – [tools/pvsim.c:151](../tools/pvsim.c#L151):

```c
pkt.sensor = (uint8_t)s;
pkt.ts_us  = htobe64(next_ts_us());   /* ochrona przed powtórzeniem */
pkt.value  = htonl(bits);
HMAC(EVP_sha256(), key, sizeof key, (unsigned char *)&pkt,
     offsetof(udp_packet_t, mac), pkt.mac, &len);
sendto(sock, &pkt, sizeof pkt, 0, (struct sockaddr *)&dst, sizeof dst);
```

Podpis HMAC – w [10_kryptografia.md](10_kryptografia.md).

## Konfiguracja

UDP/IPv4, port 5555, nasłuch na wszystkich interfejsach, 20 datagramów/s, klucz `pvfarm.key`
po obu stronach. Na dwóch komputerach: skopiować `pvfarm.key`, uruchomić `pvsim -u <IP_serwera>`,
w zaporze otworzyć UDP 5555. Podgląd ruchu: `sudo tcpdump -i lo udp port 5555 -X`.

## Pytania

- *Dlaczego UDP?* – cykliczne pomiary, ważna świeżość, małe opóźnienie.
- *Co, gdy pakiet zginie?* – następny przyjdzie za 0,5 s.
- *Co, gdy pakiety przyjdą w złej kolejności?* – starszy od już przyjętego zostanie odrzucony (`ts_us <= last_ts`); dla cyklicznych pomiarów to bez znaczenia – liczy się najświeższy.
- *Co robi `bind`?* – przypisuje gniazdu port, na którym odbiera.
- *Po co `htonl`?* – jednolita kolejność bajtów w sieci.
