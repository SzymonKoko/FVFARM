# 12. Pytania na obronę – ściąga

**Ile procesów i po co?** Nadzorca + 8 procesów (P1–P8) + opcjonalnie P9. Każdy steruje jednym
obiektem z tematu; P1 zbiera pomiary, nadzorca zarządza procesami. Poza systemem: `pvsim` (czujniki)
i `pvctl` (operator).

**Czy to symulacja?** Nie. System przetwarza komunikaty w czasie rzeczywistym; symulowane są tylko
czujniki (osobny program).

**Jakie mechanizmy IPC?** Pamięć dzielona (stan), semafory (sekcja krytyczna, bufor, budzenie),
kolejki komunikatów (zdarzenia, polecenia), sygnały (zatrzymanie, restart), opcjonalnie UDP.

**Dlaczego POSIX?** Proste API, obiekty widoczne w `/dev/shm` i `/dev/mqueue`, zgodne z przykładami
z laboratorium (`POSIX_writer.c` / `POSIX_reader.c`).

**Gdzie jest sekcja krytyczna?** Każdy dostęp do pamięci dzielonej między `lock_state()` a
`unlock_state()` (semafor `/pv_state`) oraz operacje na buforze pod `ring.mutex`.

**Pokaż data race.** `race_demo unsafe` gubi ponad połowę zwiększeń, `safe` daje poprawny wynik.
W systemie: maska `cond` zmieniana `|=` przez kilka procesów.

**Producent–konsument?** Bufor 16 komunikatów, semafory `empty` (16), `full` (0), `mutex` (1).
Producenci: `pvsim`, P9. Konsument: P1. Plik [src/ring.c](../src/ring.c).

**Zakleszczenie?** Zapobiegamy: najpierw semafor zliczający, potem mutex; nigdy dwa zamki naraz;
jeden zamek na stan; brak czekania w sekcji. Ryzyko: `kill -9` procesu w sekcji krytycznej.

**Skąd sterownik wie o nowych danych?** Śpi w `sem_wait(&notify[i])`, P1 robi `sem_post`.

**Co, gdy proces padnie?** Nadzorca co sekundę robi `waitpid(WNOHANG)`, odnotowuje to w tablicy
procesów i uruchamia proces ponownie (maks. 5 razy).

**Co zwraca `fork()`?** PID dziecka w rodzicu, 0 w dziecku, −1 przy błędzie.

**Zombie?** Zakończone dziecko, którego kodu wyjścia rodzic nie odebrał.

**Co robi handler sygnału?** Tylko ustawia `stop_flag`. Proces kończy pętlę i ustawia stan bezpieczny.

**SIGTERM a SIGKILL?** SIGTERM da się obsłużyć (sprzątanie), SIGKILL nie.

**Kolejka a pamięć dzielona?** Kolejka przenosi wiadomości (każda dociera, synchronizacja w jądrze),
pamięć dzielona trzyma aktualny stan (synchronizacja semaforem).

**Jak przechowujecie hasło?** W formacie `/etc/shadow`: `admin:$6$sól$hash`, tworzone
`openssl passwd -6`, sprawdzane funkcją `crypt()`.

**Jak chronicie sieć?** Każdy pakiet UDP ma podpis HMAC-SHA256 (OpenSSL) z tajnym kluczem z
`openssl rand`. Pakiety bez poprawnego podpisu są odrzucane. Podpisany znacznik czasu chroni przed
powtórzeniem nagranego pakietu (replay). Brak szyfrowania – pełne rozwiązanie: DTLS.

**Dlaczego biblioteki, a nie własna kryptografia?** Własne implementacje łatwo zepsuć; OpenSSL i
libcrypt są sprawdzone i powszechnie używane.

**Czy `volatile` wystarczy do synchronizacji?** Nie – nie robi z `++` operacji niepodzielnej.

**Co, gdy `pvsim` jest szybszy niż P1?** Bufor się zapełni i `pvsim` zaśnie na `empty`. Nic nie ginie.

**Co, gdy P1 w ogóle nie odbiera albo `pvfarm` się zamknie?** `pvsim` czeka na miejsce najwyżej 1 s
(`sem_timedwait`). Potem sprawdza, czy nadzorca żyje: jeśli nie – kończy się sam, jeśli tak – pomija
cykl i dalej reaguje na polecenia.

**Co, gdy operator wpisze `limit abc`?** P8 sprawdza argument funkcją `strtol` ([src/p8_admin.c:66](../src/p8_admin.c#L66)): cały napis musi być
liczbą 0–100, inaczej odpowiada „użycie: limit <0..100>” i nic nie zmienia. Wcześniej `atoi("abc")`
dawało 0, czyli limit mocy 0 %.

**Co, gdy P7 nie działa?** Kolejka zdarzeń się zapełni; nadawcy mają `O_NONBLOCK`, więc sterowanie
działa dalej. Nadzorca restartuje P7.
