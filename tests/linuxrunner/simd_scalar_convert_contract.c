// Scalar FP <-> integer conversions in vector registers: SCVTF/UCVTF and
// FCVTZS/FCVTZU with d/s operands (Advanced SIMD scalar two-register misc), the
// forms the gadgets implement and the JIT translates natively. The values are
// what the architecture defines (truncation, rounding, saturation, NaN).
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("SIMD_SCALAR_CONVERT_FAIL "); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static int64_t fcvtzs_d(double v) { int64_t r; __asm__ volatile("fcvtzs d0, %d1\n fmov %0, d0" : "=r"(r) : "w"(v) : "v0"); return r; }
static int64_t fcvtzu_d(double v) { int64_t r; __asm__ volatile("fcvtzu d0, %d1\n fmov %0, d0" : "=r"(r) : "w"(v) : "v0"); return r; }
static int32_t fcvtzs_s(float v) { int32_t r; __asm__ volatile("fcvtzs s0, %s1\n fmov %w0, s0" : "=r"(r) : "w"(v) : "v0"); return r; }
static uint32_t fcvtzu_s(float v) { uint32_t r; __asm__ volatile("fcvtzu s0, %s1\n fmov %w0, s0" : "=r"(r) : "w"(v) : "v0"); return r; }
static double scvtf_d(int64_t v) { double r; __asm__ volatile("fmov d0, %1\n scvtf %d0, d0" : "=w"(r) : "r"(v) : "v0"); return r; }
static double ucvtf_d(uint64_t v) { double r; __asm__ volatile("fmov d0, %1\n ucvtf %d0, d0" : "=w"(r) : "r"(v) : "v0"); return r; }
static float scvtf_s(int32_t v) { float r; __asm__ volatile("fmov s0, %w1\n scvtf %s0, s0" : "=w"(r) : "r"(v) : "v0"); return r; }
static float ucvtf_s(uint32_t v) { float r; __asm__ volatile("fmov s0, %w1\n ucvtf %s0, s0" : "=w"(r) : "r"(v) : "v0"); return r; }

int main(void) {
    double v[] = {2.5, 3.99, -2.5, -0.4, 1000.75, -7.0};
    int64_t z[] = {2, 3, -2, 0, 1000, -7};
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) CHECK(fcvtzs_d(v[i]) == z[i], "fcvtzs %g", v[i]);
    CHECK(fcvtzs_d(1e30) == INT64_MAX && fcvtzs_d(-1e30) == INT64_MIN, "fcvtzs saturation");
    CHECK(fcvtzu_d(-5.0) == 0 && (uint64_t) fcvtzu_d(1e30) == UINT64_MAX && fcvtzu_d(7.9) == 7, "fcvtzu");
    CHECK(fcvtzs_d(NAN) == 0 && fcvtzu_d(NAN) == 0, "NaN converts to 0");
    CHECK(fcvtzs_s(-3.9f) == -3 && fcvtzs_s(3e10f) == INT32_MAX && fcvtzu_s(-1.0f) == 0 && fcvtzu_s(5e9f) == UINT32_MAX, "single precision");
    CHECK(scvtf_d(-42) == -42.0 && scvtf_d(INT64_MIN) == -9223372036854775808.0, "scvtf");
    CHECK(ucvtf_d(UINT64_MAX) == 18446744073709551616.0 && ucvtf_d(3) == 3.0, "ucvtf");
    CHECK(scvtf_s(16777217) == 16777216.0f && scvtf_s(-1) == -1.0f && ucvtf_s(4294967295u) == 4294967296.0f, "single, rounding to nearest even");
    // A loop the JIT translates as a unit of its own.
    int64_t sum = 0;
    for (int i = -1000; i <= 1000; i++) sum += fcvtzs_d(scvtf_d(i) / 3.0) + fcvtzs_d(i * 0.5);
    CHECK(sum == 0, "loop sum %lld", (long long) sum);
    if (failures) return 1;
    printf("SIMD_SCALAR_CONVERT_CONTRACT_PASS fcvtzs fcvtzu scvtf ucvtf rounding saturation nan\n");
    return 0;
}
