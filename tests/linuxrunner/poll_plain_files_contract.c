// Files that never make a reader wait are always ready in poll and select,
// also in procfs and on tmpfs.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <unistd.h>
static unsigned checks;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"POLL_PLAIN_FILES_FAIL line=%d %s %s errno=%d\n",__LINE__,name,#x,errno);exit(1);}}while(0)
static void ready(const char *name, int flags, short events) {
    int f = open(name, flags | O_CLOEXEC, 0600);
    CHECK(f >= 0);
    struct pollfd p = {.fd = f, .events = events};
    CHECK(poll(&p, 1, 2000) == 1 && p.revents == events);
    fd_set set;
    FD_ZERO(&set);
    FD_SET(f, &set);
    struct timeval limit = {.tv_sec = 2};
    CHECK(select(f + 1, &set, NULL, NULL, &limit) == 1 && FD_ISSET(f, &set));
    close(f);
}
int main(void) {
    ready("/proc/version", O_RDONLY, POLLIN);
    ready("/proc/self/status", O_RDONLY, POLLIN);
    ready("/dev/shm/poll-plain-file", O_RDWR | O_CREAT, POLLIN | POLLOUT);
    unlink("/dev/shm/poll-plain-file");
    ready("/tmp/poll-plain-file", O_RDWR | O_CREAT, POLLIN | POLLOUT);
    unlink("/tmp/poll-plain-file");
    printf("POLL_PLAIN_FILES_PASS checks=%u\n", checks);
    return 0;
}
