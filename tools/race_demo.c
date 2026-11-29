/*
 * race_demo - demonstracja DATA RACE i jej usunięcia semaforem
 *
 *   ./bin/race_demo unsafe   -> 4 procesy x 1 000 000 x (licznik++) BEZ ochrony
 *   ./bin/race_demo safe     -> to samo w sekcji krytycznej (semafor)
 *
 * licznik++ to trzy kroki: odczyt, dodanie, zapis. Gdy dwa procesy odczytają
 * tę samą wartość, jedno zwiększenie ginie.
 */
#include <fcntl.h>
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define NPROC 4
#define ITER  1000000

typedef struct {
    volatile long counter;
    sem_t mutex;
} shared_t;

int main(int argc, char **argv)
{
    int safe = argc > 1 && strcmp(argv[1], "safe") == 0;

    int fd = shm_open("/pv_race", O_CREAT | O_RDWR, 0600);
    if (ftruncate(fd, sizeof(shared_t)) == -1) { perror("ftruncate"); return 1; }
    shared_t *s = mmap(NULL, sizeof(shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    s->counter = 0;
    sem_init(&s->mutex, 1, 1);

    for (int p = 0; p < NPROC; p++) {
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
    }
    while (wait(NULL) > 0)
        ;

    printf("tryb %s: oczekiwano %d, otrzymano %ld -> %s\n", safe ? "safe" : "unsafe",
           NPROC * ITER, s->counter,
           s->counter == NPROC * ITER ? "POPRAWNIE" : "DATA RACE - zgubione aktualizacje!");

    sem_destroy(&s->mutex);
    munmap(s, sizeof(shared_t));
    shm_unlink("/pv_race");
    return 0;
}
