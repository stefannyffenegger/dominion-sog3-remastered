/* The platform layer on POSIX: sockets (../platform.h, subsystem 8), BSD sockets doing what
 * the Windows implementation's Winsock code does (win32/plat_net.c). A PlatSocket is the
 * descriptor plus 1, so that NULL is no socket. Differences from Winsock taken care of:
 * waiting uses poll (no descriptor limit); a send to a closed connection fails instead of
 * raising SIGPIPE; this machine's addresses are its interfaces' (what Windows lists for its
 * host name; Linux often gives only 127.0.0.1 there). */
#include "../platform.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#define FD(p) ((int)((uintptr_t)(p) - 1))
#define P(fd) ((fd) < 0 ? NULL : (PlatSocket)((uintptr_t)(fd) + 1))

static void addr(struct sockaddr_in *a, uint32_t ip, uint16_t port)
{
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = ip;
    a->sin_port = htons(port);
}

int plat_net_init(void) { return 1; }
void plat_net_shutdown(void) {}

void plat_socket_close(PlatSocket s)
{
    if (s)
        close(FD(s));
}

static void set_blocking(int s, int on)
{
    int f = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? f & ~O_NONBLOCK : f | O_NONBLOCK);
}

/* for games: no delay, and a send gives up after 10 s */
static void tune(int s)
{
    int one = 1;
    struct timeval tv = {10, 0};
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
}

PlatSocket plat_tcp_connect(uint32_t ip, uint16_t port, uint32_t timeout_ms)
{
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP);
    struct sockaddr_in a;
    if (s < 0)
        return NULL;
    addr(&a, ip, port);
    set_blocking(s, 0);
    if (connect(s, (struct sockaddr *)&a, sizeof a) != 0 && errno != EINPROGRESS) {
        close(s);
        return NULL;
    }
    struct pollfd pf = {s, POLLOUT, 0};
    int err = 0;
    socklen_t len = sizeof err;
    if (poll(&pf, 1, (int)timeout_ms) != 1 || getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) || err) {
        close(s);
        return NULL;
    }
    set_blocking(s, 1);
    tune(s);
    return P(s);
}

PlatSocket plat_tcp_listen(uint16_t port, uint16_t *actual)
{
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP);
    struct sockaddr_in a;
    socklen_t len = sizeof a;
    if (s < 0)
        return NULL;
    addr(&a, 0, port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 8) != 0 ||
        getsockname(s, (struct sockaddr *)&a, &len) != 0) {
        close(s);
        return NULL;
    }
    *actual = ntohs(a.sin_port);
    return P(s);
}

PlatSocket plat_tcp_accept(PlatSocket l, uint32_t *ip)
{
    struct sockaddr_in a;
    socklen_t len = sizeof a;
    int s = accept4(FD(l), (struct sockaddr *)&a, &len, SOCK_CLOEXEC);
    if (s < 0)
        return NULL;
    tune(s);
    *ip = a.sin_addr.s_addr;
    return P(s);
}

int plat_tcp_send(PlatSocket s, const void *p, uint32_t n) { return (int)send(FD(s), p, n, MSG_NOSIGNAL); }
int plat_tcp_recv(PlatSocket s, void *p, uint32_t n) { return (int)recv(FD(s), p, n, 0); }

PlatSocket plat_udp_open(uint16_t port, int broadcast)
{
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP);
    if (s < 0)
        return NULL;
    if (broadcast) {
        int one = 1;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    }
    if (port) {
        struct sockaddr_in a;
        addr(&a, 0, port);
        if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) {
            close(s);
            return NULL;
        }
    }
    return P(s);
}

int plat_udp_send(PlatSocket s, uint32_t ip, uint16_t port, const void *p, uint32_t n)
{
    struct sockaddr_in a;
    addr(&a, ip, port);
    return (int)sendto(FD(s), p, n, MSG_NOSIGNAL, (struct sockaddr *)&a, sizeof a);
}

int plat_udp_recv(PlatSocket s, void *p, uint32_t n, uint32_t *ip, uint16_t *port)
{
    struct sockaddr_in a;
    socklen_t len = sizeof a;
    memset(&a, 0, sizeof a);
    int k = (int)recvfrom(FD(s), p, n, 0, (struct sockaddr *)&a, &len);
    *ip = a.sin_addr.s_addr;
    *port = ntohs(a.sin_port);
    return k;
}

uint32_t plat_net_pending(PlatSocket s)
{
    int avail = 0;
    if (ioctl(FD(s), FIONREAD, &avail) != 0 || avail < 0)
        return 0;
    return (uint32_t)avail;
}

int plat_net_wait(const PlatSocket *s, int n, uint32_t ms, int *readable)
{
    struct pollfd pf[64];
    if (n > 64)
        n = 64;
    for (int i = 0; i < n; i++)
        pf[i] = (struct pollfd){FD(s[i]), POLLIN, 0};
    int k = poll(pf, (nfds_t)n, (int)ms);
    for (int i = 0; i < n; i++)
        readable[i] = k > 0 && (pf[i].revents & (POLLIN | POLLHUP | POLLERR)) != 0;
    return k;
}

uint32_t plat_net_resolve(const char *host)
{
    struct in_addr in;
    if (inet_aton(host, &in))
        return in.s_addr;
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_INET;
    uint32_t ip = 0;
    if (!getaddrinfo(host, NULL, &hints, &res) && res)
        ip = ((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr;
    if (res)
        freeaddrinfo(res);
    return ip;
}

/* the IPv4 addresses of the interfaces that are up, not the loopback (or only it if
 * there are no others) */
int plat_net_host_ips(uint32_t *out, int max)
{
    struct ifaddrs *list = NULL;
    int n = 0;
    if (getifaddrs(&list))
        return 0;
    for (struct ifaddrs *i = list; i && n < max; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) && !(i->ifa_flags & IFF_LOOPBACK))
            out[n++] = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr;
    if (!n && max)
        out[n++] = htonl(INADDR_LOOPBACK);
    freeifaddrs(list);
    return n;
}

uint32_t plat_net_route_ip(uint32_t ip, uint16_t port)
{
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP);
    uint32_t r = 0;
    if (s >= 0) {
        struct sockaddr_in a;
        socklen_t len = sizeof a;
        addr(&a, ip, port);
        if (connect(s, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(s, (struct sockaddr *)&a, &len) == 0)
            r = a.sin_addr.s_addr;
        close(s);
    }
    return r;
}
