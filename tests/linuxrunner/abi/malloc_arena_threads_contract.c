// glibc creates a new malloc arena per contending thread: alloc_new_heap maps
// 2 x HEAP_MAX (PROT_NONE, MAP_NORESERVE), unmaps the unaligned head and the
// tail, then mprotects the aligned part read-write. nix-daemon's workers
// crashed writing the new heap header (unmapped address) under LinuxRunner.
// Also exercises the same sequence directly with mmap/munmap/mprotect.
// Build: gcc -O1 -pthread malloc_arena_threads_contract.c -o malloc_arena_threads_contract
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/wait.h>

#define HEAP_MAX (64UL << 20)
static int failures;
static void expect(const char *what, int ok) { if (!ok) { printf("FAIL %s\n", what); failures++; } }

static int heap_sequence(void) {
    char *p1 = mmap(NULL, 2 * HEAP_MAX, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p1 == MAP_FAILED) return 0;
    char *p2 = (char *)(((uintptr_t)p1 + HEAP_MAX - 1) & ~(HEAP_MAX - 1));
    size_t head = p2 - p1;
    if (head && munmap(p1, head) != 0) return 0;
    if (munmap(p2 + HEAP_MAX, HEAP_MAX - head) != 0) return 0;
    if (mprotect(p2, 132 * 1024, PROT_READ | PROT_WRITE) != 0) return 0;
    memset(p2, 0x5a, 132 * 1024);             // the heap header and first pages
    int ok = p2[16] == 0x5a && p2[132 * 1024 - 1] == 0x5a;
    munmap(p2, HEAP_MAX);
    return ok;
}

static void *worker(void *arg) {
    (void)arg;
    // Allocations from many threads at once make glibc create arenas.
    for (int i = 0; i < 2000; i++) { char *p = malloc(4096 + i); if (!p) return (void *)1; memset(p, i, 64); free(p); }
    return heap_sequence() ? NULL : (void *)1;
}

int main(void) {
    expect("aligned heap sequence (main thread)", heap_sequence());
    pthread_t t[24];
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 24; i++) pthread_create(&t[i], NULL, worker, NULL);
        for (int i = 0; i < 24; i++) { void *r; pthread_join(t[i], &r); expect("thread arena work", r == NULL); }
    }
    // A forked child (nix-daemon handles each client in one) does the same.
    pid_t pid = fork();
    if (pid == 0) {
        for (int i = 0; i < 24; i++) pthread_create(&t[i], NULL, worker, NULL);
        int bad = 0; for (int i = 0; i < 24; i++) { void *r; pthread_join(t[i], &r); bad |= r != NULL; }
        _exit(bad);
    }
    int status = 0; waitpid(pid, &status, 0);
    expect("forked child arena work", WIFEXITED(status) && WEXITSTATUS(status) == 0);
    puts(failures ? "MALLOC_ARENA_FAIL" : "MALLOC_ARENA_PASS");
    return failures != 0;
}
