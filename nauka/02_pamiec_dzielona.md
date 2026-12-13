# 2. Pamięć dzielona POSIX

## Teoria

Procesy mają osobne przestrzenie adresowe. **Pamięć dzielona** to obszar zmapowany do kilku
procesów naraz – zapis jednego od razu widzą inne. Najszybszy mechanizm IPC, ale **bez żadnej
synchronizacji** – tę zapewniają semafory.

| Krok | Funkcja |
|---|---|
| utwórz / otwórz obiekt | `shm_open("/nazwa", O_CREAT \| O_RDWR, 0600)` → deskryptor |
| ustaw rozmiar | `ftruncate(fd, rozmiar)` (nowy obiekt ma 0 B) |
| podłącz do pamięci procesu | `mmap(NULL, rozmiar, PROT_READ \| PROT_WRITE, MAP_SHARED, fd, 0)` → wskaźnik |
| odłącz | `munmap(ptr, rozmiar)` |
| usuń z systemu | `shm_unlink("/nazwa")` |

W Linuksie obiekt widać jako plik `/dev/shm/pv_shm`.

![Jeden obiekt /dev/shm/pv_shm zmapowany do przestrzeni adresowych kilku procesów](diagrams/pamiec_dzielona.svg)

## W projekcie

### Tworzenie (nadzorca) – [src/common.c:42](../src/common.c#L42)

```c
/* 1. pamięć dzielona: shm_open -> ftruncate -> mmap */
int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0600);
if (fd == -1) { perror("shm_open"); return -1; }
if (ftruncate(fd, sizeof(pv_shm_t)) == -1) { perror("ftruncate"); return -1; }
shm = mmap(NULL, sizeof(pv_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
if (shm == MAP_FAILED) { perror("mmap"); return -1; }
close(fd);
```

Cała pamięć to jedna struktura C `pv_shm_t`, więc używamy jej zwyczajnie: `shm->gcb = 1;`.
Po `mmap` deskryptor można zamknąć – mapowanie zostaje.

### Co jest w środku – [include/pv.h:119](../include/pv.h#L119)

```c
typedef struct {
    pid_t       supervisor_pid;   /* stałe - ustawiane przed fork()  */
    int         time_scale;

    /* --- chronione semaforem SEM_STATE (lock_state/unlock_state) --- */
    float       meas[S_COUNT];    /* pomiary                  (pisze P1) */
    int         meas_ok[S_COUNT]; /* 1 = pomiar poprawny      (pisze P1) */
    sys_mode_t  mode;             /* tryb systemu             (pisze P8) */
    int         gcb;              /* stycznik 0/1             (pisze P2) */
    ...
    proc_info_t proc[P_COUNT];    /* tablica procesów     (nadzorca)     */

    /* --- semafory NIENAZWANE umieszczone w pamięci dzielonej --- */
    sem_t       notify[P_COUNT];
    ring_t      ring;             /* bufor producent-konsument            */
} pv_shm_t;
```

Przy każdym polu jest napisane, kto je zmienia – każde pole ma **jednego pisarza**.

### Dołączenie programu zewnętrznego (pvsim) – [src/common.c:82](../src/common.c#L82)

```c
int fd = shm_open(SHM_NAME, O_RDWR, 0);          /* bez O_CREAT - musi istnieć */
...
shm = mmap(NULL, sizeof(pv_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
```

`pvsim` nie jest dzieckiem nadzorcy, więc otwiera obiekt po nazwie.

### Usuwanie – [src/common.c:93](../src/common.c#L93)

`munmap()` + `shm_unlink()` – nadzorca robi to na końcu, zgodnie z wymaganiem „proces główny
inicjalizuje pamięć dzieloną i przed zakończeniem usuwa obiekty systemowe”.

## Pytania

- *Czym różni się `shm_open` od `mmap`?* – `shm_open` tworzy obiekt (jak plik), `mmap` „wkłada” go do pamięci procesu.
- *Po co `ftruncate`?* – nowy obiekt ma rozmiar 0.
- *`MAP_SHARED` vs `MAP_PRIVATE`?* – przy `MAP_PRIVATE` każdy proces miałby prywatną kopię zmian.
- *Czy pamięć dzielona jest synchronizowana?* – nie, dlatego używamy semaforów.
- *Dlaczego w strukturze nie ma wskaźników?* – adres ważny w jednym procesie nie musi nic znaczyć w innym.
