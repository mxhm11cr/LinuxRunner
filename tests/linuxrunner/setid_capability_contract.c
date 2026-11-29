// set*id authority is CAP_SETUID / CAP_SETGID, not euid 0: setpriv (Pi-hole's
// gravity, util-linux) keeps capabilities across setresuid, re-raises
// CAP_SETGID with capset and then calls setresgid. Root that dropped the
// capability from its effective set is refused. Runs as root; forks for each
// case so the test process keeps its own credentials.
#define _GNU_SOURCE
#include <errno.h>
#include <grp.h>
#include <linux/capability.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static int set_effective(unsigned long long effective, unsigned long long permitted) {
    struct __user_cap_header_struct header = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct data[2] = {
        {(unsigned) effective, (unsigned) permitted, 0},
        {(unsigned) (effective >> 32), (unsigned) (permitted >> 32), 0},
    };
    return syscall(SYS_capset, &header, data);
}

static int child(int (*body)(void)) {
    pid_t pid = fork();
    if (pid == 0) _exit(body());
    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return 99;
    return WEXITSTATUS(status);
}

#define SETGID (1ull << CAP_SETGID)
#define SETUID (1ull << CAP_SETUID)

// setpriv --reuid=1000 --regid=1000: keep caps, become uid 1000, re-raise
// CAP_SETGID (still permitted), change gid.
static int keepcaps_then_setresgid(void) {
    if (prctl(PR_SET_KEEPCAPS, 1, 0, 0, 0)) return 1;
    if (setresuid(1000, 1000, 1000)) return 2;
    if (set_effective(SETGID, SETGID | SETUID)) return 3;
    if (setresgid(1000, 1000, 1000)) return 4;
    gid_t r, e, s;
    if (getresgid(&r, &e, &s) || r != 1000 || e != 1000 || s != 1000) return 5;
    return 0;
}
// Without keep-caps the capabilities go with uid 0: setresgid is refused.
static int no_keepcaps_refused(void) {
    if (setresuid(1000, 1000, 1000)) return 1;
    if (setresgid(1000, 1000, 1000) != -1 || errno != EPERM) return 2;
    return 0;
}
// Root without CAP_SETGID / CAP_SETUID in its effective set is refused.
static int root_without_capability_refused(void) {
    if (set_effective(0, SETGID | SETUID)) return 1;
    if (setresgid(1000, 1000, 1000) != -1 || errno != EPERM) return 2;
    if (setgroups(0, NULL) != -1 || errno != EPERM) return 3;
    if (setuid(1000) != -1 || errno != EPERM) return 4;
    if (set_effective(SETGID | SETUID, SETGID | SETUID)) return 5;
    if (setresgid(1000, 1000, 1000) || setuid(1000)) return 6;
    return 0;
}

int main(void) {
    if (geteuid() != 0) { printf("SETID_CAPABILITY_SKIP not root\n"); return 0; }
    int a = child(keepcaps_then_setresgid), b = child(no_keepcaps_refused), c = child(root_without_capability_refused);
    if (a || b || c) {
        printf("SETID_CAPABILITY_FAIL keepcaps=%d no-keepcaps=%d root-without-cap=%d\n", a, b, c);
        return 1;
    }
    printf("SETID_CAPABILITY_CONTRACT_PASS keepcaps-setresgid no-keepcaps-refused root-without-cap-refused\n");
    return 0;
}
