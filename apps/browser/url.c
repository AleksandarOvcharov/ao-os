#include "browser.h"

static int is_letter(char c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }

/* The length of "http" in "http:...", or 0. */
static int scheme(const char* s) {
    int n = 0;
    if (!is_letter(s[0])) return 0;
    while (is_letter(s[n]) || (s[n] >= '0' && s[n] <= '9') || s[n] == '+' || s[n] == '-' || s[n] == '.') n++;
    return s[n] == ':' ? n : 0;
}

/* Whether s starts with the small letters of word. */
static int starts(const char* s, const char* word) {
    while (*word) if ((*s++ | 32) != *word++) return 0;
    return 1;
}

/* Takes "." and ".." out of a path that starts with '/', up to the '?'. */
static void tidy(char* path) {
    char *in = path, *out = path;
    while (*in == '/') {
        int n = 1;
        while (in[n] && in[n] != '/' && in[n] != '?') n++;
        int last = in[n] != '/', dot = n == 2 && in[1] == '.', up = n == 3 && in[1] == '.' && in[2] == '.';
        if (up) while (out > path && *--out != '/') {}
        if (!dot && !up) for (int i = 0; i < n; i++) *out++ = in[i];
        else if (last) *out++ = '/';
        in += n;
    }
    while ((*out++ = *in++)) {}
}

int url_join(const char* base, const char* ref, char* out) {
    static char part[URL_MAX];
    int n = 0;
    while (*ref && (unsigned char)*ref <= ' ') ref++;
    for (; *ref && *ref != '#'; ref++) {
        unsigned char c = (unsigned char)*ref;
        if (c < ' ') continue;
        if (n > URL_MAX - 6) return -1;
        if (c > ' ' && c < 0x7F) { part[n++] = (char)c; continue; }
        part[n++] = '%';
        part[n++] = "0123456789ABCDEF"[c >> 4];
        part[n++] = "0123456789ABCDEF"[c & 15];
    }
    while (n >= 3 && part[n - 3] == '%' && part[n - 2] == '2' && part[n - 1] == '0' && !*ref) n -= 3;      /* spaces at the end */
    part[n] = '\0';

    int keep = 0, len = scheme(part);           /* how much of base stays in front */
    if (len) {
        if (!starts(part, "http://") && !starts(part, "https://")) return -1;
    } else {
        int host = scheme(base);
        if (!host || base[host + 1] != '/' || base[host + 2] != '/') return -1;
        int path = host + 3, query;
        while (base[path] && base[path] != '/' && base[path] != '?') path++;
        for (query = path; base[query] && base[query] != '?'; query++) {}
        if (!part[0]) keep = (int)ao_strlen(base);
        else if (part[0] == '/') keep = part[1] == '/' ? host + 1 : path;
        else if (part[0] == '?') keep = query;
        else for (keep = query; keep > path && base[keep - 1] != '/'; keep--) {}
        if (keep + n + 2 > URL_MAX) return -1;
        for (int i = 0; i < keep; i++) out[i] = base[i];
        if (keep == path && part[0] && part[0] != '/') out[keep++] = '/';           /* "http://host" and "page" */
    }
    ao_strcpy(out + keep, part);
    char* path = out + scheme(out) + 3;
    while (*path && *path != '/' && *path != '?') path++;
    if (*path != '/') {                         /* "http://host?x" */
        for (int i = (int)ao_strlen(path) + 1; i > 0; i--) path[i] = path[i - 1];
        *path = '/';
    }
    tidy(path);
    return 0;
}
