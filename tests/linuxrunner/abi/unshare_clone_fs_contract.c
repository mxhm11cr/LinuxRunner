// unshare(CLONE_FS): the calling thread gets its own working directory; other
// threads keep theirs. Without it, threads share one (Linux semantics both
// ways). Nix's daemon and nix-channel use it (NixOS package installs).
// Build: gcc -O1 -pthread unshare_clone_fs_contract.c -o unshare_clone_fs_contract
#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int failures;
static void expect(const char *what, int ok) { if (!ok) { printf("FAIL %s\n", what); failures++; } }
static char thread_cwd[PATH_MAX];

static void *shared_chdir(void *arg) { (void)arg; expect("chdir /tmp (shared)", chdir("/tmp") == 0); return NULL; }
static void *private_chdir(void *arg) {
    (void)arg;
    expect("unshare(CLONE_FS)", unshare(CLONE_FS) == 0);
    expect("chdir /proc (private)", chdir("/proc") == 0);
    expect("getcwd in thread", getcwd(thread_cwd, sizeof thread_cwd) != NULL);
    return NULL;
}

int main(void) {
    char cwd[PATH_MAX];
    pthread_t t;
    // Shared: a thread's chdir moves the whole process.
    expect("chdir /", chdir("/") == 0);
    pthread_create(&t, NULL, shared_chdir, NULL); pthread_join(t, NULL);
    expect("shared cwd follows thread", getcwd(cwd, sizeof cwd) && strcmp(cwd, "/tmp") == 0);
    // Private: after unshare(CLONE_FS) only that thread moves.
    expect("chdir / again", chdir("/") == 0);
    pthread_create(&t, NULL, private_chdir, NULL); pthread_join(t, NULL);
    expect("thread saw its own cwd", strcmp(thread_cwd, "/proc") == 0);
    expect("main cwd unchanged", getcwd(cwd, sizeof cwd) && strcmp(cwd, "/") == 0);
    // A single-threaded process may unshare too (nothing to copy).
    expect("unshare(CLONE_FS) single", unshare(CLONE_FS) == 0);
    expect("unknown flag refused", unshare(0x80000000u) == -1 && errno == EINVAL);
    puts(failures ? "UNSHARE_CLONE_FS_FAIL" : "UNSHARE_CLONE_FS_PASS");
    return failures != 0;
}
