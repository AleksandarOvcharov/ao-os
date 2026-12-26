/* Host test: days and months (apps/shared/dates.h), against the C library. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "shared/dates.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

int main(void) {
    int y = 1970, m = 1, d = 1, good = 1, back = 1;
    long days = sizeof(time_t) > 4 ? 60000 : 24855;         /* until 2134, or as far as 32 bits go: 2038 */
    for (long day = 0; day < days; day++) {
        time_t t = (time_t)day * 86400;
        struct tm* now = gmtime(&t);
        char text[11];
        int a, b, c;
        if (now->tm_year + 1900 != y || now->tm_mon + 1 != m || now->tm_mday != d || (now->tm_wday + 6) % 7 != date_weekday(y, m, d)) good = 0;
        date_text(y, m, d, text);
        if (!date_read(text, &a, &b, &c) || a != y || b != m || c != d) good = 0;
        a = y; b = m; c = d;
        date_move(&y, &m, &d, 1);
        int e = y, f = m, g = d;
        date_move(&e, &f, &g, -1);
        if (e != a || f != b || g != c) back = 0;
    }
    CHECK(good);
    CHECK(back);
    y = 2026; m = 12; d = 24;
    date_move(&y, &m, &d, 400);
    CHECK(y == 2028 && m == 1 && d == 28);
    date_move(&y, &m, &d, -400);
    CHECK(y == 2026 && m == 12 && d == 24);
    CHECK(!date_read("2026-02-29", &y, &m, &d) && !date_read("2026-13-01", &y, &m, &d) && !date_read("2026-1-1 x", &y, &m, &d) && !date_read("", &y, &m, &d));
    CHECK(date_read("2028-02-29 party", &y, &m, &d) && strcmp(date_day(date_weekday(y, m, d)), "Tuesday") == 0 && strcmp(date_month(m), "February") == 0);
    if (failed) return 1;
    printf("PASS dates (%d checks)\n", checks);
    return 0;
}
