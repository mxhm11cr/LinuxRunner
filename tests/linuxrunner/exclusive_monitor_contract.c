// Exclusive load/store (LDXR/LDAXR, STXR/STLXR, b/h/w/x) under contention and
// the single-copy monitor rules the runtime implements. Run on the gadgets
// (ABI suite) and with the JIT (ISH_JIT=1), which translates these natively.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define THREADS 4
#define ROUNDS 20000

static uint8_t c8;
static uint16_t c16;
static uint32_t c32;
static uint64_t c64;
static uint32_t c32_acqrel;
static uint64_t c64_acqrel;

#define DEFINE_ADD(name, type, ld, st, reg)                                              \
    static void name(type *p) {                                                          \
        uint32_t status;                                                                 \
        uint64_t v;                                                                      \
        do {                                                                             \
            __asm__ volatile(ld " %" reg "0, [%2]\n"                                     \
                             "add %" reg "0, %" reg "0, #1\n"                            \
                             st " %w1, %" reg "0, [%2]\n"                                \
                             : "=&r"(v), "=&r"(status) : "r"(p) : "memory");             \
        } while (status);                                                                \
    }
DEFINE_ADD(add8, uint8_t, "ldxrb", "stxrb", "w")
DEFINE_ADD(add16, uint16_t, "ldxrh", "stxrh", "w")
DEFINE_ADD(add32, uint32_t, "ldxr", "stxr", "w")
DEFINE_ADD(add64, uint64_t, "ldxr", "stxr", "x")
DEFINE_ADD(add32_acqrel, uint32_t, "ldaxr", "stlxr", "w")
DEFINE_ADD(add64_acqrel, uint64_t, "ldaxr", "stlxr", "x")

static void *worker(void *unused) {
    (void) unused;
    for (int i = 0; i < ROUNDS; i++) {
        add8(&c8);
        add16(&c16);
        add32(&c32);
        add64(&c64);
        add32_acqrel(&c32_acqrel);
        add64_acqrel(&c64_acqrel);
    }
    return NULL;
}

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("EXCLUSIVE_FAIL %s\n", what); failures++; } } while (0)

int main(void) {
    pthread_t t[THREADS];
    for (int i = 0; i < THREADS; i++)
        if (pthread_create(&t[i], NULL, worker, NULL)) return 2;
    for (int i = 0; i < THREADS; i++) pthread_join(t[i], NULL);
    const uint64_t n = (uint64_t) THREADS * ROUNDS;
    CHECK(c8 == (uint8_t) n, "8-bit counter");
    CHECK(c16 == (uint16_t) n, "16-bit counter");
    CHECK(c32 == (uint32_t) n, "32-bit counter");
    CHECK(c64 == n, "64-bit counter");
    CHECK(c32_acqrel == (uint32_t) n, "32-bit acquire/release counter");
    CHECK(c64_acqrel == n, "64-bit acquire/release counter");

    uint64_t a = 5, b = 7, v;
    uint32_t status;
    // A store-exclusive to another address than the monitored one fails.
    __asm__ volatile("ldxr %0, [%2]\n stxr %w1, %0, [%3]\n" : "=&r"(v), "=&r"(status) : "r"(&a), "r"(&b) : "memory");
    CHECK(status == 1 && b == 7, "store-exclusive to an unmonitored address");
    // CLREX clears the monitor.
    __asm__ volatile("ldxr %0, [%2]\n clrex\n stxr %w1, %0, [%2]\n" : "=&r"(v), "=&r"(status) : "r"(&a) : "memory");
    CHECK(status == 1, "store-exclusive after clrex");
    // A second store-exclusive without a new load-exclusive fails.
    uint32_t s1, s2;
    uint64_t one = 1, two = 2;
    __asm__ volatile("ldxr %0, [%3]\n stxr %w1, %4, [%3]\n stxr %w2, %5, [%3]\n"
                     : "=&r"(v), "=&r"(s1), "=&r"(s2) : "r"(&a), "r"(one), "r"(two) : "memory");
    CHECK(s1 == 0 && s2 == 1 && a == 1, "monitor cleared by a store-exclusive");
    // LDXR to XZR still arms the monitor.
    uint64_t nine = 9;
    __asm__ volatile("ldxr xzr, [%1]\n stxr %w0, %2, [%1]\n" : "=&r"(status) : "r"(&b), "r"(nine) : "memory");
    CHECK(status == 0 && b == 9, "load-exclusive into xzr");
    // Byte and halfword store-exclusive compare and write only their width.
    uint32_t word = 0x11223344;
    __asm__ volatile("ldxrb %w0, [%2]\n add %w0, %w0, #1\n stxrb %w1, %w0, [%2]\n" : "=&r"(v), "=&r"(status) : "r"(&word) : "memory");
    CHECK(status == 0 && word == 0x11223345, "byte store-exclusive width");
    __asm__ volatile("ldxrh %w0, [%2]\n add %w0, %w0, #1\n stxrh %w1, %w0, [%2]\n" : "=&r"(v), "=&r"(status) : "r"(&word) : "memory");
    CHECK(status == 0 && word == 0x11223346, "halfword store-exclusive width");

    if (failures) return 1;
    printf("EXCLUSIVE_MONITOR_CONTRACT_PASS threads=%d rounds=%d widths=8,16,32,64 acquire-release monitor-rules\n", THREADS, ROUNDS);
    return 0;
}
