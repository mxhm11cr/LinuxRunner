// A file mapped at a 4 KiB-aligned offset that is not a multiple of the host
// page size (16 KiB on iOS/Apple silicon) must show the file's bytes at that
// offset. musl's loader maps a library span from offset 0, then remaps each
// segment over it with MAP_FIXED; Plex Media Server's libcrypto.so.3 (second
// LOAD at file offset 0x10fe94) ran code from 12 KiB too early in the file.
// Build: gcc -O1 mmap_fixed_misaligned_offset_contract.c -o mmap_fixed_misaligned_offset_contract
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int failures;
static void expect(const char *what, int ok) { if (!ok) { printf("FAIL %s\n", what); failures++; } }

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "/tmp/lr-mmap-offset-test.bin";
    size_t size = 4 << 20;
    if (argc < 2) {      // a file whose every 4-byte word is its own offset
        FILE *f = fopen(path, "wb");
        for (unsigned i = 0; i < size / 4; i++) { unsigned v = i * 4; fwrite(&v, 4, 1, f); }
        fclose(f);
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror("open"); return 2; }
    size = lseek(fd, 0, SEEK_END);
    unsigned char *file = malloc(size);
    pread(fd, file, size, 0);
    // musl: span from offset 0, then the segment with MAP_FIXED at a 4 KiB offset.
    off_t offsets[] = {0x1000, 0x3000, 0x10f000, 0x111000};
    for (unsigned k = 0; k < sizeof offsets / sizeof *offsets; k++) {
        off_t off = offsets[k];
        if ((size_t)off + 0x20000 > size) continue;
        unsigned char *span = mmap(NULL, off + 0x40000, PROT_READ, MAP_PRIVATE, fd, 0);
        expect("span mmap", span != MAP_FAILED);
        unsigned char *seg = mmap(span + off + 0x10000, 0x20000, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_FIXED, fd, off);
        expect("MAP_FIXED segment at requested address", seg == span + off + 0x10000);
        char what[96];
        snprintf(what, sizeof what, "MAP_FIXED bytes match file at offset %#lx", (long)off);
        expect(what, memcmp(seg, file + off, 0x20000) == 0);
        // Plain (non-fixed) mapping at the same offset.
        unsigned char *plain = mmap(NULL, 0x20000, PROT_READ, MAP_PRIVATE, fd, off);
        snprintf(what, sizeof what, "plain bytes match file at offset %#lx", (long)off);
        expect(what, plain != MAP_FAILED && memcmp(plain, file + off, 0x20000) == 0);
        munmap(plain, 0x20000); munmap(span, off + 0x40000);
    }
    puts(failures ? "MMAP_OFFSET_FAIL" : "MMAP_OFFSET_PASS");
    return failures != 0;
}
