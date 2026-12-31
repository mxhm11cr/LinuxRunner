// Any thread can wait for any child of its process, whichever thread forked it.
// Shape of .NET's Process class: a worker thread forks, and the signal-handling
// thread peeks with waitid(P_ALL, WNOWAIT) and then reaps. An ECHILD there left
// Process.WaitForExit() blocked for ever, as in Jellyfin's `ffmpeg -version`.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static pthread_barrier_t forked, reaped;
static pid_t child;
static int gate[2];

static void *forker(void *arg) {
    (void) arg;
    child = fork();
    if (child == 0) {
        char c;
        close(gate[1]);
        _exit(read(gate[0], &c, 1) == 0 ? 7 : 8);
    }
    pthread_barrier_wait(&forked);
    // Stay alive: the children of an exited thread move to another one.
    pthread_barrier_wait(&reaped);
    return NULL;
}

#define CHECK(cond, what) do { if (!(cond)) { \
    printf("WAIT_ANY_SIBLING_THREAD_CONTRACT FAIL round=%d %s: %s\n", round, what, strerror(errno)); return 1; } } while (0)

int main(void) {
    alarm(60);
    for (int round = 0; round < 3; round++) {
        pthread_t thread;
        siginfo_t info = {0};
        int status = 0;
        pthread_barrier_init(&forked, NULL, 2);
        pthread_barrier_init(&reaped, NULL, 2);
        CHECK(pipe(gate) == 0, "pipe");
        CHECK(pthread_create(&thread, NULL, forker, NULL) == 0, "pthread_create");
        pthread_barrier_wait(&forked);
        CHECK(child > 0, "fork");

        // Still running: no report, and not ECHILD.
        CHECK(waitpid(-1, &status, WNOHANG) == 0, "waitpid(-1) on a running child");
        CHECK(waitid(P_ALL, 0, &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == 0, "waitid(P_ALL) on a running child");

        close(gate[0]);
        close(gate[1]);
        CHECK(waitid(P_ALL, 0, &info, WEXITED | WNOWAIT) == 0 && info.si_pid == child && info.si_status == 7, "waitid(P_ALL, WNOWAIT)");
        // Round 0 reaps any child, round 1 by process group, round 2 by pid.
        pid_t target = round == 0 ? -1 : round == 1 ? 0 : child;
        CHECK(waitpid(target, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 7, "waitpid");
        CHECK(waitpid(-1, &status, WNOHANG) == -1 && errno == ECHILD, "ECHILD once reaped");

        pthread_barrier_wait(&reaped);
        pthread_join(thread, NULL);
        pthread_barrier_destroy(&forked);
        pthread_barrier_destroy(&reaped);
    }
    puts("WAIT_ANY_SIBLING_THREAD_CONTRACT PASS");
    return 0;
}
