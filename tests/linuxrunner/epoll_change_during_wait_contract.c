// epoll_ctl from another thread while a thread waits on the same epoll set.
// The waiting thread then exits. LinuxRunner kept such a thread on an internal
// list after freeing it, so a later wait on a socket wrote into freed memory.
#include <arpa/inet.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

static int epoll_fd;
static int listener(struct sockaddr_in *address) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(fd >= 0);
    memset(address, 0, sizeof(*address));
    address->sin_family = AF_INET;
    address->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(fd, (struct sockaddr *) address, sizeof(*address)) == 0 && listen(fd, 4) == 0);
    socklen_t length = sizeof(*address);
    assert(getsockname(fd, (struct sockaddr *) address, &length) == 0);
    return fd;
}
static void control(int operation, int fd) {
    struct epoll_event event = {.events = EPOLLIN, .data.fd = fd};
    assert(epoll_ctl(epoll_fd, operation, fd, &event) == 0);
}
static void *wait_once(void *expected) {
    struct epoll_event event;
    assert(epoll_wait(epoll_fd, &event, 1, 10000) == 1);
    assert(event.data.fd == *(int *) expected);
    return NULL;
}

int main(void) {
    alarm(60);
    for (int round = 0; round < 24; round++) {
        struct sockaddr_in address, unused;
        int wake = listener(&address), other = listener(&unused);
        epoll_fd = epoll_create1(EPOLL_CLOEXEC);
        assert(epoll_fd >= 0);
        control(EPOLL_CTL_ADD, wake);
        if (round % 2 == 0) control(EPOLL_CTL_ADD, other);
        pthread_t thread;
        assert(pthread_create(&thread, NULL, wait_once, &wake) == 0);
        usleep(30000);   // let the thread block in epoll_wait
        control(round % 2 == 0 ? EPOLL_CTL_DEL : EPOLL_CTL_ADD, other);
        int client = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        assert(client >= 0 && connect(client, (struct sockaddr *) &address, sizeof(address)) == 0);
        assert(pthread_join(thread, NULL) == 0);
        close(client); close(wake); close(other); close(epoll_fd);
    }
    puts("PASS epoll_change_during_wait_contract");
    return 0;
}
