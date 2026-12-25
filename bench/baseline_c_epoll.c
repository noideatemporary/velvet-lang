// Hand-Optimized Multi-Core SO_REUSEPORT + epoll HTTP/1.1 Server in C
// TechEmpower-compliant baseline: live 1s RFC 7231 Date header, dynamic snprintf JSON,
// HTTP/1.1 pipelining (up to 64 reqs/batch), 8 SO_REUSEPORT workers.
// Compile: gcc -O3 -march=native -Wall -Wextra baseline_c_epoll.c -o baseline_c_epoll
// Usage:   ./baseline_c_epoll <port>

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define MAX_CONNS 256
#define RX_CAP    8192
#define TX_CAP    16384
#define PEND_CAP  128

static const char HDR_PT_PFX[] =
    "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nServer: c-epoll\r\nConnection: keep-alive\r\n";
static const char HDR_PT_SFX[] =
    "Content-Length: 13\r\n\r\nHello, World!";

static const char HDR_JSON_PFX[] =
    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nServer: c-epoll\r\nConnection: keep-alive\r\n";
static const char HDR_CL_PFX[] = "Content-Length: ";

static const char HDR_404_PFX[] =
    "HTTP/1.1 404 Not Found\r\nContent-Type: application/json\r\nServer: c-epoll\r\nConnection: close\r\n";
static const char HDR_404_SFX[] =
    "Content-Length: 32\r\n\r\n{\"ok\":false,\"error\":\"not_found\"}";

static char g_date_hdr[64];
static size_t g_date_len = 0;

static void refresh_date_header(time_t now_sec) {
    struct tm gmt;
    gmtime_r(&now_sec, &gmt);
    g_date_len = strftime(g_date_hdr, sizeof(g_date_hdr), "Date: %a, %d %b %Y %H:%M:%S GMT\r\n", &gmt);
}

static inline int set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    return (fl < 0) ? -1 : fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

typedef struct {
    int fd;
    uint8_t active;
    uint16_t pend_len;
    char pend[PEND_CAP];
} conn_slot_t;

static conn_slot_t g_conns[MAX_CONNS];
static char g_rx[RX_CAP + 64];
static char g_tx[TX_CAP];

static int alloc_slot(void) {
    for (int i = 0; i < MAX_CONNS; i++) {
        if (!g_conns[i].active) {
            g_conns[i].active = 1;
            g_conns[i].pend_len = 0;
            return i;
        }
    }
    return -1;
}

static void close_slot(int epfd, int slot) {
    if (slot < 0 || slot >= MAX_CONNS || !g_conns[slot].active) return;
    int fd = g_conns[slot].fd;
    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
    g_conns[slot].fd = -1;
    g_conns[slot].active = 0;
    g_conns[slot].pend_len = 0;
}

static int write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    int tries = 0;
    while (off < len) {
        ssize_t nw = write(fd, buf + off, len - off);
        if (nw > 0) {
            off += (size_t)nw;
        } else if (nw < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            if (++tries >= 4096) return 0;
        } else {
            return 0;
        }
    }
    return 1;
}

// Fast "\r\n\r\n" scanner
static inline const char *find_crlfcrlf(const char *p, const char *end) {
    while (p + 4 <= end) {
        const char *cr = memchr(p, '\r', (size_t)(end - p - 3));
        if (!cr) return NULL;
        if (cr[1] == '\n' && cr[2] == '\r' && cr[3] == '\n') {
            return cr + 4;
        }
        p = cr + 1;
    }
    return NULL;
}

static size_t process_pipeline(size_t rlen, size_t *out_consumed, int *out_close) {
    size_t pos = 0;
    size_t tx_off = 0;
    int req_cnt = 0;
    int want_close = 0;

    while (pos < rlen && tx_off <= 15900 && req_cnt < 64) {
        const char *ep_ptr = find_crlfcrlf(g_rx + pos, g_rx + rlen);
        if (!ep_ptr) {
            if (rlen - pos < PEND_CAP) break;
            memcpy(g_tx + tx_off, HDR_404_PFX, sizeof(HDR_404_PFX) - 1);
            tx_off += sizeof(HDR_404_PFX) - 1;
            memcpy(g_tx + tx_off, g_date_hdr, g_date_len);
            tx_off += g_date_len;
            memcpy(g_tx + tx_off, HDR_404_SFX, sizeof(HDR_404_SFX) - 1);
            tx_off += sizeof(HDR_404_SFX) - 1;
            want_close = 1;
            pos = rlen;
            break;
        }

        size_t req_len = (size_t)(ep_ptr - (g_rx + pos));
        const char *req = g_rx + pos;

        if (req_len >= 15 && memcmp(req, "GET /plaintext ", 15) == 0) {
            memcpy(g_tx + tx_off, HDR_PT_PFX, sizeof(HDR_PT_PFX) - 1);
            tx_off += sizeof(HDR_PT_PFX) - 1;
            memcpy(g_tx + tx_off, g_date_hdr, g_date_len);
            tx_off += g_date_len;
            memcpy(g_tx + tx_off, HDR_PT_SFX, sizeof(HDR_PT_SFX) - 1);
            tx_off += sizeof(HDR_PT_SFX) - 1;
        } else if (req_len >= 10 && memcmp(req, "GET /json ", 10) == 0) {
            // TechEmpower dynamic runtime JSON serialization
            char json_body[64];
            int blen = snprintf(json_body, sizeof(json_body), "{\"message\":\"%s\"}", "Hello, World!");
            if (blen < 0) blen = 0;
            memcpy(g_tx + tx_off, HDR_JSON_PFX, sizeof(HDR_JSON_PFX) - 1);
            tx_off += sizeof(HDR_JSON_PFX) - 1;
            memcpy(g_tx + tx_off, g_date_hdr, g_date_len);
            tx_off += g_date_len;
            memcpy(g_tx + tx_off, HDR_CL_PFX, sizeof(HDR_CL_PFX) - 1);
            tx_off += sizeof(HDR_CL_PFX) - 1;
            if (blen >= 10) {
                g_tx[tx_off++] = (char)('0' + (blen / 10));
                g_tx[tx_off++] = (char)('0' + (blen % 10));
            } else {
                g_tx[tx_off++] = (char)('0' + blen);
            }
            memcpy(g_tx + tx_off, "\r\n\r\n", 4);
            tx_off += 4;
            memcpy(g_tx + tx_off, json_body, (size_t)blen);
            tx_off += (size_t)blen;
        } else {
            memcpy(g_tx + tx_off, HDR_404_PFX, sizeof(HDR_404_PFX) - 1);
            tx_off += sizeof(HDR_404_PFX) - 1;
            memcpy(g_tx + tx_off, g_date_hdr, g_date_len);
            tx_off += g_date_len;
            memcpy(g_tx + tx_off, HDR_404_SFX, sizeof(HDR_404_SFX) - 1);
            tx_off += sizeof(HDR_404_SFX) - 1;
            want_close = 1;
        }

        req_cnt++;
        pos = (size_t)(ep_ptr - g_rx);
    }

    *out_consumed = pos;
    *out_close = want_close;
    return tx_off;
}

int main(int argc, char **argv) {
    int port = (argc >= 2) ? atoi(argv[1]) : 8941;
    signal(SIGPIPE, SIG_IGN);

    // Initialize live UTC Date header BEFORE forking
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    time_t last_sec = ts.tv_sec;
    refresh_date_header(last_sec);

    // Spawn 8 workers via 3-level binary fork (same as Velvet!)
    if (fork() < 0) return 1;
    if (fork() < 0) return 1;
    if (fork() < 0) return 1;

    int sfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sfd < 0) return 1;
    int one = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    setsockopt(sfd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
    set_nonblock(sfd);

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(sfd, (struct sockaddr *)&sa, sizeof(sa)) < 0) return 2;
    if (listen(sfd, 1024) < 0) return 3;

    int epfd = epoll_create1(0);
    if (epfd < 0) return 4;
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.u64 = 0xFFFFFFFFULL;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, sfd, &ev) < 0) return 5;

    struct epoll_event events[64];
    uint64_t tick = 0;

    for (;;) {
        int nev = epoll_wait(epfd, events, 64, 500);
        tick++;
        if (nev == 0 || (tick & 4095) == 0) {
            clock_gettime(CLOCK_REALTIME, &ts);
            if (ts.tv_sec != last_sec) {
                last_sec = ts.tv_sec;
                refresh_date_header(last_sec);
            }
        }
        if (nev <= 0) continue;

        for (int ei = 0; ei < nev; ei++) {
            uint64_t slot_u = events[ei].data.u64;
            uint32_t mask = events[ei].events;

            if (slot_u == 0xFFFFFFFFULL) {
                for (;;) {
                    int cfd = accept(sfd, NULL, NULL);
                    if (cfd < 0) break;
                    set_nonblock(cfd);
                    setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                    int slot = alloc_slot();
                    if (slot < 0) {
                        close(cfd);
                    } else {
                        g_conns[slot].fd = cfd;
                        struct epoll_event cev;
                        cev.events = EPOLLIN;
                        cev.data.u64 = (uint64_t)slot;
                        if (epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &cev) < 0) {
                            close_slot(epfd, slot);
                        }
                    }
                }
            } else if (slot_u < MAX_CONNS) {
                int slot = (int)slot_u;
                if (!g_conns[slot].active) continue;
                int cfd = g_conns[slot].fd;
                if (mask & (EPOLLERR | EPOLLHUP)) {
                    close_slot(epfd, slot);
                    continue;
                }
                size_t plen = g_conns[slot].pend_len;
                if (plen >= PEND_CAP) plen = 0;
                if (plen > 0) {
                    memcpy(g_rx, g_conns[slot].pend, plen);
                    g_conns[slot].pend_len = 0;
                }
                ssize_t nr = read(cfd, g_rx + plen, RX_CAP - plen);
                if (nr == 0 || (nr < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                    close_slot(epfd, slot);
                } else if (nr > 0) {
                    size_t rlen = plen + (size_t)nr;
                    size_t consumed = 0;
                    int want_close = 0;
                    size_t tx_len = process_pipeline(rlen, &consumed, &want_close);
                    if (!want_close && consumed < rlen) {
                        size_t rem = rlen - consumed;
                        if (rem < PEND_CAP) {
                            memcpy(g_conns[slot].pend, g_rx + consumed, rem);
                            g_conns[slot].pend_len = (uint16_t)rem;
                        }
                    }
                    if (tx_len > 0) {
                        if (!write_all(cfd, g_tx, tx_len) || want_close) {
                            close_slot(epfd, slot);
                        }
                    } else if (want_close) {
                        close_slot(epfd, slot);
                    }
                }
            }
        }
    }
    return 0;
}
