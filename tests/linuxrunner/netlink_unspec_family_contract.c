// rtnetlink dumps for a family that has no handler of its own fall back to
// PF_UNSPEC (all families), as Linux's rtnetlink_rcv_msg does: Pi-hole's FTL
// (dnsmasq) asks for a route dump with rtgen_family 1 and waits for the end of
// the dump; an NLMSG_ERROR there left it blocked forever. A dump that fails
// inside (the neighbour table, which iOS does not show to apps) ends with
// NLMSG_DONE carrying the errno, as Linux's netlink_dump() does.
#include <errno.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static int failures;
#define CHECK(c, what) do { if (!(c)) { printf("NETLINK_UNSPEC_FAIL %s (errno %d)\n", what, errno); failures++; } } while (0)

// Sends one dump request and reads to NLMSG_DONE; returns the number of data
// messages, -1 on NLMSG_ERROR or a receive failure; done_status gets DONE's status.
static int done_status;
static int dump(int fd, unsigned type, unsigned char family, unsigned seq) {
    struct { struct nlmsghdr h; struct rtmsg r; } req = {
        .h = {.nlmsg_len = sizeof(req), .nlmsg_type = type, .nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP | NLM_F_ACK, .nlmsg_seq = seq},
        .r = {.rtm_family = family},
    };
    if (send(fd, &req, sizeof(req), 0) != (ssize_t) sizeof(req)) return -1;
    int messages = 0;
    char buffer[32768] __attribute__((aligned(4)));
    for (;;) {
        ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
        if (n <= 0) return -1;
        for (struct nlmsghdr *h = (struct nlmsghdr *) buffer; NLMSG_OK(h, (size_t) n); h = NLMSG_NEXT(h, n)) {
            if (h->nlmsg_seq != seq) continue;
            if (h->nlmsg_type == NLMSG_DONE) {
                done_status = h->nlmsg_len >= NLMSG_LENGTH(sizeof(int)) ? *(int *) NLMSG_DATA(h) : 0;
                return messages;
            }
            if (h->nlmsg_type == NLMSG_ERROR) return -1;
            messages++;
        }
    }
}

int main(void) {
    int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
    // Route netlink is a runtime option (ISH_NETLINK_STUB=1, the app's
    // default); without it the socket is refused and there is nothing to test.
    if (fd < 0 && (errno == EAFNOSUPPORT || errno == EPROTONOSUPPORT)) { printf("NETLINK_UNSPEC_SKIP route netlink off\n"); return 0; }
    if (fd < 0) { printf("NETLINK_UNSPEC_FAIL socket (errno %d)\n", errno); return 1; }
    struct timeval tv = {.tv_sec = 5};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    int all_routes = dump(fd, RTM_GETROUTE, AF_UNSPEC, 1);
    int unix_routes = dump(fd, RTM_GETROUTE, AF_UNIX, 2);
    CHECK(all_routes > 0, "route dump (AF_UNSPEC) has routes");
    CHECK(unix_routes == all_routes, "route dump for a family without a handler is the AF_UNSPEC dump");
    int all_addresses = dump(fd, RTM_GETADDR, AF_UNSPEC, 3);
    int unix_addresses = dump(fd, RTM_GETADDR, AF_UNIX, 4);
    CHECK(all_addresses > 0, "address dump (AF_UNSPEC) has addresses");
    CHECK(unix_addresses == all_addresses, "address dump for a family without a handler is the AF_UNSPEC dump");
    // The neighbour dump (dnsmasq asks with family 0) always ends with DONE:
    // entries and status 0, or no entries and a negative errno.
    int neighbours = dump(fd, RTM_GETNEIGH, AF_UNSPEC, 5);
    int neighbour_status = done_status;
    CHECK(neighbours >= 0, "neighbour dump ends with NLMSG_DONE, not NLMSG_ERROR");
    CHECK(neighbour_status <= 0 && (neighbours > 0 || neighbour_status <= 0), "neighbour dump DONE status is 0 or a negative errno");
    close(fd);
    if (failures) return 1;
    printf("NETLINK_UNSPEC_FAMILY_CONTRACT_PASS routes=%d addresses=%d neighbours=%d neighbour_status=%d\n",
           all_routes, all_addresses, neighbours, neighbour_status);
    return 0;
}
