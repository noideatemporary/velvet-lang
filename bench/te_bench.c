// Independent Zero-Dependency POSIX C Multi-Threaded epoll HTTP/1.1 Load Generator
// Compile: gcc -O3 -march=native -pthread te_bench.c -o te_bench
// Usage:   ./te_bench <port> <path> <threads> <conns_per_thread> <pipeline_depth> <duration_ms>

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static int set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl < 0) return -1;
    return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static int connect_blocking(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// Parse one complete HTTP/1.1 response from buf[0..len].
// Returns:
//   > 0 : total consumed bytes of one valid 200 OK response matching expected body
//     0 : incomplete (need more bytes)
//   < 0 : protocol / status / body mismatch error
static ssize_t parse_one_response(
    const char *buf,
    size_t len,
    const char *expected_body,
    size_t expected_body_len,
    int check_date,
    int *out_has_date,
    char *out_date_val,
    size_t out_date_cap
) {
    if (len < 16) return 0;
    const char *hdr_end = NULL;
    for (size_t i = 0; i + 3 < len; i++) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            hdr_end = buf + i;
            break;
        }
    }
    if (!hdr_end) {
        if (len > 4096) return -1;
        return 0;
    }

    // Status line check: "HTTP/1.1 200 " or "HTTP/1.0 200 "
    if (!(memcmp(buf, "HTTP/1.1 200", 12) == 0 || memcmp(buf, "HTTP/1.0 200", 12) == 0)) {
        return -2;
    }

    // Scan headers for Content-Length (and Date on sample probe)
    ssize_t content_len = -1;
    const char *p = buf;
    while (p < hdr_end) {
        const char *eol = memchr(p, '\n', (size_t)(hdr_end - p) + 2);
        if (!eol || eol > hdr_end + 1) eol = hdr_end;
        size_t l = (size_t)(eol - p);
        if (l > 0 && p[l - 1] == '\r') l--;
        if (l >= 16 && strncasecmp(p, "Content-Length:", 15) == 0) {
            const char *v = p + 15;
            while (v < p + l && (*v == ' ' || *v == '\t')) v++;
            content_len = strtol(v, NULL, 10);
        } else if (check_date && l >= 6 && strncasecmp(p, "Date:", 5) == 0) {
            const char *v = p + 5;
            while (v < p + l && (*v == ' ' || *v == '\t')) v++;
            size_t vl = (size_t)((p + l) - v);
            if (out_has_date) *out_has_date = 1;
            if (out_date_val && out_date_cap > 1) {
                if (vl >= out_date_cap) vl = out_date_cap - 1;
                memcpy(out_date_val, v, vl);
                out_date_val[vl] = '\0';
            }
        }
        if (eol >= hdr_end) break;
        p = eol + 1;
    }

    if (content_len < 0) return -3;
    size_t hdr_total = (size_t)(hdr_end - buf) + 4;
    size_t total = hdr_total + (size_t)content_len;
    if (len < total) return 0;

    if (expected_body != NULL) {
        if ((size_t)content_len != expected_body_len) return -4;
        if (memcmp(buf + hdr_total, expected_body, expected_body_len) != 0) return -5;
    }
    return (ssize_t)total;
}

typedef struct {
    int fd;
    int inflight;
    size_t tx_off;
    size_t rx_len;
    uint64_t batch_start_ns;
    char rx_buf[32768];
} conn_t;

typedef struct {
    int port;
    int conns;
    int depth;
    const char *req_batch;
    size_t req_batch_len;
    const char *expected_body;
    size_t expected_body_len;
    uint64_t t_measure_start;
    uint64_t t_measure_end;
    uint64_t reqs;
    uint64_t errors;
    uint64_t lat_sum_ns;
    uint64_t lat_batches;
} worker_arg_t;

static int flush_tx(conn_t *c, const char *batch, size_t batch_len) {
    while (c->tx_off < batch_len) {
        ssize_t nw = write(c->fd, batch + c->tx_off, batch_len - c->tx_off);
        if (nw > 0) {
            c->tx_off += (size_t)nw;
        } else if (nw < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            return 0; // wait for EPOLLOUT
        } else {
            return -1;
        }
    }
    return 1;
}

static void *worker_main(void *arg) {
    worker_arg_t *w = (worker_arg_t *)arg;
    int epfd = epoll_create1(0);
    if (epfd < 0) {
        w->errors++;
        return NULL;
    }

    conn_t *pool = calloc((size_t)w->conns, sizeof(conn_t));
    if (!pool) {
        close(epfd);
        w->errors++;
        return NULL;
    }

    for (int i = 0; i < w->conns; i++) {
        int fd = connect_blocking(w->port);
        if (fd < 0) {
            pool[i].fd = -1;
            w->errors++;
            continue;
        }
        set_nonblock(fd);
        pool[i].fd = fd;
        pool[i].inflight = w->depth;
        pool[i].tx_off = 0;
        pool[i].rx_len = 0;
        pool[i].batch_start_ns = now_ns();

        int fr = flush_tx(&pool[i], w->req_batch, w->req_batch_len);
        uint32_t evmask = EPOLLIN | (fr == 0 ? EPOLLOUT : 0);
        struct epoll_event ev;
        ev.events = evmask;
        ev.data.u32 = (uint32_t)i;
        if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) < 0) {
            close(fd);
            pool[i].fd = -1;
            w->errors++;
        }
    }

    struct epoll_event events[128];
    for (;;) {
        uint64_t tnow = now_ns();
        if (tnow >= w->t_measure_end) break;
        int wait_ms = (int)((w->t_measure_end - tnow) / 1000000ULL);
        if (wait_ms > 50) wait_ms = 50;
        if (wait_ms < 1) wait_ms = 1;

        int nev = epoll_wait(epfd, events, 128, wait_ms);
        if (nev <= 0) continue;
        tnow = now_ns();

        for (int ei = 0; ei < nev; ei++) {
            uint32_t idx = events[ei].data.u32;
            uint32_t mask = events[ei].events;
            conn_t *c = &pool[idx];
            if (c->fd < 0) continue;

            if (mask & (EPOLLERR | EPOLLHUP)) {
                if (tnow >= w->t_measure_start && tnow < w->t_measure_end) w->errors++;
                epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                close(c->fd);
                c->fd = -1;
                continue;
            }

            if ((mask & EPOLLOUT) && c->tx_off < w->req_batch_len) {
                int fr = flush_tx(c, w->req_batch, w->req_batch_len);
                if (fr < 0) {
                    if (tnow >= w->t_measure_start && tnow < w->t_measure_end) w->errors++;
                    epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                    close(c->fd);
                    c->fd = -1;
                    continue;
                } else if (fr == 1) {
                    struct epoll_event ev;
                    ev.events = EPOLLIN;
                    ev.data.u32 = idx;
                    epoll_ctl(epfd, EPOLL_CTL_MOD, c->fd, &ev);
                }
            }

            if (mask & EPOLLIN) {
                for (;;) {
                    if (c->rx_len >= sizeof(c->rx_buf)) {
                        w->errors++;
                        epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                        close(c->fd);
                        c->fd = -1;
                        break;
                    }
                    ssize_t nr = read(c->fd, c->rx_buf + c->rx_len, sizeof(c->rx_buf) - c->rx_len);
                    if (nr > 0) {
                        c->rx_len += (size_t)nr;
                    } else if (nr == 0) {
                        // Server closed connection; reconnect transparently
                        epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                        close(c->fd);
                        c->fd = -1;
                        if (tnow < w->t_measure_end) {
                            int nfd = connect_blocking(w->port);
                            if (nfd >= 0) {
                                set_nonblock(nfd);
                                c->fd = nfd;
                                c->inflight = w->depth;
                                c->tx_off = 0;
                                c->rx_len = 0;
                                c->batch_start_ns = tnow;
                                int fr = flush_tx(c, w->req_batch, w->req_batch_len);
                                struct epoll_event ev;
                                ev.events = EPOLLIN | (fr == 0 ? EPOLLOUT : 0);
                                ev.data.u32 = idx;
                                epoll_ctl(epfd, EPOLL_CTL_ADD, nfd, &ev);
                            } else {
                                w->errors++;
                            }
                        }
                        break;
                    } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        break;
                    } else if (errno == EINTR) {
                        continue;
                    } else {
                        if (tnow >= w->t_measure_start && tnow < w->t_measure_end) w->errors++;
                        epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                        close(c->fd);
                        c->fd = -1;
                        break;
                    }
                }
                if (c->fd < 0) continue;

                // Parse all complete HTTP/1.1 responses in rx_buf
                size_t pos = 0;
                int bad = 0;
                while (pos < c->rx_len && c->inflight > 0) {
                    ssize_t consumed = parse_one_response(
                        c->rx_buf + pos,
                        c->rx_len - pos,
                        w->expected_body,
                        w->expected_body_len,
                        0, NULL, NULL, 0
                    );
                    if (consumed > 0) {
                        pos += (size_t)consumed;
                        c->inflight--;
                        if (tnow >= w->t_measure_start && tnow < w->t_measure_end) {
                            w->reqs++;
                        }
                    } else if (consumed == 0) {
                        break;
                    } else {
                        bad = 1;
                        break;
                    }
                }
                if (bad) {
                    w->errors++;
                    epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                    close(c->fd);
                    c->fd = -1;
                    continue;
                }
                if (pos > 0) {
                    if (pos < c->rx_len) {
                        memmove(c->rx_buf, c->rx_buf + pos, c->rx_len - pos);
                    }
                    c->rx_len -= pos;
                }

                // Batch complete -> record latency and pipeline next batch
                if (c->inflight == 0 && tnow < w->t_measure_end) {
                    if (tnow >= w->t_measure_start) {
                        w->lat_sum_ns += (tnow - c->batch_start_ns);
                        w->lat_batches++;
                    }
                    c->inflight = w->depth;
                    c->tx_off = 0;
                    c->batch_start_ns = tnow;
                    int fr = flush_tx(c, w->req_batch, w->req_batch_len);
                    if (fr < 0) {
                        if (tnow >= w->t_measure_start && tnow < w->t_measure_end) w->errors++;
                        epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
                        close(c->fd);
                        c->fd = -1;
                    } else if (fr == 0) {
                        struct epoll_event ev;
                        ev.events = EPOLLIN | EPOLLOUT;
                        ev.data.u32 = idx;
                        epoll_ctl(epfd, EPOLL_CTL_MOD, c->fd, &ev);
                    }
                }
            }
        }
    }

    for (int i = 0; i < w->conns; i++) {
        if (pool[i].fd >= 0) close(pool[i].fd);
    }
    free(pool);
    close(epfd);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc < 7) {
        fprintf(stderr, "Usage: %s <port> <path> <threads> <conns_per_thread> <pipeline_depth> <duration_ms>\n", argv[0]);
        return 2;
    }
    int port = atoi(argv[1]);
    const char *path = argv[2];
    int threads = atoi(argv[3]);
    int conns_per_thread = atoi(argv[4]);
    int depth = atoi(argv[5]);
    int duration_ms = atoi(argv[6]);

    if (threads < 1 || threads > 64 || conns_per_thread < 1 || conns_per_thread > 512 || depth < 1 || depth > 64) {
        fprintf(stderr, "Invalid parameters\n");
        return 2;
    }

    const char *expected_body = NULL;
    size_t expected_body_len = 0;
    if (strcmp(path, "/plaintext") == 0) {
        expected_body = "Hello, World!";
        expected_body_len = 13;
    } else if (strcmp(path, "/json") == 0) {
        expected_body = "{\"message\":\"Hello, World!\"}";
        expected_body_len = 27;
    }

    // Build single request & pipelined batch buffer
    char single_req[256];
    int sreq_len = snprintf(
        single_req, sizeof(single_req),
        "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n",
        path
    );
    if (sreq_len <= 0 || sreq_len >= (int)sizeof(single_req)) return 2;

    size_t batch_len = (size_t)sreq_len * (size_t)depth;
    char *batch = malloc(batch_len);
    if (!batch) return 1;
    for (int i = 0; i < depth; i++) {
        memcpy(batch + (size_t)i * (size_t)sreq_len, single_req, (size_t)sreq_len);
    }

    // 1. Strict compliance probe on 1 connection: verify 200 OK, Date: header, exact body
    int has_date = 0;
    char date_val[128] = {0};
    {
        int pfd = connect_blocking(port);
        if (pfd < 0) {
            fprintf(stderr, "Failed to connect to 127.0.0.1:%d\n", port);
            free(batch);
            return 1;
        }
        struct timeval tv = {2, 0};
        setsockopt(pfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        if (write(pfd, single_req, (size_t)sreq_len) != sreq_len) {
            close(pfd);
            free(batch);
            return 1;
        }
        char pbuf[4096];
        size_t plen = 0;
        ssize_t pres = 0;
        while (plen < sizeof(pbuf)) {
            ssize_t nr = read(pfd, pbuf + plen, sizeof(pbuf) - plen);
            if (nr <= 0) break;
            plen += (size_t)nr;
            pres = parse_one_response(
                pbuf, plen, expected_body, expected_body_len,
                1, &has_date, date_val, sizeof(date_val)
            );
            if (pres != 0) break;
        }
        close(pfd);
        if (pres <= 0) {
            fprintf(stderr, "Compliance probe failed (code=%zd, len=%zu)\n", pres, plen);
            free(batch);
            return 1;
        }
    }

    // 2. Steady-state multi-threaded epoll load test (300 ms warmup + duration_ms measurement)
    uint64_t t0 = now_ns();
    uint64_t t_measure_start = t0 + 300ULL * 1000000ULL;
    uint64_t t_measure_end = t_measure_start + (uint64_t)duration_ms * 1000000ULL;

    pthread_t *tids = calloc((size_t)threads, sizeof(pthread_t));
    worker_arg_t *wargs = calloc((size_t)threads, sizeof(worker_arg_t));
    for (int t = 0; t < threads; t++) {
        wargs[t].port = port;
        wargs[t].conns = conns_per_thread;
        wargs[t].depth = depth;
        wargs[t].req_batch = batch;
        wargs[t].req_batch_len = batch_len;
        wargs[t].expected_body = expected_body;
        wargs[t].expected_body_len = expected_body_len;
        wargs[t].t_measure_start = t_measure_start;
        wargs[t].t_measure_end = t_measure_end;
        pthread_create(&tids[t], NULL, worker_main, &wargs[t]);
    }

    uint64_t total_reqs = 0, total_errs = 0, total_lat_ns = 0, total_batches = 0;
    for (int t = 0; t < threads; t++) {
        pthread_join(tids[t], NULL);
        total_reqs += wargs[t].reqs;
        total_errs += wargs[t].errors;
        total_lat_ns += wargs[t].lat_sum_ns;
        total_batches += wargs[t].lat_batches;
    }

    double secs = (double)duration_ms / 1000.0;
    double rps = secs > 0.0 ? ((double)total_reqs / secs) : 0.0;
    double avg_us = total_batches > 0 ? ((double)total_lat_ns / (double)total_batches / 1000.0) : 0.0;

    printf(
        "{\"reqs\": %llu, \"ms\": %d, \"rps\": %.0f, \"avg_us\": %.1f, \"errors\": %llu, \"has_date\": %s, \"date\": \"%s\"}\n",
        (unsigned long long)total_reqs,
        duration_ms,
        rps,
        avg_us,
        (unsigned long long)total_errs,
        has_date ? "true" : "false",
        date_val
    );

    free(tids);
    free(wargs);
    free(batch);
    return (total_errs == 0 && has_date) ? 0 : 1;
}
