/* Asking a web server for something, for browser.aob and weather.aob. Include html.h before (its addresses are
 * used here) and define BODY_MAX. */
#ifndef HTTP_H
#define HTTP_H

#define HEAD_MAX 16384

static char* body;                      /* the program gives BODY_MAX bytes */
static int body_len, cut;               /* cut: there was more */

static void say(const char* s);         /* the program's: what is being done, for the user */

static int find(const char* text, int len, const char* word) {
    for (int i = 0; i < len; i++) if (h_starts(text + i, text + len, word)) return i;
    return -1;
}

/* The value of a header. 1 if it is there. */
static int header(const char* head, const char* name, char* out, int max) {
    out[0] = '\0';
    for (const char* p = head; *p; ) {
        const char* end = p;
        while (*end && *end != '\n') end++;
        if (h_starts(p, end, name) && p[h_len(name)] == ':') {
            int n = 0;
            for (p += h_len(name) + 1; p < end && h_space(*p); p++) { }
            for (; p < end && *p != '\r' && n < max - 1; p++) out[n++] = *p;
            out[n] = '\0';
            return 1;
        }
        p = *end ? end + 1 : end;
    }
    return 0;
}

static int number(const char* s, int base) {
    long v = 0;
    for (; *s && v < 0x7FFFFFF; s++) {
        int c = h_lower(*s), d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    return (int)v;
}

/* Bytes from the server, one piece at a time. */
static char piece[8192];
static int sock, piece_len, piece_at;
static const char* trouble;             /* why it failed, or 0 */

static int next_byte(void) {            /* or -1: the end, or trouble */
    if (piece_at == piece_len) {
        for (int key; (key = ao_getkey()); ) if (key == 27) trouble = "Stopped.";
        if (trouble || ui_closing) return -1;
        piece_at = 0;
        for (int waits = 0; waits < 3 && !ui_closing; waits++)      /* 10 seconds each */
            if ((piece_len = ao_recv(sock, piece, sizeof piece)) != AO_NET_TIMEOUT) break;
        if (piece_len <= 0) {
            if (piece_len < 0) trouble = piece_len == AO_NET_TIMEOUT ? "The server does not answer." : "The connection broke.";
            piece_len = 0;
            return -1;
        }
    }
    return (unsigned char)piece[piece_at++];
}

/* Up to count bytes (-1: until the end) into body. 1 if all came and there is room for more. */
static int take(int count) {
    while (count) {
        if (body_len == BODY_MAX) { cut = 1; return 0; }
        int c = next_byte();
        if (c < 0) return count < 0 && !trouble;
        body[body_len++] = (char)c;
        if (count > 0) count--;
        if (body_len % 32768 == 0) {
            char line[48] = "Loading... ", n[12];
            ao_itoa(body_len / 1024, n);
            h_add(line, sizeof line, n);
            h_add(line, sizeof line, " KB (Esc stops)");
            say(line);
        }
    }
    return 1;
}

static void take_chunks(void) {
    for (;;) {
        char size[16];
        int n = 0, c;
        while ((c = next_byte()) >= 0 && c != '\n') if (n < 15 && c != '\r') size[n++] = (char)c;
        size[n] = '\0';
        if (c < 0 || !number(size, 16)) return;
        if (!take(number(size, 16))) return;
        while ((c = next_byte()) >= 0 && c != '\n') { }
    }
}

static char head[HEAD_MAX];

/* One request. The answer's number with head and body filled, or -1 and trouble. */
static int request(const char* where) {
    url_t u;
    static char ask[URL_MAX + 512];
    char value[32], port[12];
    trouble = 0;
    if (url_parse(where, &u) != 0) { trouble = "This is not an address."; return -1; }
    char line[160] = "Connecting to ";
    h_add(line, sizeof line, u.host);
    h_add(line, sizeof line, "...");
    say(line);
    if (u.https) {
        sock = ao_tls_connect(u.host, (uint16_t)u.port);
        if (sock < 0) {
            static char why[128];
            why[0] = '\0';
            ao_tls_error(why, sizeof why);
            trouble = why[0] ? why : "There is no secure connection to this server.";
            return -1;
        }
    } else {
        uint32_t ip;
        if (ao_resolve(u.host, &ip) != 0) { trouble = "There is no server with this name, or no network."; return -1; }
        sock = ao_connect(ip, (uint16_t)u.port);
        if (sock < 0) { trouble = "The server does not accept connections."; return -1; }
    }
    ask[0] = '\0';
    h_add(ask, sizeof ask, "GET ");
    if (*u.path != '/') h_add(ask, sizeof ask, "/");
    int n = h_len(ask);
    for (const char* p = u.path; *p && *p != '#' && n < URL_MAX + 200; p++) {
        if (*p == ' ') { ask[n++] = '%'; ask[n++] = '2'; ask[n++] = '0'; } else ask[n++] = *p;
    }
    ask[n] = '\0';
    h_add(ask, sizeof ask, " HTTP/1.1\r\nHost: ");
    h_add(ask, sizeof ask, u.host);
    if (u.port != (u.https ? 443 : 80)) { ao_itoa(u.port, port); h_add(ask, sizeof ask, ":"); h_add(ask, sizeof ask, port); }
    h_add(ask, sizeof ask, "\r\nUser-Agent: Mozilla/5.0 (AO OS) Browser/1.0\r\nAccept: text/html, text/*;q=0.8, */*;q=0.1\r\n"
                           "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
    piece_len = piece_at = body_len = cut = 0;
    if (ao_send(sock, ask, (uint32_t)h_len(ask)) < 0) { trouble = "The connection broke."; ao_sockclose(sock); return -1; }

    int code = 0, c = 0;
    do {                                                    /* 1xx: the real answer follows */
        n = 0;
        while ((c = next_byte()) >= 0) {
            if (n < HEAD_MAX - 1) head[n++] = (char)c;
            if (c == '\n' && ((n >= 2 && head[n - 2] == '\n') || (n >= 4 && head[n - 3] == '\n'))) break;
            if (n == HEAD_MAX - 1) { trouble = "The answer is not a page."; break; }
        }
        head[n] = '\0';
        const char* p = head;
        while (*p && *p != ' ' && *p != '\n') p++;
        code = h_starts(head, head + n, "http/") && *p == ' ' ? number(p + 1, 10) : 0;
    } while (code >= 100 && code < 200 && !trouble && c >= 0);
    if (!trouble && !code) trouble = "The server gave no answer that makes sense.";
    if (!trouble) {
        if (header(head, "transfer-encoding", value, sizeof value) && find(value, h_len(value), "chunked") >= 0) take_chunks();
        else take(header(head, "content-length", value, sizeof value) ? number(value, 10) : -1);
    }
    ao_sockclose(sock);
    if (trouble && body_len && !h_same(trouble, "Stopped.")) trouble = 0;       /* show what came */
    return trouble ? -1 : code;
}

#endif
