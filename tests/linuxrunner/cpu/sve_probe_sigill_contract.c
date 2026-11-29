// SVE is not implemented: every SVE instruction must raise SIGILL, so
// OpenSSL's capability probes (sigsetjmp + one SVE instruction) leave SVE
// off. Plex Media Server's libcrypto.so.3 later crashed in ChaCha20's SVE
// code (SIGILL on ptrue), as if a probe had succeeded.
// Build: gcc -O1 sve_probe_sigill_contract.c -o sve_probe_sigill_contract
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

static sigjmp_buf jump;
static void on_ill(int sig) { siglongjmp(jump, sig); }
static int failures;

#define PROBE(name, word) do { \
    if (sigsetjmp(jump, 1) == 0) { __asm__ volatile(".inst " #word); printf("FAIL %s executed instead of SIGILL\n", name); failures++; } \
} while (0)

int main(void) {
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = on_ill; sigemptyset(&sa.sa_mask);
    sigaction(SIGILL, &sa, NULL);
    PROBE("eor z0.d, z0.d, z0.d (OpenSSL _armv8_sve_probe)", 0x04a03000);
    PROBE("ptrue p0.d", 0x2518e3e0);
    PROBE("ptrue p0.s (Plex fault word)", 0x2599e3e0);
    PROBE("xar z0.d (OpenSSL _armv8_sve2_probe)", 0x04e03400);
    PROBE("rdvl x0, #1", 0x04bf5020);
    puts(failures ? "SVE_SIGILL_FAIL" : "SVE_SIGILL_PASS");
    return failures != 0;
}
