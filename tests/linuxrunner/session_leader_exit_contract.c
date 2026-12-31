// A session can outlive its leader. When its last process is reaped, the
// runtime must not look for a session that is already gone.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
static unsigned checks;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"SESSION_LEADER_EXIT_FAIL line=%d %s errno=%d\n",__LINE__,#x,errno);exit(1);}}while(0)
static void tell(int fd) { CHECK(write(fd, "x", 1) == 1); }
static void hear(int fd) { char c; CHECK(read(fd, &c, 1) == 1); }
// Child of the leader. It starts the process that stays in the session last,
// moves to its own session once the leader is gone, and reaps that process.
static void member(int go, int done) {
    signal(SIGHUP, SIG_IGN);
    int ready[2];
    CHECK(pipe(ready) == 0);
    pid_t last = fork();
    CHECK(last >= 0);
    if (last == 0) {
        CHECK(setpgid(0, 0) == 0);
        tell(ready[1]);
        for (;;) pause();
    }
    hear(ready[0]);
    tell(done);
    hear(go);
    CHECK(setsid() == getpid());
    int status;
    CHECK(kill(last, SIGKILL) == 0);
    CHECK(waitpid(last, &status, 0) == last && WIFSIGNALED(status));
    tell(done);
    _exit(0);
}
int main(void) {
    for (unsigned round = 0; round < 20; round++) {
        int go[2], done[2], status;
        CHECK(pipe(go) == 0 && pipe(done) == 0);
        int master = posix_openpt(O_RDWR | O_NOCTTY);
        CHECK(master >= 0 && grantpt(master) == 0 && unlockpt(master) == 0);
        pid_t leader = fork();
        CHECK(leader >= 0);
        if (leader == 0) {
            close(done[0]);
            CHECK(setsid() == getpid());
            // The first terminal a leader opens controls the session.
            CHECK(open(ptsname(master), O_RDWR) >= 0);
            pid_t child = fork();
            CHECK(child >= 0);
            if (child == 0) member(go[0], done[1]);
            for (;;) pause();
        }
        close(done[1]);
        hear(done[0]);
        CHECK(kill(leader, SIGKILL) == 0);
        CHECK(waitpid(leader, &status, 0) == leader && WIFSIGNALED(status));
        tell(go[1]);
        hear(done[0]);
        close(go[0]); close(go[1]); close(done[0]); close(master);
    }
    printf("SESSION_LEADER_EXIT_PASS checks=%u\n", checks);
    return 0;
}
