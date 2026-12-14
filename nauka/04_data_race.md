# 4. Data race i sekcja krytyczna

## Teoria

**Data race** – co najmniej dwa procesy korzystają jednocześnie z tych samych danych, przynajmniej
jeden pisze, a dostęp nie jest synchronizowany. Wynik zależy od przypadkowej kolejności wykonania.

**Sekcja krytyczna** – fragment kodu korzystający ze wspólnych danych. W danej chwili może w niej
być najwyżej jeden proces (wzajemne wykluczanie). Realizacja: semafor binarny.

```c
sem_wait(&mutex);   // wejście
/* sekcja krytyczna */
sem_post(&mutex);   // wyjście
```

### Przykład: `licznik++`

To trzy kroki procesora: **odczyt → dodanie → zapis**.

![Ten sam licznik++ w dwóch procesach: bez semafora zapis B nadpisuje zapis A, z semaforem sekcje idą po kolei](diagrams/data_race.svg)

Bez semafora jedno zwiększenie ginie. Z semaforem B czeka, aż A skończy całe „odczyt → dodanie → zapis”.

## Demonstracja – [tools/race_demo.c:38](../tools/race_demo.c#L38)

```c
if (fork() == 0) {
    for (int i = 0; i < ITER; i++) {
        if (safe) sem_wait(&s->mutex);     /* wejście do sekcji krytycznej */
        long tmp = s->counter;             /* odczyt     */
        tmp = tmp + 1;                     /* dodanie    */
        s->counter = tmp;                  /* zapis      */
        if (safe) sem_post(&s->mutex);     /* wyjście z sekcji krytycznej  */
    }
    return 0;
}
```

Wynik (4 procesy × 1 000 000):

```
tryb unsafe: oczekiwano 4000000, otrzymano 1702167 -> DATA RACE - zgubione aktualizacje!
tryb safe:   oczekiwano 4000000, otrzymano 4000000 -> POPRAWNIE
```

Bez semafora ginie ponad połowa zwiększeń, i za każdym razem inna liczba. Z semaforem wynik
jest dobry, ale program działa wolniej – dlatego sekcje krytyczne muszą być krótkie.

## Gdzie mógłby wystąpić w systemie

W dokumentacji Etapu II to punkty: a) maska przyczyn, b) niespójny odczyt pomiarów, c) bufor
czujników, d) licznik energii.

| Wspólne dane | Kto pisze / czyta | Co by się stało bez semafora |
|---|---|---|
| `meas[]`, `meas_ok[]` | P1 pisze, P2–P6 czytają | sterownik weźmie `vgrid` z nowego pomiaru, a flagę ważności ze starego |
| maska `cond` | P1–P5 piszą (`cond |= bit`) | jak `licznik++`: dwa procesy zmieniają różne bity, jeden bit ginie, alarm się nie zapala |
| `energy_wh` | P6 dodaje, P8 czyta | zgubiona energia |
| tablica procesów | nadzorca, P8 | niespójny wpis (nowy PID, stary stan) |
| indeksy bufora | producenci, konsument | dwóch producentów pisze w to samo miejsce |

### Publikacja pomiaru (P1) – [src/p1_sensors.c:26](../src/p1_sensors.c#L26)

```c
/* ---- sekcja krytyczna: publikacja pomiaru ---- */
lock_state();
if (ok) shm->meas[f.sensor] = f.value;
shm->meas_ok[f.sensor] = ok;
set_cond(C_SENSOR, bad != 0);
unlock_state();
```

### Maska przyczyn – [src/common.c:123](../src/common.c#L123)

```c
void set_cond(unsigned bit, int on)
{
    /* odczyt-modyfikacja-zapis wspólnej maski -> wolno tylko pod lock_state() */
    if (on) shm->cond |= bit;
    else    shm->cond &= ~bit;
}
```

### Krótka sekcja: kopia danych (P3) – [src/p3_inverter.c:27](../src/p3_inverter.c#L27)

```c
lock_state();
sys_mode_t mode = shm->mode;
int gcb = shm->gcb, day = shm->daylight, thermal = shm->thermal_level;
...
unlock_state();
/* dalej algorytm liczy na kopiach - poza sekcją krytyczną */
```

Kopiujemy kilka liczb i od razu zwalniamy semafor. Obliczenia i wysyłanie komunikatów zawsze poza
sekcją – inne procesy prawie nie czekają.

## Pytania

- *Co to data race?* – równoczesny, niezsynchronizowany dostęp do wspólnych danych, z zapisem; wynik zależy od kolejności.
- *Kiedy wystąpi u Was?* – np. dwa procesy jednocześnie ustawiają bity w `cond`.
- *Jak zapobiegacie?* – semafor binarny `/pv_state` wokół każdego dostępu do wspólnych danych.
- *Czy sam odczyt jest bezpieczny?* – nie zawsze: odczyt kilku pól może dać mieszankę starych i nowych wartości.
- *Czy `volatile` wystarczy?* – nie, `race_demo` ma `volatile` i nadal gubi wyniki.
