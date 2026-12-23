/* The response header block, taken line by line so that its total size does
 * not matter (some sites send more than 10 KB). */
#include "http_parse.h"
#include "string.h"

int icmp_prefix(const char* line, const char* name) {
    while (*name) {
        char a = *line++, b = *name++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != b) return 0;
    }
    return 1;
}

static void end_of_line(headers_t* h) {
    const char* s = h->line;
    h->line[h->len] = '\0';

    if (h->status == 0) {                      /* "HTTP/1.x NNN ..." */
        if (!icmp_prefix(s, "http/1.")) { h->bad = 1; return; }
        while (*s && *s != ' ') s++;
        while (*s == ' ') s++;
        while (*s >= '0' && *s <= '9' && h->status < 1000) h->status = h->status * 10 + (*s++ - '0');
        if (h->status < 100 || h->status > 999) h->bad = 1;
    } else if (h->len == 0) {
        h->done = 1;
    } else if (icmp_prefix(s, "content-length:")) {
        s += 15;
        while (*s == ' ') s++;
        int32_t v = 0;
        while (*s >= '0' && *s <= '9' && v < 100000000) v = v * 10 + (*s++ - '0');
        h->content_length = v;
    } else if (icmp_prefix(s, "transfer-encoding:")) {
        for (s += 18; *s; s++)
            if (icmp_prefix(s, "chunked")) { h->chunked = 1; break; }
    } else if (icmp_prefix(s, "content-type:")) {
        s += 13;
        while (*s == ' ') s++;
        int n = 0;
        for (; *s && *s != ';' && *s != ' ' && n < (int)sizeof h->type - 1; s++) h->type[n++] = *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s;
        h->type[n] = '\0';
    } else if (icmp_prefix(s, "set-cookie:")) {
        if (h->cookie && !h->cut) h->cookie(s + 11);
    } else if (icmp_prefix(s, "location:")) {
        s += 9;
        while (*s == ' ') s++;
        int n = 0;
        while (s[n] && n < h->location_max - 1) { h->location[n] = s[n]; n++; }
        h->location[n] = '\0';
        if (s[n] || h->cut) h->location_too_long = 1;
    }
}

void headers_init(headers_t* h, char* location, int location_max) {
    memset(h, 0, sizeof(*h));
    h->content_length = -1;
    h->location = location;
    h->location_max = location_max;
    location[0] = '\0';
}

uint32_t headers_feed(headers_t* h, const uint8_t* data, uint32_t n) {
    uint32_t i = 0;
    while (i < n && !h->done && !h->bad) {
        char c = (char)data[i++];
        if (++h->total > HDR_LIMIT) h->bad = 1;
        else if (c == '\n') { end_of_line(h); h->len = 0; h->cut = 0; }
        else if (c != '\r') {
            if (h->len < HDR_LINE - 1) h->line[h->len++] = c;
            else h->cut = 1;
        }
    }
    return i;
}
