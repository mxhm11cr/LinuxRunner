// Offset -1 makes pwritev2 and preadv2 use the current position, so they work
// on a pipe too. The flags are the sixth argument of the system call.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>
static unsigned checks;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"PWRITEV2_POSITION_FAIL line=%d %s errno=%d\n",__LINE__,#x,errno);exit(1);}}while(0)
static long v2(long number, int fd, struct iovec *iov, long offset, long flags) {
    return syscall(number, fd, iov, 2L, offset, 0L, flags);
}
int main(void) {
    char a[4] = {0}, b[4] = {0};
    struct iovec out[2] = {{"abc", 3}, {"def", 3}}, in[2] = {{a, 3}, {b, 3}};
    int p[2];
    CHECK(pipe(p) == 0);
    CHECK(v2(SYS_pwritev2, p[1], out, -1, 0) == 6);
    CHECK(v2(SYS_preadv2, p[0], in, -1, 0) == 6 && !strcmp(a, "abc") && !strcmp(b, "def"));
    errno = 0;
    CHECK(v2(SYS_pwritev2, p[1], out, 0, 0) == -1 && errno == ESPIPE);
    errno = 0;
    CHECK(v2(SYS_pwritev2, p[1], out, -1, 1L << 30) == -1 && errno == EOPNOTSUPP);

    char path[] = "/tmp/pwritev2-XXXXXX";
    int f = mkstemp(path);
    CHECK(f >= 0 && unlink(path) == 0);
    CHECK(v2(SYS_pwritev2, f, out, -1, 0) == 6 && lseek(f, 0, SEEK_CUR) == 6);
    CHECK(v2(SYS_pwritev2, f, out, 2, 0) == 6 && lseek(f, 0, SEEK_CUR) == 6);
    CHECK(lseek(f, 2, SEEK_SET) == 2);
    memset(a, 0, sizeof a); memset(b, 0, sizeof b);
    CHECK(v2(SYS_preadv2, f, in, -1, 0) == 6 && !strcmp(a, "abc") && !strcmp(b, "def"));
    CHECK(lseek(f, 0, SEEK_CUR) == 8);

    // The C library may send its pwrite through pwritev2 with RWF_NOAPPEND.
    CHECK(pwrite(f, "xyz", 3, 1) == 3 && pread(f, a, 3, 1) == 3 && !strcmp(a, "xyz"));
    CHECK(lseek(f, 0, SEEK_CUR) == 8);
    CHECK(fcntl(f, F_SETFL, O_APPEND) == 0 && pwrite(f, "end", 3, 0) == 3);
    // Linux before 6.9 does not know the flag.
    off_t size = lseek(f, 0, SEEK_END);
    errno = 0;
    long placed = v2(SYS_pwritev2, f, out, 1, 0x20);
    CHECK(placed == 6 || (placed == -1 && errno == EOPNOTSUPP));
    if (placed == 6)
        CHECK(lseek(f, 0, SEEK_END) == size && pread(f, a, 3, 1) == 3 && !strcmp(a, "abc"));
    printf("PWRITEV2_POSITION_PASS checks=%u\n", checks);
    return 0;
}
