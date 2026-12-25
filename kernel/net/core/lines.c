/* The settings files of the network: lines of words. */
#include "net_internal.h"
#include "string.h"
#include "fs.h"

void net_word(const char** s, char out[NET_WORD]) {
    int n = 0;
    while (**s == ' ' || **s == '\t') (*s)++;
    for (; **s && **s != ' ' && **s != '\t'; (*s)++) if (n < NET_WORD - 1) out[n++] = **s;
    out[n] = '\0';
}

int net_number(const char* s, const char* end, int most) {
    int v = 0;
    if (s == end) return -1;
    for (; s < end; s++) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + *s - '0';
        if (v > most) return -1;
    }
    return v;
}

int net_read_lines(const char* path, char* text, int max, const char* (*take)(const char* line)) {
    if (fs_read_at(path, 0, 0, 0) != 0) return 0;
    int n = fs_read_at(path, 0, text, (uint32_t)max);
    if (n < 0 || n == max) return -1;
    text[n] = '\0';
    if ((int)strlen(text) != n) return -1;
    char* s = text;
    for (int number = 1; *s; number++) {
        char* line = s;
        while (*s && *s != '\n') s++;
        if (*s) *s++ = '\0';
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[len - 1] = '\0';
        while (*line == ' ' || *line == '\t') line++;
        if (*line && *line != '#' && take(line)) return number;
    }
    return 0;
}
