# 10. Kryptografia – gotowe biblioteki: OpenSSL i libcrypt

Nie piszemy własnych algorytmów kryptograficznych – to łatwo zrobić źle. Używamy sprawdzonych bibliotek:

| Zadanie | Narzędzie |
|---|---|
| hash hasła administratora | `openssl passwd -6` (tworzenie), `crypt()` z **libcrypt** (sprawdzanie) |
| klucz dla czujników sieciowych | `openssl rand -out pvfarm.key 32` |
| podpis pakietów UDP | `HMAC(EVP_sha256(), ...)` z **OpenSSL** (libcrypto) |
| porównanie podpisów | `CRYPTO_memcmp()` z OpenSSL |

## Pojęcia

- **Funkcja skrótu (hash)** – z dowolnych danych robi krótki „odcisk”. Jednokierunkowa: z hasha nie
  da się odtworzyć hasła. Hasła się **haszuje**, nie szyfruje.
- **Sól** – losowy ciąg dodawany do hasła przed haszowaniem i zapisywany obok hasha. Te same hasła
  dają różne hashe, a gotowe tablice hashy (rainbow tables) przestają działać.
- **SHA-512-crypt (`$6$`)** – format haseł z `/etc/shadow` w Linuksie: `$6$sól$hash`, z tysiącami rund
  haszowania (spowalnia zgadywanie).
- **HMAC** – podpis wiadomości tajnym kluczem. Kto nie zna klucza, nie podrobi podpisu, a każda
  zmiana treści psuje podpis. Daje **autentyczność i integralność**, nie poufność (nie szyfruje).
- **Porównanie w stałym czasie** – `memcmp` kończy przy pierwszej różnicy, więc po czasie odpowiedzi
  można by zgadywać podpis bajt po bajcie. `CRYPTO_memcmp` zawsze porównuje wszystko.

## 1. Logowanie administratora

![Hasło: openssl passwd -6 zapisuje hash z solą, przy logowaniu crypt() liczy hash ponownie z tą samą solą](diagrams/haslo.svg)

Tworzenie konta (`make setup`):

```bash
echo "admin:$(openssl passwd -6 'tajne_haslo')" > pvfarm.cred
```

Plik wygląda tak (sól jest losowa przy każdym wywołaniu):

```
admin:$6$Zt2iN0k1ydvBEQJm$9n1Hq...dlugi_hash...
```

Sprawdzanie w P8 – [src/p8_admin.c:44](../src/p8_admin.c#L44):

```c
static int check_password(const char *user, const char *pass)
{
    ...
        if (strcmp(line, user) != 0) continue;
        /* crypt() bierze algorytm i sól z zapisanego hasha i liczy hash podanego hasła */
        char *h = crypt(pass, hash);
        ok = h != NULL && strcmp(h, hash) == 0;
    ...
}
```

`crypt(hasło, zapisany_hash)` odczytuje z zapisanego hasha algorytm (`$6$`) i sól, liczy hash
podanego hasła tą samą metodą. Jeśli wynik jest identyczny, hasło jest poprawne. Hasło nigdzie nie
jest zapisane.

Dodatkowo – [src/p8_admin.c:146](../src/p8_admin.c#L146):

- bez zalogowania P8 odrzuca polecenia („najpierw: login”),
- błędne hasło → zdarzenie WARN w dzienniku i `sleep(1)` (utrudnia zgadywanie),
- komunikat „błędny login **lub** hasło” nie zdradza, czy użytkownik istnieje,
- `pvctl` czyta hasło funkcją `getpass()` – bez wyświetlania na ekranie ([tools/pvctl.c:43](../tools/pvctl.c#L43)).

## 2. Podpis pakietów UDP – HMAC-SHA256 z OpenSSL

![HMAC: nadawca podpisuje dane razem ze znacznikiem czasu ts_us, odbiorca liczy podpis jeszcze raz, porównuje go w stałym czasie, a potem sprawdza, czy pakiet jest świeży](diagrams/hmac.svg)

Nadawca (`pvsim`) – [tools/pvsim.c:155](../tools/pvsim.c#L155):

```c
HMAC(EVP_sha256(), key, sizeof key, (unsigned char *)&pkt,
     offsetof(udp_packet_t, mac), pkt.mac, &len);
```

Odbiorca (P9) – [src/p9_netgw.c:57](../src/p9_netgw.c#L57):

```c
/* weryfikacja podpisu HMAC-SHA256 (OpenSSL) */
unsigned char mac[32];
unsigned int mac_len;
HMAC(EVP_sha256(), key, sizeof key, (unsigned char *)&pkt,
     offsetof(udp_packet_t, mac), mac, &mac_len);
if (CRYPTO_memcmp(mac, pkt.mac, 32) != 0) {   /* porównanie w stałym czasie */
    ...
    continue;
}
```

Odbiorca liczy podpis jeszcze raz tym samym kluczem i porównuje z otrzymanym. Pakiet zmieniony
po drodze albo wysłany przez kogoś bez klucza zostaje odrzucony.

Pokaz:

```bash
openssl rand -out fake.key 32
./bin/pvsim -u 127.0.0.1 -k fake.key
# log pvfarm: [netgw] ODRZUCONO pakiet z 127.0.0.1 - błędny podpis HMAC
```

## 3. Ochrona przed powtórzeniem (replay)

Sam podpis nie wystarcza: napastnik może **nagrać** prawdziwy pakiet (np. `vdca=950 V`) i wysłać go
ponownie później – podpis dalej jest poprawny, więc bez dodatkowej ochrony wywołałby awarię falownika.

Dlatego każdy pakiet ma **znacznik czasu `ts_us`** (mikrosekundy od 1970, ściśle rosnący), objęty
podpisem HMAC. Nadawca bierze go z zegara, a gdy dwa pakiety wypadną w tej samej mikrosekundzie,
dodaje 1 – [tools/pvsim.c:36](../tools/pvsim.c#L36):

```c
clock_gettime(CLOCK_REALTIME, &t);
uint64_t now = (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
if (now <= last) now = last + 1;
return last = now;
```

Bramka P9 po sprawdzeniu podpisu odrzuca pakiet, gdy – [src/p9_netgw.c:74](../src/p9_netgw.c#L74):

```c
if (ts <= last_ts || age > UDP_MAX_AGE_US || age < -UDP_MAX_AGE_US) {
    /* ODRZUCONO - powtórzony lub nieaktualny */
}
last_ts = ts;
```

- `ts <= last_ts` – kopia pakietu, który już był (albo starszy od przyjętego),
- `|teraz − ts| > 2 s` – pakiet stary; działa też po restarcie P9, gdy `last_ts` zaczyna od 0,
- zmiana `ts_us` na świeży bez znajomości klucza psuje podpis → „błędny podpis HMAC”.

Warunek: zegary nadawcy i bramki zgodne z dokładnością do 2 s (ten sam komputer albo NTP).

## Ograniczenia (uczciwie na obronie)

- UDP jest **podpisany, ale nie szyfrowany** – podsłuch widzi wartości. Pełne rozwiązanie: **DTLS**
  (TLS dla UDP, też jest w OpenSSL), ale wymaga certyfikatów i jest bardziej złożone.
- Jeden nadawca na bramkę: dwa `pvsim` naraz miałyby przeplatane znaczniki i część pakietów byłaby odrzucana (rozwiązanie: `last_ts` osobno dla każdego nadawcy).
- Hasło idzie lokalną kolejką bez szyfrowania; chroni ją prawo dostępu 0600.

## Pytania

- *Jak przechowujecie hasło?* – jako hash SHA-512-crypt z losową solą (format `/etc/shadow`), utworzony `openssl passwd -6`.
- *Jak je sprawdzacie?* – `crypt(podane_hasło, zapisany_hash)` i porównanie wyniku z zapisanym hashem.
- *Po co sól?* – te same hasła mają różne hashe, gotowe tablice nie działają.
- *Czym HMAC różni się od zwykłego hasha?* – zwykły hash policzy każdy, HMAC wymaga tajnego klucza.
- *Dlaczego nie własna implementacja?* – kryptografię łatwo zepsuć; biblioteki są przetestowane i utrzymywane.
