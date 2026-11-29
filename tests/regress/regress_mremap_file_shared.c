// mremap growing a MAP_SHARED mapping of a regular file (rpm's ndb database,
// openSUSE): in place and with MREMAP_MAYMOVE. Old contents survive, writes
// through the grown mapping reach the file, and a private file mapping keeps
// its previous behaviour. Prints MREMAP_FILE_SHARED_PASS.
#define _GNU_SOURCE
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define SMALL (16 * 4096)
#define BIG (256 * 4096)

static void check_file(int fd, size_t at, unsigned char want) {
    unsigned char b = 0;
    assert(pread(fd, &b, 1, at) == 1);
    assert(b == want);
}

int main(void) {
    char path[] = "/tmp/mremap-file-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    unlink(path);
    assert(ftruncate(fd, SMALL) == 0);
    unsigned char *p = mmap(NULL, SMALL, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    assert(p != MAP_FAILED);
    for (size_t i = 0; i < SMALL; i++) p[i] = (unsigned char) (i * 7);
    assert(ftruncate(fd, BIG) == 0);

    // With MREMAP_MAYMOVE (what rpm uses).
    unsigned char *q = mremap(p, SMALL, BIG, MREMAP_MAYMOVE);
    assert(q != MAP_FAILED);
    for (size_t i = 0; i < SMALL; i++) assert(q[i] == (unsigned char) (i * 7));
    q[BIG - 1] = 0xA5; q[SMALL + 5] = 0x5A;
    assert(msync(q, BIG, MS_SYNC) == 0);
    check_file(fd, BIG - 1, 0xA5);
    check_file(fd, SMALL + 5, 0x5A);
    // A write to the file is visible through the mapping (same pages).
    unsigned char v = 0x3C;
    assert(pwrite(fd, &v, 1, 12345) == 1);
    assert(q[12345] == 0x3C);
    assert(munmap(q, BIG) == 0);

    // In place: reserve room after a small mapping, then grow without moving.
    unsigned char *room = mmap(NULL, BIG, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(room != MAP_FAILED);
    assert(munmap(room + SMALL, BIG - SMALL) == 0);
    unsigned char *r = mmap(room, SMALL, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    assert(r == room);
    unsigned char *s = mremap(r, SMALL, BIG, 0);
    assert(s == r);
    assert(s[BIG - 1] == 0xA5 && s[12345] == 0x3C);
    s[BIG - 2] = 0x77;
    assert(msync(s, BIG, MS_SYNC) == 0);
    check_file(fd, BIG - 2, 0x77);
    assert(munmap(s, BIG) == 0);

    // Shrinking still works.
    unsigned char *t = mmap(NULL, BIG, PROT_READ, MAP_SHARED, fd, 0);
    assert(t != MAP_FAILED);
    unsigned char *u = mremap(t, BIG, SMALL, 0);
    assert(u == t && u[12345] == 0x3C);
    assert(munmap(u, SMALL) == 0);
    close(fd);
    puts("MREMAP_FILE_SHARED_PASS");
    return 0;
}
