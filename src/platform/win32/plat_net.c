/* The platform layer on Windows: sockets (subsystem 8), the Winsock code the multiplayer
 * module had. A PlatSocket is the SOCKET plus 1, so that NULL is no socket. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include "platform.h"

#define S(p) ((SOCKET)((uintptr_t)(p) - 1))
#define P(s) ((s) == INVALID_SOCKET ? NULL : (PlatSocket)((uintptr_t)(s) + 1))

static void zero(void *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        ((uint8_t *)p)[i] = 0;
}

static void addr(struct sockaddr_in *a, uint32_t ip, uint16_t port)
{
    zero(a, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = ip;
    a->sin_port = htons(port);
}

int plat_net_init(void)
{
    WSADATA w;
    return WSAStartup(MAKEWORD(2, 2), &w) == 0;
}

void plat_net_shutdown(void)
{
    WSACleanup();
}

void plat_socket_close(PlatSocket s)
{
    if (s)
        closesocket(S(s));
}

static void set_blocking(SOCKET s, int on)
{
    u_long nb = on ? 0 : 1;
    ioctlsocket(s, FIONBIO, &nb);
}

static void tune(SOCKET s)
{
    int one = 1, timeout = 10000;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof timeout);
}

PlatSocket plat_tcp_connect(uint32_t ip, uint16_t port, uint32_t timeout_ms)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a;
    fd_set w, e;
    struct timeval tv;
    if (s == INVALID_SOCKET)
        return NULL;
    addr(&a, ip, port);
    set_blocking(s, 0);
    if (connect(s, (struct sockaddr *)&a, sizeof a) != 0 && WSAGetLastError() != WSAEWOULDBLOCK) {
        closesocket(s);
        return NULL;
    }
    FD_ZERO(&w);
    FD_ZERO(&e);
    FD_SET(s, &w);
    FD_SET(s, &e);
    tv.tv_sec = (long)(timeout_ms / 1000);
    tv.tv_usec = (long)(timeout_ms % 1000) * 1000;
    if (select(0, NULL, &w, &e, &tv) != 1 || FD_ISSET(s, &e)) {
        closesocket(s);
        return NULL;
    }
    set_blocking(s, 1);
    tune(s);
    return P(s);
}

PlatSocket plat_tcp_listen(uint16_t port, uint16_t *actual)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a;
    int len = sizeof a;
    if (s == INVALID_SOCKET)
        return NULL;
    addr(&a, 0, port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 8) != 0 ||
        getsockname(s, (struct sockaddr *)&a, &len) != 0) {
        closesocket(s);
        return NULL;
    }
    *actual = ntohs(a.sin_port);
    return P(s);
}

PlatSocket plat_tcp_accept(PlatSocket l, uint32_t *ip)
{
    struct sockaddr_in a;
    int len = sizeof a;
    SOCKET s = accept(S(l), (struct sockaddr *)&a, &len);
    if (s == INVALID_SOCKET)
        return NULL;
    tune(s);
    *ip = a.sin_addr.s_addr;
    return P(s);
}

int plat_tcp_send(PlatSocket s, const void *p, uint32_t n)
{
    return send(S(s), (const char *)p, (int)n, 0);
}

int plat_tcp_recv(PlatSocket s, void *p, uint32_t n)
{
    return recv(S(s), (char *)p, (int)n, 0);
}

PlatSocket plat_udp_open(uint16_t port, int broadcast)
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET)
        return NULL;
    if (broadcast) {
        int one = 1;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof one);
    }
    if (port) {
        struct sockaddr_in a;
        addr(&a, 0, port);
        if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) {
            closesocket(s);
            return NULL;
        }
    }
    return P(s);
}

int plat_udp_send(PlatSocket s, uint32_t ip, uint16_t port, const void *p, uint32_t n)
{
    struct sockaddr_in a;
    addr(&a, ip, port);
    return sendto(S(s), (const char *)p, (int)n, 0, (struct sockaddr *)&a, sizeof a);
}

int plat_udp_recv(PlatSocket s, void *p, uint32_t n, uint32_t *ip, uint16_t *port)
{
    struct sockaddr_in a;
    int len = sizeof a;
    int k = recvfrom(S(s), (char *)p, (int)n, 0, (struct sockaddr *)&a, &len);
    *ip = a.sin_addr.s_addr;
    *port = ntohs(a.sin_port);
    return k;
}

uint32_t plat_net_pending(PlatSocket s)
{
    u_long avail = 0;
    if (ioctlsocket(S(s), FIONREAD, &avail) != 0)
        return 0;
    return (uint32_t)avail;
}

int plat_net_wait(const PlatSocket *s, int n, uint32_t ms, int *readable)
{
    fd_set r;
    struct timeval tv;
    int k;
    FD_ZERO(&r);
    for (int i = 0; i < n; i++)
        FD_SET(S(s[i]), &r);
    tv.tv_sec = (long)(ms / 1000);
    tv.tv_usec = (long)(ms % 1000) * 1000;
    k = select(0, &r, NULL, NULL, &tv);
    for (int i = 0; i < n; i++)
        readable[i] = k > 0 && FD_ISSET(S(s[i]), &r);
    return k;
}

uint32_t plat_net_resolve(const char *host)
{
    struct hostent *h;
    uint32_t ip = inet_addr(host);
    if (ip != INADDR_NONE)
        return ip;
    h = gethostbyname(host);
    if (h && h->h_addrtype == AF_INET && h->h_addr_list[0])
        return *(uint32_t *)h->h_addr_list[0];
    return 0;
}

int plat_net_host_ips(uint32_t *out, int max)
{
    char host[256];
    struct hostent *h;
    int n = 0;
    if (gethostname(host, sizeof host) != 0)
        return 0;
    h = gethostbyname(host);
    if (!h || h->h_addrtype != AF_INET)
        return 0;
    for (int i = 0; h->h_addr_list[i] && n < max; i++)
        out[n++] = *(uint32_t *)h->h_addr_list[i];
    return n;
}

uint32_t plat_net_route_ip(uint32_t ip, uint16_t port)
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    uint32_t r = 0;
    if (s != INVALID_SOCKET) {
        struct sockaddr_in a;
        int len = sizeof a;
        addr(&a, ip, port);
        if (connect(s, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(s, (struct sockaddr *)&a, &len) == 0)
            r = a.sin_addr.s_addr;
        closesocket(s);
    }
    return r;
}
