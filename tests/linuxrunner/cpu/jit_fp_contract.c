// JIT floating-point contract: run in the guest with ISH_JIT=0 (gadgets) and
// with the JIT, and compare the printed digest. Every instruction family the
// JIT translates natively (scalar/vector FP arithmetic, fused multiply-add,
// conversions, rounding, by-element, dup element, widening/narrowing) runs on
// special values under every rounding mode, FZ and DN setting; results and
// the accumulated FPSR exception flags go into the digest.
//   gcc -O2 -o jit_fp_contract jit_fp_contract.c && ./jit_fp_contract
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <arm_neon.h>

static uint64_t h = 1469598103934665603ull;
static void mix(const void *p, size_t n) {
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
}
static uint64_t get_fpsr(void) { uint64_t v; __asm__ volatile("mrs %0, fpsr" : "=r"(v)); return v; }
static void set_fpsr(uint64_t v) { __asm__ volatile("msr fpsr, %0" :: "r"(v)); }
static void set_fpcr(uint64_t v) { __asm__ volatile("msr fpcr, %0" :: "r"(v)); }

static const uint32_t fbits[] = {
    0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x3f000000, 0x40490fdb, 0x7f7fffff, 0xff7fffff,
    0x00800000, 0x007fffff, 0x00000001, 0x807fffff, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fa00001,
    0x4b000001, 0x4effffff, 0xcf000000, 0x3eaaaaab, 0x42f6e979, 0x3dcccccd, 0x501502f9, 0xbf7fffff,
};
static const uint64_t dbits[] = {
    0x0000000000000000ull, 0x8000000000000000ull, 0x3ff0000000000000ull, 0xbff0000000000000ull,
    0x3fe0000000000000ull, 0x400921fb54442d18ull, 0x7fefffffffffffffull, 0x0010000000000000ull,
    0x000fffffffffffffull, 0x0000000000000001ull, 0x7ff0000000000000ull, 0xfff0000000000000ull,
    0x7ff8000000000000ull, 0x7ff4000000000001ull, 0x4330000000000001ull, 0x43dfffffffffffffull,
    0xc3e0000000000000ull, 0x3fd5555555555555ull, 0x405edd2f1a9fbe77ull, 0x3fb999999999999aull,
};
#define NF (sizeof fbits / sizeof fbits[0])
#define ND (sizeof dbits / sizeof dbits[0])

static float F(unsigned i) { float f; memcpy(&f, &fbits[i % NF], 4); return f; }
static double D(unsigned i) { double d; memcpy(&d, &dbits[i % ND], 8); return d; }

#define OP2(name, T, R, ...) do { T r_; __asm__ volatile(__VA_ARGS__); mix(&r_, sizeof r_); } while (0)

static void scalar_ops(void) {
    for (unsigned i = 0; i < NF; i++) for (unsigned j = 0; j < NF; j += 3) {
        float a = F(i), b = F(j), c = F(i + j + 1), r;
        __asm__ volatile("fadd %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fsub %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fmul %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fdiv %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fmax %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fminnm %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fnmul %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 4);
        __asm__ volatile("fmadd %s0, %s1, %s2, %s3" : "=w"(r) : "w"(a), "w"(b), "w"(c)); mix(&r, 4);
        __asm__ volatile("fnmsub %s0, %s1, %s2, %s3" : "=w"(r) : "w"(a), "w"(b), "w"(c)); mix(&r, 4);
    }
    for (unsigned i = 0; i < ND; i++) for (unsigned j = 0; j < ND; j += 3) {
        double a = D(i), b = D(j), c = D(i + j + 1), r;
        __asm__ volatile("fadd %d0, %d1, %d2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 8);
        __asm__ volatile("fdiv %d0, %d1, %d2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 8);
        __asm__ volatile("fmin %d0, %d1, %d2" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 8);
        __asm__ volatile("fmsub %d0, %d1, %d2, %d3" : "=w"(r) : "w"(a), "w"(b), "w"(c)); mix(&r, 8);
    }
    for (unsigned i = 0; i < NF; i++) {
        float a = F(i), r; double d; int32_t w; int64_t x; uint32_t uw;
        __asm__ volatile("fabs %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("fneg %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("fsqrt %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("frintn %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("frintm %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("frintx %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("frinti %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
        __asm__ volatile("fcvt %d0, %s1" : "=w"(d) : "w"(a)); mix(&d, 8);
        __asm__ volatile("fcvtzs %w0, %s1" : "=r"(w) : "w"(a)); mix(&w, 4);
        __asm__ volatile("fcvtzu %w0, %s1" : "=r"(uw) : "w"(a)); mix(&uw, 4);
        __asm__ volatile("fcvtns %x0, %s1" : "=r"(x) : "w"(a)); mix(&x, 8);
        __asm__ volatile("fcvtms %x0, %s1" : "=r"(x) : "w"(a)); mix(&x, 8);
        __asm__ volatile("fcvtas %w0, %s1" : "=r"(w) : "w"(a)); mix(&w, 4);
        __asm__ volatile("fcvtpu %x0, %s1" : "=r"(x) : "w"(a)); mix(&x, 8);
        __asm__ volatile("fmov %s0, %s1" : "=w"(r) : "w"(a)); mix(&r, 4);
    }
    for (unsigned i = 0; i < ND; i++) {
        double a = D(i), r; float f; int64_t x;
        __asm__ volatile("fcvt %s0, %d1" : "=w"(f) : "w"(a)); mix(&f, 4);
        __asm__ volatile("frintz %d0, %d1" : "=w"(r) : "w"(a)); mix(&r, 8);
        __asm__ volatile("frinta %d0, %d1" : "=w"(r) : "w"(a)); mix(&r, 8);
        __asm__ volatile("fcvtzs %x0, %d1" : "=r"(x) : "w"(a)); mix(&x, 8);
    }
    static const int64_t ints[] = {0, 1, -1, 16777217, -16777217, 9007199254740993ll, INT64_MIN, INT64_MAX, 123456789};
    for (unsigned i = 0; i < sizeof ints / sizeof ints[0]; i++) {
        float f; double d;
        __asm__ volatile("scvtf %s0, %x1" : "=w"(f) : "r"(ints[i])); mix(&f, 4);
        __asm__ volatile("ucvtf %d0, %x1" : "=w"(d) : "r"(ints[i])); mix(&d, 8);
        __asm__ volatile("scvtf %d0, %w1" : "=w"(d) : "r"((int32_t) ints[i])); mix(&d, 8);
    }
    for (unsigned i = 0; i < NF; i++) for (unsigned j = 0; j < NF; j += 2) {   // compares: NZCV into the digest
        float a = F(i), b = F(j), r; uint64_t f;
        __asm__ volatile("fcmp %s1, %s2\n mrs %0, nzcv" : "=r"(f) : "w"(a), "w"(b) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmpe %s1, %s2\n mrs %0, nzcv" : "=r"(f) : "w"(a), "w"(b) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmp %s1, #0.0\n mrs %0, nzcv" : "=r"(f) : "w"(a) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmp %s1, %s2\n fccmp %s2, %s1, #5, gt\n mrs %0, nzcv" : "=r"(f) : "w"(a), "w"(b) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmp %s1, %s2\n fcsel %s0, %s1, %s2, mi" : "=w"(r) : "w"(a), "w"(b) : "cc"); mix(&r, 4);
    }
    for (unsigned i = 0; i < ND; i++) for (unsigned j = 0; j < ND; j += 2) {
        double a = D(i), b = D(j), r; uint64_t f;
        __asm__ volatile("fcmpe %d1, #0.0\n mrs %0, nzcv" : "=r"(f) : "w"(a) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmp %d1, %d2\n fccmpe %d1, %d2, #2, vs\n mrs %0, nzcv" : "=r"(f) : "w"(a), "w"(b) : "cc"); mix(&f, 8);
        __asm__ volatile("fcmp %d1, %d2\n fcsel %d0, %d2, %d1, ge" : "=w"(r) : "w"(a), "w"(b) : "cc"); mix(&r, 8);
    }
    float k; double kd;
    __asm__ volatile("fmov %s0, #1.0" : "=w"(k)); mix(&k, 4);
    __asm__ volatile("fmov %s0, #-0.5" : "=w"(k)); mix(&k, 4);
    __asm__ volatile("fmov %d0, #10.0" : "=w"(kd)); mix(&kd, 8);
}

static void vector_ops(void) {
    for (unsigned i = 0; i < NF; i += 2) {
        float32x4_t a = {F(i), F(i + 1), F(i + 5), F(i + 7)}, b = {F(i + 2), F(i + 3), F(i + 11), F(i + 13)}, c = {F(i + 4), F(i + 9), F(i + 6), F(i + 17)}, r;
        float64x2_t da = {D(i), D(i + 3)}, db = {D(i + 1), D(i + 7)}, dr;
        __asm__ volatile("fadd %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fsub %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fmul %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fdiv %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fmaxnm %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fabd %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("faddp %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fcmge %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("facgt %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("frecps %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fmulx %0.4s, %1.4s, %2.4s" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        r = c; __asm__ volatile("fmla %0.4s, %1.4s, %2.4s" : "+w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        r = c; __asm__ volatile("fmls %0.4s, %1.4s, %2.4s" : "+w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        r = c; __asm__ volatile("fmla %0.4s, %1.4s, %2.s[3]" : "+w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fmul %0.4s, %1.4s, %2.s[1]" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fmulx %0.4s, %1.4s, %2.s[2]" : "=w"(r) : "w"(a), "w"(b)); mix(&r, 16);
        __asm__ volatile("fadd %0.2d, %1.2d, %2.2d" : "=w"(dr) : "w"(da), "w"(db)); mix(&dr, 16);
        __asm__ volatile("fmul %0.2d, %1.2d, %2.d[1]" : "=w"(dr) : "w"(da), "w"(db)); mix(&dr, 16);
        __asm__ volatile("fsqrt %0.2d, %1.2d" : "=w"(dr) : "w"(da)); mix(&dr, 16);
        __asm__ volatile("fabs %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("fneg %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("fsqrt %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("frintp %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("frintz %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("frinta %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("frecpe %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("frsqrte %0.4s, %1.4s" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("fcmlt %0.4s, %1.4s, #0.0" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("fcmle %0.4s, %1.4s, #0.0" : "=w"(r) : "w"(a)); mix(&r, 16);
        int32x4_t iv; uint32x4_t uv;
        __asm__ volatile("fcvtzs %0.4s, %1.4s" : "=w"(iv) : "w"(a)); mix(&iv, 16);
        __asm__ volatile("fcvtnu %0.4s, %1.4s" : "=w"(uv) : "w"(a)); mix(&uv, 16);
        __asm__ volatile("scvtf %0.4s, %1.4s" : "=w"(r) : "w"(iv)); mix(&r, 16);
        __asm__ volatile("ucvtf %0.4s, %1.4s" : "=w"(r) : "w"(uv)); mix(&r, 16);
        float64x2_t wide; float32x4_t narrow = c;
        __asm__ volatile("fcvtl %0.2d, %1.2s" : "=w"(wide) : "w"(a)); mix(&wide, 16);
        __asm__ volatile("fcvtl2 %0.2d, %1.4s" : "=w"(wide) : "w"(a)); mix(&wide, 16);
        __asm__ volatile("fcvtn2 %0.4s, %1.2d" : "+w"(narrow) : "w"(da)); mix(&narrow, 16);
        __asm__ volatile("fcvtxn %0.2s, %1.2d" : "=w"(r) : "w"(da)); mix(&r, 8);
        __asm__ volatile("dup %0.4s, %1.s[2]" : "=w"(r) : "w"(a)); mix(&r, 16);
        __asm__ volatile("dup %0.2s, %1.s[1]" : "=w"(r) : "w"(b)); mix(&r, 8);
        float s1; __asm__ volatile("mov %s0, %1.s[3]" : "=w"(s1) : "w"(a)); mix(&s1, 4);
        int16x8_t x16 = vreinterpretq_s16_f32(a), y16 = vreinterpretq_s16_f32(b);
        int32x4_t x32 = vreinterpretq_s32_f32(c);
        int8x8_t n8; int64x2_t acc = vreinterpretq_s64_f32(c); uint64x2_t um;
        __asm__ volatile("addhn %0.8b, %1.8h, %2.8h" : "=w"(n8) : "w"(x16), "w"(y16)); mix(&n8, 8);
        __asm__ volatile("smlal %0.2d, %1.2s, %2.2s" : "+w"(acc) : "w"(x32), "w"(iv)); mix(&acc, 16);
        __asm__ volatile("smlal2 %0.2d, %1.4s, %2.4s" : "+w"(acc) : "w"(x32), "w"(iv)); mix(&acc, 16);
        __asm__ volatile("umull %0.2d, %1.2s, %2.2s" : "=w"(um) : "w"(uv), "w"(x32)); mix(&um, 16);
        __asm__ volatile("usubw %0.2d, %0.2d, %1.2s" : "+w"(um) : "w"(uv)); mix(&um, 16);
    }
}

int main(void) {
    // FPCR: RMode bits 22-23, FZ bit 24, DN bit 25.
    for (unsigned mode = 0; mode < 16; mode++) {
        uint64_t fpcr = (uint64_t) (mode & 3) << 22 | (uint64_t) ((mode >> 2) & 1) << 24 | (uint64_t) ((mode >> 3) & 1) << 25;
        for (int pass = 0; pass < 3; pass++) {   // repeated: blocks are translated, then re-run
            set_fpcr(fpcr); set_fpsr(0);
            scalar_ops();
            uint64_t s = get_fpsr(); mix(&s, sizeof s);
            set_fpsr(0);
            vector_ops();
            s = get_fpsr(); mix(&s, sizeof s);
        }
    }
    set_fpcr(0);
    printf("JIT_FP_CONTRACT %016llx\n", (unsigned long long) h);
    return 0;
}
