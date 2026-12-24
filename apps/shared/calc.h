/* What calculator.aob works out: + - * / % ( ) on decimal numbers, exact to ten places, without floating point.
 * Numbers go up to 15 digits before the point. Tested on the host by tools/tests/apps/calc.c. */
#ifndef CALC_H
#define CALC_H

#include <stdint.h>

typedef __int128 calc_t;                /* the number times CALC_ONE */
#define CALC_ONE 10000000000LL
#define CALC_LIMIT ((calc_t)CALC_ONE * 1000000000000000LL)

typedef struct {
    const char* at;
    const char* error;                  /* the first thing that went wrong, or 0 */
    int percent;                        /* the last value was written with % */
    int depth;
} calc_state_t;

/* A program's stack is small: so many brackets in each other, and no more. */
#define CALC_DEPTH 20

/* Reads what begins with a letter or '$', if a program has such things (sheet.h). */
static calc_t (*calc_name)(calc_state_t* s);

static calc_t calc_sum(calc_state_t* s);

static calc_t calc_fail(calc_state_t* s, const char* why) {
    if (!s->error) s->error = why;
    return 0;
}

static calc_t calc_checked(calc_state_t* s, calc_t v) {
    return v >= CALC_LIMIT || v <= -CALC_LIMIT ? calc_fail(s, "The number is too big") : v;
}

/* n / d, rounded. Bit by bit: the compiler's own needs a library. */
static calc_t calc_ratio(calc_t n, calc_t d) {
    int minus = (n < 0) != (d < 0);
    unsigned __int128 a = n < 0 ? -(unsigned __int128)n : (unsigned __int128)n, b = d < 0 ? -(unsigned __int128)d : (unsigned __int128)d;
    unsigned __int128 q = 0, r = 0;
    a += b >> 1;
    for (int i = 127; i >= 0; i--) {
        r = r << 1 | (a >> i & 1);
        q <<= 1;
        if (r >= b) { r -= b; q |= 1; }
    }
    return minus ? -(calc_t)q : (calc_t)q;
}

/* v = whole * CALC_ONE + rest */
static int64_t calc_whole(calc_t v, int64_t* rest) {
    calc_t w = calc_ratio(v, CALC_ONE);
    if (w * CALC_ONE > v) w--;
    *rest = (int64_t)(v - w * CALC_ONE);
    return (int64_t)w;
}

static calc_t calc_times(calc_state_t* s, calc_t a, calc_t b) {
    int64_t a_rest, b_rest, x = calc_whole(a, &a_rest), y = calc_whole(b, &b_rest);
    calc_t about = (calc_t)x * y;
    if (about > (calc_t)4000000000000000LL || about < -(calc_t)4000000000000000LL) return calc_fail(s, "The number is too big");
    return calc_checked(s, (calc_t)x * b + calc_ratio((calc_t)a_rest * b, CALC_ONE));
}

static calc_t calc_number(calc_state_t* s) {
    if (calc_name && (*s->at == '$' || ((*s->at | 32) >= 'a' && (*s->at | 32) <= 'z'))) return calc_name(s);
    calc_t v = 0;
    int digits = 0, places = 0, point = 0;
    for (;; s->at++) {
        char c = *s->at;
        if ((c == '.' || c == ',') && !point) point = 1;
        else if (c >= '0' && c <= '9') {
            digits = 1;
            if (point && ++places > 10) continue;
            v = v * 10 + (c - '0');
            if (v >= CALC_LIMIT) return calc_fail(s, "The number is too big");
        } else break;
    }
    if (!digits) return calc_fail(s, *s->at ? "This cannot be read" : "Something is missing at the end");
    for (int i = point && places < 10 ? places : point ? 10 : 0; i < 10; i++) v *= 10;
    return calc_checked(s, v);
}

static calc_t calc_value(calc_state_t* s) {
    calc_t v;
    while (*s->at == ' ') s->at++;
    s->percent = 0;
    if (*s->at == '-' || *s->at == '+') {
        int minus = *s->at++ == '-';
        if (++s->depth > CALC_DEPTH) return calc_fail(s, "This is too deep");
        v = calc_value(s);
        s->depth--;
        return minus ? -v : v;
    }
    if (*s->at == '(') {
        s->at++;
        if (++s->depth > CALC_DEPTH) return calc_fail(s, "This is too deep");
        v = calc_sum(s);
        s->depth--;
        s->percent = 0;
        if (*s->at == ')') s->at++;
        else if (*s->at) return calc_fail(s, "This cannot be read");    /* at the end ")" may be left out */
    } else v = calc_number(s);
    while (*s->at == ' ') s->at++;
    while (*s->at == '%') {
        s->at++;
        s->percent = 1;
        v = calc_ratio(v, 100);
    }
    while (*s->at == ' ') s->at++;
    return v;
}

static calc_t calc_product(calc_state_t* s) {
    calc_t v = calc_value(s);
    while (!s->error && (*s->at == '*' || *s->at == '/' || *s->at == '(')) {
        char op = *s->at;
        if (op != '(') s->at++;                             /* 2(3+4) */
        calc_t b = calc_value(s);
        s->percent = 0;
        if (s->error) return 0;
        if (op != '/') v = calc_times(s, v, b);
        else if (!b) return calc_fail(s, "Cannot divide by zero");
        else v = calc_checked(s, calc_ratio(v * CALC_ONE, b));
    }
    return v;
}

static calc_t calc_sum(calc_state_t* s) {
    calc_t v = calc_product(s);
    while (!s->error && (*s->at == '+' || *s->at == '-')) {
        int minus = *s->at++ == '-';
        calc_t b = calc_product(s);
        if (s->percent && !s->error) b = calc_times(s, v, b);           /* 200 + 10% = 220 */
        s->percent = 0;
        v = calc_checked(s, minus ? v - b : v + b);
    }
    return v;
}

/* v as text: at most 26 characters, rounded to 8 places. */
static void calc_text(calc_t v, char out[32]) {
    int n = 0, minus = v < 0;
    v = calc_ratio(minus ? -v : v, 100);                    /* now with 8 places */
    char digits[40];
    while (v || n < 9) {
        calc_t next = calc_ratio(v, 10);
        if (next * 10 > v) next--;
        digits[n++] = (char)('0' + (int)(v - next * 10));
        v = next;
    }
    int last = 0, k = 0, zero = 1;
    while (last < 8 && digits[last] == '0') last++;
    for (int i = last; i < n; i++) if (digits[i] != '0') zero = 0;
    if (minus && !zero) out[k++] = '-';
    for (int i = n - 1; i >= last; i--) {
        if (i == 7) out[k++] = '.';
        out[k++] = digits[i];
    }
    out[k] = '\0';
}

/* Works out text. 0 and the result in out, or what is wrong with it. */
static inline const char* calc(const char* text, char out[32]) {
    calc_state_t s = { text, 0, 0, 0 };
    calc_t v = calc_sum(&s);
    if (!s.error && *s.at) calc_fail(&s, "This cannot be read");
    if (!s.error) calc_text(v, out);
    return s.error;
}

#endif
