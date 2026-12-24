/* Formatted text. Each call writes in as few pieces as it can, so that lines of several threads stay whole. */
#include "ao/files.h"
#include "stdio.h"
#include "string.h"

typedef struct {
    char* to;
    size_t room, length;            /* what fits, and how much there was */
    int handle;                     /* where to write when it is full; -1: cut */
} out_t;

static void flush(out_t* o) { ao_fwrite(o->handle, o->to, (uint32_t)o->length); }

static void put(out_t* o, char c, int* all) {
    if (o->handle >= 0 && o->length == o->room) { flush(o); o->length = 0; }
    if (o->length < o->room) o->to[o->length++] = c;
    (*all)++;
}

static int format(out_t* o, const char* f, va_list args) {
    int all = 0;
    for (; *f; f++) {
        if (*f != '%') { put(o, *f, &all); continue; }
        int left = 0, zero = 0, width = 0, precision = -1, size = 0;
        for (f++; *f == '-' || *f == '0'; f++) { if (*f == '-') left = 1; else zero = 1; }
        if (*f == '*') { width = va_arg(args, int); f++; if (width < 0) { left = 1; width = -width; } }
        else while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') {
            precision = 0;
            if (*++f == '*') { precision = va_arg(args, int); f++; }
            else while (*f >= '0' && *f <= '9') precision = precision * 10 + *f++ - '0';
        }
        for (; *f == 'l' || *f == 'z' || *f == 'h'; f++) if (*f != 'h') size = 1;
        if (!*f) break;

        char digits[24];
        const char *text = digits + sizeof digits, *prefix = "";
        int n = 0;
        if (*f == 's') {
            text = va_arg(args, const char*);
            if (!text) text = "(null)";
            while ((precision < 0 || n < precision) && text[n]) n++;
            zero = 0;
        } else if (*f == 'c') {
            digits[0] = (char)va_arg(args, int);
            text = digits;
            n = 1;
            zero = 0;
        } else if (strchr("diuxXp", *f)) {
            unsigned long v;
            if (*f == 'p') { v = (unsigned long)va_arg(args, void*); prefix = "0x"; }
            else if (*f == 'd' || *f == 'i') {
                long s = size ? va_arg(args, long) : va_arg(args, int);
                if (s < 0) prefix = "-";
                v = s < 0 ? -(unsigned long)s : (unsigned long)s;
            } else v = size ? va_arg(args, unsigned long) : va_arg(args, unsigned);
            unsigned base = strchr("diu", *f) ? 10 : 16;
            char* d = digits + sizeof digits;
            do *--d = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % base]; while (v /= base);
            text = d;
            n = (int)(digits + sizeof digits - d);
        } else {                                /* "%%", or something unknown as it is */
            text = f;
            n = 1;
        }
        int pad = width - n - (int)strlen(prefix);
        if (!left && !zero) for (; pad > 0; pad--) put(o, ' ', &all);
        for (; *prefix; prefix++) put(o, *prefix, &all);
        if (!left) for (; pad > 0; pad--) put(o, '0', &all);
        for (int i = 0; i < n; i++) put(o, text[i], &all);
        for (; pad > 0; pad--) put(o, ' ', &all);
    }
    return all;
}

int vsnprintf(char* out, size_t size, const char* f, va_list args) {
    out_t o = { out, size ? size - 1 : 0, 0, -1 };
    int all = format(&o, f, args);
    if (size) out[o.length] = '\0';
    return all;
}

int snprintf(char* out, size_t size, const char* f, ...) {
    va_list args;
    va_start(args, f);
    int all = vsnprintf(out, size, f, args);
    va_end(args);
    return all;
}

static int print(int handle, const char* f, va_list args) {
    char buffer[256];
    out_t o = { buffer, sizeof buffer, 0, handle };
    int all = format(&o, f, args);
    if (o.length) flush(&o);
    return all;
}

int dprintf(int handle, const char* f, ...) {
    va_list args;
    va_start(args, f);
    int all = print(handle, f, args);
    va_end(args);
    return all;
}

int printf(const char* f, ...) {
    va_list args;
    va_start(args, f);
    int all = print(1, f, args);
    va_end(args);
    return all;
}

int puts(const char* s) { return printf("%s\n", s); }
int putchar(int c) { return printf("%c", c); }
