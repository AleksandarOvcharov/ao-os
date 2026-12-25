/* A small HTTP server: httpd.aob [port]   (default 80)
 * "/" is a built-in page, "/name.txt" is that file from the current drive.
 * It serves several visitors at once: nobody waits for a slow one.
 * Run it in the background ("httpd.aob &") and stop it with "kill <pid>". */
#include "ao.h"

#define VISITORS    8
#define REQUEST_MAX 1024
#define SILENT_MAX  1000        /* ticks: then a visitor has to go */

static const char page[] =
    "<!doctype html><title>AO OS</title><h1>Served by AO OS</h1>"
    "<p>This page comes from a user program over its own TCP stack.</p>\n";

typedef struct {
    int fd;                     /* the file that is being sent, or -1 */
    int answers;                /* the request is here: buf holds what goes out now */
    int used, sent, seen;       /* bytes in buf, how many of them went out, tick of the last ones */
    char buf[REQUEST_MAX];
} visitor_t;

static visitor_t visitors[VISITORS];
static ao_poll_t list[VISITORS + 1];            /* the last one listens */

static void leave(int i) {
    if (visitors[i].fd >= 0) ao_close(visitors[i].fd);
    ao_sockclose(list[i].sock);
    list[i].sock = -1;
}

static void put(visitor_t* v, const char* text) {
    int n = (int)ao_strlen(text);
    ao_strcpy(v->buf + v->used, text);
    v->used += n;
}

static void reply(visitor_t* v, const char* status, const char* type, const char* text) {
    v->answers = 1;
    v->used = v->sent = 0;
    put(v, "HTTP/1.1 ");
    put(v, status);
    put(v, "\r\nContent-Type: ");
    put(v, type);
    put(v, "\r\nConnection: close\r\n\r\n");
    put(v, text);
}

static int ends_with(const char* s, const char* end) {
    size_t n = ao_strlen(s), e = ao_strlen(end);
    return n >= e && ao_strcmp(s + n - e, end) == 0;
}

static void answer(visitor_t* v) {
    char* path = v->buf + 4;
    if (v->buf[0] != 'G' || v->buf[1] != 'E' || v->buf[2] != 'T' || v->buf[3] != ' ') {
        reply(v, "405 Method Not Allowed", "text/plain", "only GET\n");
        return;
    }
    int len = 0;
    while (path[len] && path[len] != ' ' && path[len] != '?' && path[len] != '\r' && path[len] != '\n') len++;
    path[len] = '\0';
    ao_print("GET ");
    ao_println(path);

    if (ao_strcmp(path, "/") == 0) { reply(v, "200 OK", "text/html", page); return; }
    if (path[0] != '/') { reply(v, "400 Bad Request", "text/plain", ""); return; }
    int html = ends_with(path, ".htm") || ends_with(path, ".HTM");
    v->fd = ao_open(path + 1);
    if (v->fd < 0) reply(v, "404 Not Found", "text/plain", "no such file\n");
    else reply(v, "200 OK", html ? "text/html" : "text/plain", "");
}

/* The visitor's socket has something for us, or room. 0 = the visit is over. */
static int serve(int sock, visitor_t* v) {
    if (!v->answers) {
        int n = ao_recv(sock, v->buf + v->used, (uint32_t)(REQUEST_MAX - 1 - v->used));
        if (n <= 0) return n == AO_NET_TIMEOUT;
        v->used += n;
        v->buf[v->used] = '\0';
        int done = v->used == REQUEST_MAX - 1;         /* up to the end of the first line */
        for (int i = 0; i < v->used; i++) if (v->buf[i] == '\n') done = 1;
        if (done) answer(v);
        return 1;
    }
    if (v->sent == v->used) {
        v->used = v->fd >= 0 ? ao_read(v->fd, v->buf, REQUEST_MAX) : 0;
        v->sent = 0;
        if (v->used <= 0) return 0;
    }
    int n = ao_send(sock, v->buf + v->sent, (uint32_t)(v->used - v->sent));
    if (n > 0) v->sent += n;
    return n > 0 || n == AO_NET_TIMEOUT;
}

static int parse_port(const char* s) {
    int port = 0;
    while (s && *s >= '0' && *s <= '9' && port < 65536) port = port * 10 + (*s++ - '0');
    return (port > 0 && port < 65536) ? port : 0;
}

AO_NEEDS(AO_READ | AO_NET);

void _start(void) {
    int port = ao_argc() > 1 ? parse_port(ao_argv(1)) : 80;
    int listener = port ? ao_listen((uint16_t)port) : AO_NET_ERR;
    if (listener < 0) {
        ao_println("httpd: cannot listen (no network, or the port is taken)");
        ao_exit(1);
    }
    ao_print("httpd: listening on port ");
    ao_printint(port);
    ao_putchar('\n');

    ao_nonblocking(listener);
    for (int i = 0; i < VISITORS; i++) list[i].sock = -1;
    list[VISITORS].want = AO_POLL_IN;
    for (;;) {
        int free = -1;
        for (int i = 0; i < VISITORS; i++) {
            if (list[i].sock < 0) free = i;
            else list[i].want = visitors[i].answers ? AO_POLL_OUT : AO_POLL_IN;
        }
        list[VISITORS].sock = free < 0 ? -1 : listener;         /* full: the next one has to wait */
        if (ao_poll(list, VISITORS + 1, 100) < 0) ao_exit(1);

        int now = ao_uptime();
        for (int i = 0; i < VISITORS; i++) {
            if (list[i].sock < 0) continue;
            if (list[i].ready) visitors[i].seen = now;
            if (list[i].ready ? !serve(list[i].sock, &visitors[i]) : now - visitors[i].seen > SILENT_MAX) leave(i);
        }
        if (free >= 0 && list[VISITORS].ready) {
            int sock = ao_accept(listener, 0);
            if (sock == AO_NET_TIMEOUT) continue;
            if (sock < 0) ao_exit(1);
            ao_nonblocking(sock);
            list[free].sock = sock;
            visitors[free] = (visitor_t){ .fd = -1, .seen = now };
        }
    }
}
