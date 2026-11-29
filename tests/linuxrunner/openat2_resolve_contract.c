// openat2 with RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS and ordinary open flags,
// as Nix (2.34+) uses it to create and read store files. Runs on the guest's
// own filesystem (/tmp), not a shared folder.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

// Own definitions: musl images may lack linux/openat2.h.
#ifndef SYS_openat2
#define SYS_openat2 437
#endif
struct lr_open_how { unsigned long long flags, mode, resolve; };
#define RESOLVE_NO_MAGICLINKS 0x02
#define RESOLVE_NO_SYMLINKS 0x04
#define RESOLVE_BENEATH 0x08

#define CHECK(x) do { if (!(x)) { printf("OPENAT2_RESOLVE_FAIL line=%d %s errno=%d\n", __LINE__, #x, errno); exit(1); } } while (0)
#define ERROR(x, e) do { errno = 0; long r_ = (x); if (r_ != -1 || errno != (e)) { printf("OPENAT2_RESOLVE_FAIL line=%d %s=%ld errno=%d want=%d\n", __LINE__, #x, r_, errno, (e)); exit(1); } } while (0)

static long oa2(int dirfd, const char *path, unsigned long long flags, unsigned long long mode, unsigned long long resolve) {
    struct lr_open_how how = { .flags = flags, .mode = mode, .resolve = resolve };
    return syscall(SYS_openat2, dirfd, path, &how, sizeof how);
}

int main(void) {
    const unsigned long long R = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS;
    char root[64] = "/tmp/lr-openat2-XXXXXX", p[256];
    CHECK(mkdtemp(root) != NULL);
    umask(022);
#define P(s) (snprintf(p, sizeof p, "%s/%s", root, s), p)
    CHECK(!mkdir(P("base"), 0755) && !mkdir(P("base/a"), 0755) && !mkdir(P("base/a/b"), 0755) && !mkdir(P("outside"), 0755));
    CHECK(!symlink(P("outside"), P("base/escape")));
    CHECK(!symlink("../outside", P("base/relative")));
    CHECK(!symlink("b", P("base/a/inside-link")));
    int base = open(P("base"), O_RDONLY | O_DIRECTORY);
    CHECK(base >= 0);

    // Create, exclusive create, mode and contents.
    int fd = oa2(base, "a/b/new", O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0666, R);
    CHECK(fd >= 0);
    CHECK(write(fd, "nix", 3) == 3);
    struct stat st;
    CHECK(!fstat(fd, &st) && S_ISREG(st.st_mode) && (st.st_mode & 07777) == 0644);
    CHECK((fcntl(fd, F_GETFD) & FD_CLOEXEC) && (fcntl(fd, F_GETFL) & O_ACCMODE) == O_WRONLY);
    close(fd);
    ERROR(oa2(base, "a/b/new", O_CREAT | O_EXCL | O_WRONLY, 0644, R), EEXIST);
    fd = oa2(base, "./a//b/new", O_RDONLY, 0, R | RESOLVE_NO_MAGICLINKS);
    CHECK(fd >= 0);
    char buf[8] = {0};
    CHECK(read(fd, buf, sizeof buf) == 3 && !memcmp(buf, "nix", 3));
    struct stat by_path;
    CHECK(!fstat(fd, &st) && !stat(P("base/a/b/new"), &by_path) && st.st_ino == by_path.st_ino);
    close(fd);
    fd = oa2(base, "a/b", O_RDONLY | O_DIRECTORY, 0, R);
    CHECK(fd >= 0);
    close(fd);
    fd = oa2(base, ".", O_RDONLY | O_DIRECTORY, 0, R);
    CHECK(fd >= 0 && !fstat(fd, &st) && !stat(P("base"), &by_path) && st.st_ino == by_path.st_ino);
    close(fd);
    fd = oa2(base, "a/b/created-dir-test", O_CREAT | O_WRONLY | O_TRUNC, 0600, R);
    CHECK(fd >= 0 && !fstat(fd, &st) && (st.st_mode & 07777) == 0600);
    close(fd);

    // Symlinks anywhere are refused (ELOOP), nothing is created through them.
    ERROR(oa2(base, "a/inside-link/x", O_CREAT | O_WRONLY, 0644, R), ELOOP);
    ERROR(oa2(base, "a/inside-link", O_RDONLY, 0, R), ELOOP);
    ERROR(oa2(base, "escape/x", O_CREAT | O_WRONLY, 0644, R), ELOOP);
    ERROR(oa2(base, "relative/x", O_CREAT | O_WRONLY, 0644, R), ELOOP);
    // Escapes are refused (EXDEV).
    ERROR(oa2(base, "../outside/x", O_CREAT | O_WRONLY, 0644, R), EXDEV);
    ERROR(oa2(base, "a/../../outside/x", O_CREAT | O_WRONLY, 0644, R), EXDEV);
    ERROR(oa2(base, "/tmp/lr-openat2-escape", O_CREAT | O_WRONLY, 0644, R), EXDEV);
    CHECK(access(P("outside/x"), F_OK) && access(P("base/a/b/x"), F_OK) && access("/tmp/lr-openat2-escape", F_OK));
    // Ordinary errors keep their meaning.
    ERROR(oa2(base, "a/b/new/x", O_RDONLY, 0, R), ENOTDIR);
    ERROR(oa2(base, "a/missing/x", O_CREAT | O_WRONLY, 0644, R), ENOENT);
    ERROR(oa2(base, "", O_RDONLY, 0, R), ENOENT);
    ERROR(oa2(-1, "a", O_RDONLY, 0, R), EBADF);
    // Linux argument checks: mode without O_CREAT, mode bits, unknown resolve flags.
    ERROR(oa2(base, "a/b/new", O_RDONLY, 0644, R), EINVAL);
    ERROR(oa2(base, "a/b/new2", O_CREAT | O_WRONLY, 010000, R), EINVAL);
    ERROR(oa2(base, "a/b/new", O_RDONLY, 0, 1ULL << 40), EINVAL);

    // AT_FDCWD is the base when no dirfd is given.
    CHECK(!chdir(P("base")));
    fd = oa2(AT_FDCWD, "a/b/new", O_RDONLY, 0, R);
    CHECK(fd >= 0);
    close(fd);
    CHECK(!chdir("/"));

    close(base);
    CHECK(!unlink(P("base/a/b/new")) && !unlink(P("base/a/b/created-dir-test")) && !unlink(P("base/a/inside-link")));
    CHECK(!unlink(P("base/escape")) && !unlink(P("base/relative")) && !rmdir(P("base/a/b")) && !rmdir(P("base/a")));
    CHECK(!rmdir(P("base")) && !rmdir(P("outside")) && !rmdir(root));
    puts("OPENAT2_RESOLVE_CONTRACT_PASS create excl read dir dot symlinks escapes errors args cwd");
    return 0;
}
