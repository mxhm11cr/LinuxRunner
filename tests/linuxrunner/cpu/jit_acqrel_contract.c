// JIT acquire/release contract: LDAR/STLR (b/h/w/x) in a producer/consumer
// ring and a flag hand-off between threads. Run with ISH_JIT=0 and with the
// JIT; both must print the same line.
//   gcc -O2 -pthread -o jit_acqrel_contract jit_acqrel_contract.c
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#define N 4096
#define ITEMS 400000
static _Atomic uint64_t ring[N];
static _Atomic uint32_t head, tail;
static _Atomic uint8_t flag8; static _Atomic uint16_t flag16;
static uint64_t payload;

static void *producer(void *arg) {
    (void) arg;
    for (uint64_t i = 1; i <= ITEMS; i++) {
        uint32_t h = atomic_load_explicit(&head, memory_order_relaxed);
        while (h - atomic_load_explicit(&tail, memory_order_acquire) >= N) {}
        atomic_store_explicit(&ring[h % N], i * 2654435761u, memory_order_relaxed);
        atomic_store_explicit(&head, h + 1, memory_order_release);
    }
    return NULL;
}
static void *handoff(void *arg) {
    (void) arg;
    for (int round = 1; round <= 20000; round++) {
        while (atomic_load_explicit(&flag8, memory_order_acquire) != (uint8_t) round) {}
        payload += round;
        atomic_store_explicit(&flag16, (uint16_t) round, memory_order_release);
    }
    return NULL;
}
int main(void) {
    pthread_t p, q;
    pthread_create(&p, NULL, producer, NULL);
    uint64_t sum = 0;
    for (uint64_t n = 0; n < ITEMS; n++) {
        uint32_t t = atomic_load_explicit(&tail, memory_order_relaxed);
        while (atomic_load_explicit(&head, memory_order_acquire) == t) {}
        sum += atomic_load_explicit(&ring[t % N], memory_order_relaxed);
        atomic_store_explicit(&tail, t + 1, memory_order_release);
    }
    pthread_join(p, NULL);
    pthread_create(&q, NULL, handoff, NULL);
    for (int round = 1; round <= 20000; round++) {
        atomic_store_explicit(&flag8, (uint8_t) round, memory_order_release);
        while (atomic_load_explicit(&flag16, memory_order_acquire) != (uint16_t) round) {}
    }
    pthread_join(q, NULL);
    printf("JIT_ACQREL_CONTRACT sum=%llu payload=%llu\n", (unsigned long long) sum, (unsigned long long) payload);
    return 0;
}
