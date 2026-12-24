/* Days and months for planner.aob and weather.aob. tools/tests/dates_test.c tests them. */
#ifndef DATES_H
#define DATES_H

static inline const char* date_month(int m) {
    static const char* const names[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    return m >= 1 && m <= 12 ? names[m - 1] : "";
}

/* 0: Monday */
static inline const char* date_day(int weekday) {
    static const char* const names[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    return weekday >= 0 && weekday < 7 ? names[weekday] : "";
}

static inline int date_days(int y, int m) {
    return m == 2 ? 28 + ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) : 30 + ((m + (m > 7)) & 1);
}

static inline int date_weekday(int y, int m, int d) {
    if (m < 3) { m += 12; y--; }
    return (d + 13 * (m + 1) / 5 + y + y / 4 - y / 100 + y / 400 + 5) % 7;
}

/* By so many days. */
static inline void date_move(int* y, int* m, int* d, int by) {
    for (*d += by; *d < 1; *d += date_days(*y, *m)) if (--*m < 1) { *m = 12; --*y; }
    while (*d > date_days(*y, *m)) { *d -= date_days(*y, *m); if (++*m > 12) { *m = 1; ++*y; } }
}

/* "2026-12-24", ten characters and the end. */
static inline void date_text(int y, int m, int d, char* out) {
    int v[] = { y / 1000, y / 100 % 10, y / 10 % 10, y % 10, -1, m / 10, m % 10, -1, d / 10, d % 10 };
    for (int i = 0; i < 10; i++) out[i] = v[i] < 0 ? '-' : (char)('0' + v[i]);
    out[10] = '\0';
}

/* 1 if s begins with a day as above. */
static inline int date_read(const char* s, int* y, int* m, int* d) {
    int v[3] = { 0, 0, 0 };
    for (int i = 0, part = 0; i < 10; i++) {
        if (i == 4 || i == 7) { if (s[i] != '-') return 0; part++; continue; }
        if (s[i] < '0' || s[i] > '9') return 0;
        v[part] = v[part] * 10 + s[i] - '0';
    }
    if (v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > date_days(v[0], v[1])) return 0;
    *y = v[0]; *m = v[1]; *d = v[2];
    return 1;
}

#endif
