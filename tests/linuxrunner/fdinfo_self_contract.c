// An fdinfo file can describe itself, or two can describe each other. Reading them must end.
#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int open_info(int fd) {
    char path[64];
    snprintf(path, sizeof path, "/proc/self/fdinfo/%d", fd);
    int info = open(path, O_RDONLY | O_CLOEXEC);
    assert(info >= 0);
    return info;
}

static long long read_position(int info) {
    char text[512];
    ssize_t size = read(info, text, sizeof text - 1);
    assert(size > 0);
    text[size] = 0;
    long long position = -1;
    assert(sscanf(text, "pos:\t%lld", &position) == 1);
    return position;
}

int main(void) {
    // One file that describes itself.
    int self = open("/dev/null", O_RDONLY);
    int info = open_info(self);
    assert(dup2(info, self) == self);
    assert(read_position(self) == 0);
    off_t end = lseek(self, 0, SEEK_CUR);
    assert(end > 0);
    assert(lseek(self, 0, SEEK_SET) == 0);
    close(info); close(self);

    // Two files that describe each other.
    int a = open("/dev/null", O_RDONLY), b = open("/dev/null", O_RDONLY);
    int about_a = open_info(a), about_b = open_info(b);
    assert(dup2(about_b, a) == a && dup2(about_a, b) == b);
    assert(read_position(a) == 0);
    assert(read_position(b) == lseek(a, 0, SEEK_CUR));
    close(a); close(b); close(about_a); close(about_b);

    // The position of another proc file is still right after a partial read.
    int status = open("/proc/self/status", O_RDONLY);
    char part[10];
    assert(read(status, part, sizeof part) == sizeof part);
    assert(lseek(status, 0, SEEK_CUR) == sizeof part);
    assert(lseek(status, 5, SEEK_CUR) == 15);
    info = open_info(status);
    assert(read_position(info) == 15);
    close(info); close(status);

    // What a program does that lists all its open files.
    DIR *dir = opendir("/proc/self/fdinfo");
    assert(dir);
    int seen = 0;
    for (struct dirent *entry; (entry = readdir(dir));) {
        if (entry->d_name[0] == '.') continue;
        info = openat(dirfd(dir), entry->d_name, O_RDONLY);
        if (info < 0) continue;
        read_position(info);
        close(info);
        seen++;
    }
    closedir(dir);
    assert(seen >= 3);
    puts("fdinfo self contract: ok");
    return 0;
}
