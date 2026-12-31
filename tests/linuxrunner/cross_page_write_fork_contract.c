// Threads write next to each other in new pages, partly across a page
// boundary, while another thread keeps forking. Every write must arrive.
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define THREADS 4
#define SIZE (64 * 4096)
#define SLOT 32
#define CHECK(x) do { checks++; if (!(x)) { printf("CROSS_PAGE_WRITE_FORK_FAIL line=%d %s\n", __LINE__, #x); return 1; } } while (0)

static pthread_barrier_t start, done;
static char *area;
static size_t shift;
static atomic_int stop;

static uint64_t value(size_t slot, int part) { return 0xA500000000000000ull | slot << 8 | part; }

static void *writer(void *arg) {
    for (;;) {
        pthread_barrier_wait(&start);
        if (stop) return NULL;
        for (size_t s = (uintptr_t) arg; (s + 1) * SLOT + shift <= SIZE; s += THREADS) {
            uint64_t v[4] = {value(s, 1), value(s, 2), value(s, 3), value(s, 4)};
#ifdef __aarch64__
            __asm__ volatile("ldp q0, q1, [%1]\n\tstp q0, q1, [%0]"
                :: "r"(area + shift + s * SLOT), "r"(v) : "memory", "v0", "v1");
#else
            memcpy(area + shift + s * SLOT, v, sizeof(v));
#endif
        }
        pthread_barrier_wait(&done);
    }
}

static void *forker(void *arg) {
    (void) arg;
    while (!stop) {
        pid_t pid = fork();
        if (pid == 0) _exit(0);
        if (pid > 0) waitpid(pid, NULL, 0);
    }
    return NULL;
}

int main(void) {
    unsigned checks = 0;
    pthread_t writers[THREADS], other;
    CHECK(pthread_barrier_init(&start, NULL, THREADS + 1) == 0);
    CHECK(pthread_barrier_init(&done, NULL, THREADS + 1) == 0);
    for (uintptr_t i = 0; i < THREADS; i++)
        CHECK(pthread_create(&writers[i], NULL, writer, (void *) i) == 0);
    CHECK(pthread_create(&other, NULL, forker, NULL) == 0);

    time_t end = time(NULL) + 8;
    for (unsigned round = 0; time(NULL) < end; round++) {
        shift = round % 2 ? 8 : 16;
        area = mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        CHECK(area != MAP_FAILED);
        pthread_barrier_wait(&start);
        pthread_barrier_wait(&done);
        unsigned lost = 0;
        for (size_t s = 0; (s + 1) * SLOT + shift <= SIZE; s++)
            for (int part = 0; part < 4; part++) {
                uint64_t got;
                memcpy(&got, area + shift + s * SLOT + part * 8, 8);
                lost += got != value(s, part + 1);
            }
        CHECK(lost == 0);
        CHECK(munmap(area, SIZE) == 0);
    }

    stop = 1;
    pthread_barrier_wait(&start);
    for (int i = 0; i < THREADS; i++) CHECK(pthread_join(writers[i], NULL) == 0);
    CHECK(pthread_join(other, NULL) == 0);
    printf("CROSS_PAGE_WRITE_FORK_PASS checks=%u\n", checks);
    return 0;
}
