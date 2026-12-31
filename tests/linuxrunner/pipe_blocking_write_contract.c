// A blocking write to a pipe returns when everything is written, also when it
// is much larger than the pipe. A nonblocking write and a signal may stop early.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
static unsigned checks;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"PIPE_BLOCKING_WRITE_FAIL line=%d %s errno=%d\n",__LINE__,#x,errno);exit(1);}}while(0)
#define SIZE 300000
static char data[SIZE], got[SIZE];
static void on_alarm(int signal) { (void) signal; }
int main(void) {
    for (size_t i = 0; i < SIZE; i++) data[i] = (char) (i * 7 + i / 251);
    int p[2];
    CHECK(pipe(p) == 0);
    pid_t reader = fork();
    CHECK(reader >= 0);
    if (reader == 0) {
        close(p[1]);
        usleep(100000);
        size_t done = 0;
        ssize_t n;
        while ((n = read(p[0], got + done, SIZE - done)) > 0) done += n;
        CHECK(n == 0 && done == SIZE && memcmp(data, got, SIZE) == 0);
        _exit(0);
    }
    close(p[0]);
    CHECK(write(p[1], data, SIZE) == SIZE);
    close(p[1]);
    int status;
    CHECK(waitpid(reader, &status, 0) == reader && WIFEXITED(status) && WEXITSTATUS(status) == 0);

    // Nobody reads: a signal gives back what fits, and then EINTR.
    CHECK(pipe(p) == 0);
    struct sigaction action = {.sa_handler = on_alarm};
    CHECK(sigaction(SIGALRM, &action, NULL) == 0);
    struct itimerval soon = {.it_value = {.tv_usec = 200000}};
    CHECK(setitimer(ITIMER_REAL, &soon, NULL) == 0);
    ssize_t partial = write(p[1], data, SIZE);
    CHECK(partial > 0 && partial < SIZE);
    CHECK(fcntl(p[1], F_SETFL, O_NONBLOCK) == 0);
    while (write(p[1], data, 1) == 1) {}
    CHECK(errno == EAGAIN);
    CHECK(fcntl(p[1], F_SETFL, 0) == 0);
    CHECK(setitimer(ITIMER_REAL, &soon, NULL) == 0);
    errno = 0;
    CHECK(write(p[1], data, SIZE) == -1 && errno == EINTR);
    close(p[0]); close(p[1]);

    // A nonblocking write stops when the pipe is full.
    CHECK(pipe2(p, O_NONBLOCK) == 0);
    ssize_t some = write(p[1], data, SIZE);
    CHECK(some > 0 && some < SIZE);
    printf("PIPE_BLOCKING_WRITE_PASS checks=%u\n", checks);
    return 0;
}
