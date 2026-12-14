# Materiały do nauki – obrona projektu

Każdy plik: **teoria w skrócie → gdzie w projekcie (prawdziwy kod, link do linii) → pytania**.

Na obronie liczą się **logika i architektura** oraz szybka odpowiedź na pytanie *„który plik / która
funkcja odpowiada za X?”*. Kolejność nauki: 00 (architektura) → 11 (algorytm) → 13 (mapa kodu) →
12 (pytania), a pozostałe tematy jako uzupełnienie.

| # | Zagadnienie | Plik |
|---|---|---|
| 0 | Architektura – zacznij tutaj | [00_architektura.md](00_architektura.md) |
| 1 | Procesy: `fork`, `waitpid`, zombie, tablica procesów | [01_procesy.md](01_procesy.md) |
| 2 | Pamięć dzielona: `shm_open`, `mmap` | [02_pamiec_dzielona.md](02_pamiec_dzielona.md) |
| 3 | Semafory | [03_semafory.md](03_semafory.md) |
| 4 | Data race i sekcja krytyczna | [04_data_race.md](04_data_race.md) |
| 5 | Producent–konsument | [05_producent_konsument.md](05_producent_konsument.md) |
| 6 | Kolejki komunikatów | [06_kolejki_komunikatow.md](06_kolejki_komunikatow.md) |
| 7 | Sygnały | [07_sygnaly.md](07_sygnaly.md) |
| 8 | Zakleszczenie | [08_zakleszczenie.md](08_zakleszczenie.md) |
| 9 | Sieć UDP | [09_siec_udp.md](09_siec_udp.md) |
| 10 | Kryptografia (OpenSSL, crypt) | [10_kryptografia.md](10_kryptografia.md) |
| 11 | Algorytm sterowania | [11_algorytm_sterowania.md](11_algorytm_sterowania.md) |
| 12 | Pytania na obronę – logika, „co się stanie, gdy…”, ograniczenia | [12_pytania_na_obrone.md](12_pytania_na_obrone.md) |
| 13 | Mapa kodu – który plik / funkcja odpowiada za co | [13_mapa_kodu.md](13_mapa_kodu.md) |

## Plan pokazu (25 min)

1. Temat, aktorzy, obiekty – [DOKUMENTACJA.md](../DOKUMENTACJA.md) (3 min)
2. Architektura + `ls /dev/shm /dev/mqueue` w trakcie pracy (5 min)
3. Na żywo: `pvfarm -t 30`, `pvsim`, `pvctl`: `status`, `storm`, `gridcrit`, `dcfault a` + `ack`, `ps`, `restart thermal` (6 min)
4. Data race: `race_demo unsafe` / `safe` + gdzie są sekcje krytyczne (4 min)
5. Producent–konsument: [src/ring.c](../src/ring.c) (4 min)
6. Bonus: UDP + HMAC (podpis złym kluczem odrzucony), logowanie, `shutdown` (3 min)
