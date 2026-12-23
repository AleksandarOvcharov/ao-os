/* A small HTTP server: httpd.elf [port]   (default 80)
 * "/" is a built-in page, "/name.txt" is that file from the current drive.
 * Run it in the background ("httpd.elf &") and stop it with "kill <pid>". */
#include "ao.h"

#define REQUEST_MAX 1024
#define FILE_CHUNK  512

static const char page[] =
    "<!doctype html><title>AO OS</title><h1>Served by AO OS</h1>"
    "<p>This page comes from a user program over its own TCP stack.</p>\n";

static void send_text(int sock, const char* text) {
    ao_send(sock, text, (uint32_t)ao_strlen(text));
}

static void reply(int sock, const char* status, const char* type) {
    send_text(sock, "HTTP/1.1 ");
    send_text(sock, status);
    send_text(sock, "\r\nContent-Type: ");
    send_text(sock, type);
    send_text(sock, "\r\nConnection: close\r\n\r\n");
}

static int ends_with(const char* s, const char* end) {
    size_t n = ao_strlen(s), e = ao_strlen(end);
    return n >= e && ao_strcmp(s + n - e, end) == 0;
}

static void serve_file(int sock, const char* name) {
    int fd = ao_open(name);
    if (fd < 0) {
        reply(sock, "404 Not Found", "text/plain");
        send_text(sock, "no such file\n");
        return;
    }
    reply(sock, "200 OK", ends_with(name, ".htm") || ends_with(name, ".HTM")
                          ? "text/html" : "text/plain");
    static char chunk[FILE_CHUNK];
    int n;
    while ((n = ao_read(fd, chunk, sizeof(chunk))) > 0)
        if (ao_send(sock, chunk, (uint32_t)n) != n) break;
    ao_close(fd);
}

static void serve(int sock) {
    static char request[REQUEST_MAX];
    int used = 0;
    /* Read up to the end of the request line. */
    for (;;) {
        int n = ao_recv(sock, request + used, (uint32_t)(REQUEST_MAX - 1 - used));
        if (n <= 0) return;                 /* closed, silent for 10 s, or error */
        used += n;
        request[used] = '\0';
        int done = used == REQUEST_MAX - 1;
        for (int i = 0; i < used; i++) if (request[i] == '\n') done = 1;
        if (done) break;
    }

    if (request[0] != 'G' || request[1] != 'E' || request[2] != 'T' || request[3] != ' ') {
        reply(sock, "405 Method Not Allowed", "text/plain");
        send_text(sock, "only GET\n");
        return;
    }
    char* path = request + 4;
    int len = 0;
    while (path[len] && path[len] != ' ' && path[len] != '?' && path[len] != '\r' && path[len] != '\n') len++;
    path[len] = '\0';
    ao_print("GET ");
    ao_println(path);

    if (ao_strcmp(path, "/") == 0) {
        reply(sock, "200 OK", "text/html");
        send_text(sock, page);
    } else if (path[0] == '/') {
        serve_file(sock, path + 1);
    } else {
        reply(sock, "400 Bad Request", "text/plain");
    }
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

    for (;;) {
        int sock = ao_accept(listener, 0);
        if (sock < 0) ao_exit(1);
        serve(sock);
        ao_sockclose(sock);
    }
}
