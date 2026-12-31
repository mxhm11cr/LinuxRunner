// A store-release followed by a load-acquire of another address keeps its
// order on arm64 (C seq_cst atomics use exactly these instructions). When two
// threads each store and then load the other's variable, they cannot both
// miss the other store.
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

#define ROUNDS 300000
static struct { _Alignas(256) atomic_int v; } x, y, go, ready;
static int seen_x[1], seen_y[1];

static void *other(void *arg) {
    (void) arg;
    for (int i = 1; i <= ROUNDS; i++) {
        while (atomic_load(&go.v) != i) ;
        atomic_store(&y.v, i);
        seen_x[0] = atomic_load(&x.v);
        atomic_store(&ready.v, i);
    }
    return NULL;
}

int main(void) {
    pthread_t thread;
    unsigned both_missed = 0;
    if (pthread_create(&thread, NULL, other, NULL) != 0) return 1;
    for (int i = 1; i <= ROUNDS; i++) {
        atomic_store(&go.v, i);
        for (volatile int spin = 0; spin < i % 24; spin++) ;
        atomic_store(&x.v, i);
        seen_y[0] = atomic_load(&y.v);
        while (atomic_load(&ready.v) != i) ;
        both_missed += seen_x[0] != i && seen_y[0] != i;
    }
    pthread_join(thread, NULL);
    printf("STORE_LOAD_ORDER_%s both_missed=%u of %d\n", both_missed ? "FAIL" : "PASS", both_missed, ROUNDS);
    return both_missed != 0;
}
