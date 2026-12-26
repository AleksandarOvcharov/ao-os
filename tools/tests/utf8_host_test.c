/* Host test: UTF-8 (include/utf8.h), whole and damaged, and the code page before it (include/cp1251.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp1251.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

/* What a character of these bytes is, worked out from the encoder: the longest start that is one, or nothing. */
static int right(const unsigned char* b, int n, uint32_t u, int len) {
    char again[UTF8_MAX];
    if (u != UTF8_BAD) return utf8_put(u, again) == len && len <= n && memcmp(again, b, (size_t)len) == 0;
    if (len == 3 && memcmp(b, "\xEF\xBF\xBD", 3) == 0) return 1;
    return len >= 1 && len <= n && len <= 3 && (len == 1 || (b[0] >= 0xE0 && b[0] < 0xF5));
}

/* The bytes are a buffer of exactly their size, so that the sanitizers see a read past it. */
static int reads(const char* s, int n, const uint32_t* want, int count) {
    char* copy = malloc((size_t)n + !n);
    uint32_t u;
    int at = 0, k = 0;
    memcpy(copy, s, (size_t)n);
    for (; at < n && k < count; k++) { at += utf8_next(copy + at, n - at, &u); if (u != want[k]) break; }
    int good = at == n && k == count && utf8_count(copy, n) == count;
    free(copy);
    return good;
}
#define READS(s, ...) CHECK(reads(s, sizeof s - 1, (const uint32_t[]){ __VA_ARGS__ }, sizeof((uint32_t[]){ __VA_ARGS__ }) / 4))

static void every_character(void) {
    int bad = 0;
    for (uint32_t u = 0; u <= 0x110010; u++) {
        char s[UTF8_MAX];
        uint32_t back;
        int n = utf8_put(u, s), none = u > 0x10FFFF || (u >= 0xD800 && u < 0xE000);
        bad += utf8_next(s, n, &back) != n || back != (none ? UTF8_BAD : u) || !utf8_ok(s, n) || utf8_before(s, n) != n;
        for (int cut = 1; cut < n; cut++) bad += utf8_ok(s, cut) || utf8_unfinished(s, cut) != cut || utf8_next(s, cut, &back) != cut || back != UTF8_BAD;
        bad += utf8_unfinished(s, n) != 0;
        uint32_t big = utf8_upper(u);
        bad += utf8_put(big, s) != n || utf8_upper(big) != big;
    }
    CHECK(!bad);
}

/* All of three bytes, and all that can start a longer one with the edges of what may follow. */
static void every_sequence(void) {
    static const unsigned char edge[] = { 0x00, 0x7F, 0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF, 0xC0, 0xFF };
    int bad = 0;
    uint32_t u;
    for (uint32_t v = 0; v < 1u << 24; v++) {
        unsigned char b[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v };
        for (int n = 1; n <= 3; n++) if (n == 3 || !(v & (n == 1 ? 0xFFFF : 0xFF))) { int k = utf8_next((char*)b, n, &u); bad += !right(b, n, u, k); }
    }
    for (int a = 0xE0; a < 0x100; a++) for (int i = 0; i < 10; i++) for (int j = 0; j < 10; j++) for (int k = 0; k < 10; k++) {
        unsigned char b[4] = { (unsigned char)a, edge[i], edge[j], edge[k] };
        int len = utf8_next((char*)b, 4, &u);
        bad += !right(b, 4, u, len);
        int whole = 0;                                      /* going back finds the same places as going forward */
        for (int at = 0; at < 4; at += len) { len = utf8_next((char*)b + at, 4 - at, &u); bad += utf8_before((char*)b, at + len) != len; whole++; }
        bad += utf8_count((char*)b, 4) != whole;
    }
    CHECK(!bad);
}

static void damaged(void) {
    READS("a\xD0\xBF\xE2\x82\xAC\xF0\x9F\x98\x80", 'a', 0x43F, 0x20AC, 0x1F600);
    READS("\xC0\xAF", UTF8_BAD, UTF8_BAD);                              /* a '/' that is too long, in two, three and four bytes */
    READS("\xE0\x80\xAF", UTF8_BAD, UTF8_BAD, UTF8_BAD);
    READS("\xF0\x80\x80\xAF", UTF8_BAD, UTF8_BAD, UTF8_BAD, UTF8_BAD);
    READS("\xED\xA0\x80", UTF8_BAD, UTF8_BAD, UTF8_BAD);                /* half of a pair of UTF-16 */
    READS("\xF4\x90\x80\x80", UTF8_BAD, UTF8_BAD, UTF8_BAD, UTF8_BAD);  /* over U+10FFFF */
    READS("\xF5\x80\xFE\xFF", UTF8_BAD, UTF8_BAD, UTF8_BAD, UTF8_BAD);
    READS("\x80" "a\xBF", UTF8_BAD, 'a', UTF8_BAD);
    READS("\xD0" "a", UTF8_BAD, 'a');                                   /* cut off, and what follows is not lost */
    READS("\xE2\x82" "a\xE2\x82\xD0\xBF\xF0\x9F\x98", UTF8_BAD, 'a', UTF8_BAD, 0x43F, UTF8_BAD);
    CHECK(utf8_ok("", 0) && utf8_ok("\xEF\xBF\xBD", 3) && !utf8_ok("\xEF\xBF", 2) && !utf8_ok("a\xFF", 2) && !utf8_ok("\xF0\x9F\x98", 3));
    CHECK(utf8_unfinished("ab\xD0", 3) == 1 && utf8_unfinished("a\xE2\x80", 3) == 2 && utf8_unfinished("\xD0\xBF", 2) == 0 && utf8_unfinished("ab", 2) == 0);
    CHECK(utf8_unfinished("\x80\x80\x80\x80", 4) == 0 && utf8_unfinished("\xE0\x80", 2) == 0 && utf8_unfinished("\xC0", 1) == 0 && utf8_unfinished("", 0) == 0);

    srand(1);
    int bad = 0;
    for (int round = 0; round < 200000; round++) {          /* any bytes: every place is reached, and never one outside */
        static const char kinds[] = "a /\x80\xBF\xC0\xD0\xE0\xE2\xED\xEF\xF0\xF4\xFF";
        int n = 1 + rand() % 12, places = 0;
        char* s = malloc((size_t)n + 1);
        uint32_t u;
        for (int i = 0; i < n; i++) s[i] = rand() % 3 ? kinds[rand() % (int)(sizeof kinds - 1)] : (char)(1 + rand() % 255);
        s[n] = '\0';
        for (int i = 0, k; i < n; i += k, places++) { k = utf8_next(s + i, UTF8_MAX, &u); bad += i + k > n || utf8_before(s, i + k) != k; }
        bad += utf8_count(s, n) != places || utf8_bytes(s, n, places) != n || utf8_bytes(s, n, places + 5) != n || !utf8_same(s, s);
        for (int cut = 0; cut <= n; cut++) { int c = utf8_cut(s, cut); bad += c > cut || c + 3 < cut || (utf8_ok(s, n) && !utf8_ok(s, c)); }
        free(s);
    }
    CHECK(!bad);
}

static void places(void) {
    const char* s = "a\xD0\xBF\xE2\x82\xAC" "b";
    CHECK(utf8_count(s, 7) == 4 && utf8_bytes(s, 7, 0) == 0 && utf8_bytes(s, 7, 2) == 3 && utf8_bytes(s, 7, 3) == 6 && utf8_bytes(s, 7, 9) == 7);
    CHECK(utf8_cut(s, 2) == 1 && utf8_cut(s, 3) == 3 && utf8_cut(s, 5) == 3 && utf8_cut(s, 6) == 6 && utf8_cut(s, 100) == 7);
    CHECK(utf8_before(s, 7) == 1 && utf8_before(s, 6) == 3 && utf8_before(s, 3) == 2 && utf8_before(s, 1) == 1);

    CHECK(utf8_same("\xD0\x9F\xD0\xB8\xD0\xA1.TXT", "\xD0\xBF\xD0\x98\xD1\x81.txt") && utf8_same("\xD1\x91", "\xD0\x81") && utf8_same("caf\xC3\xA9", "CAF\xC3\x89") && utf8_same("", ""));
    CHECK(!utf8_same("a", "ab") && !utf8_same("ab", "a") && !utf8_same("\xC3\xB7", "\xC3\x97"));        /* : and x are no letters */
    CHECK(!utf8_same("\xFF", "\xFE") && !utf8_same("\xFF", "\xEF\xBF\xBD") && !utf8_same("\xC0\xAF", "/") && !utf8_same("\xD0\xB0", "a"));
    CHECK(utf8_alike("\xD0\x9F\xD0\xB0", "\xD0\xBF\xD0\xB1") == 2 && utf8_alike("ab", "Ac") == 1);       /* never half a character */

    CHECK(utf8_is_name("a \xD0\xBF") && !utf8_is_name("") && !utf8_is_name("a/b") && !utf8_is_name("a\xC0\xAF") && !utf8_is_name("a\n") && !utf8_is_name("\xC2\x85") && !utf8_is_name("\xD0"));
    CHECK(utf8_is_text(' ') && utf8_is_text(0x43F) && utf8_is_text(0x1F600) && !utf8_is_text(0x7F) && !utf8_is_text(0x80) && !utf8_is_text(0x9F) && !utf8_is_text('\n') && !utf8_is_text(0xD800));
    CHECK(key_latin(0x42F) == 'q' && key_latin(0x434) == 'd' && key_latin('Y') == 'y' && key_latin(0x80) == 0x80 && key_latin(0x4E2D) == 0x4E2D);
}

static void old_page(void) {
    char all[256], utf8[768], back[256], line[32];
    int old;
    for (int i = 0; i < 256; i++) all[i] = (char)i;
    int n = cp1251_to_utf8(all, 256, utf8);
    CHECK(n == cp1251_to_utf8(all, 256, 0) && n <= 768 && utf8_ok(utf8, n) && utf8_count(utf8, n) == 256);
    CHECK(cp1251_from_utf8(utf8, n, 0) == 256 && cp1251_from_utf8(utf8, n, back) == 256 && memcmp(all, back, 256) == 0);
    CHECK(cp1251_to_utf8("a\xEF\xFF\x84", 4, utf8) == 8 && memcmp(utf8, "a\xD0\xBF\xD1\x8F\xE2\x80\x9E", 8) == 0);
    CHECK(cp1251_from_utf8("\xE4\xB8\xAD", 3, 0) == -1 && cp1251_from_utf8("\xFF", 1, 0) == -1);

    memcpy(line, "\xEF\xBB\xBF" "a\xD0\xBF", 6);
    CHECK(text_from_file(line, 6, 6, &old) == 3 && !old && memcmp(line, "a\xD0\xBF", 3) == 0);
    memcpy(line, "a\xEF\xFF\x84", 4);
    CHECK(text_from_file(line, 4, 7, &old) == -1 && memcmp(line, "a\xEF\xFF\x84", 4) == 0);
    CHECK(text_from_file(line, 4, 8, &old) == 8 && old && memcmp(line, "a\xD0\xBF\xD1\x8F\xE2\x80\x9E", 8) == 0);
    CHECK(text_from_file(line, 8, 8, &old) == 8 && !old && text_from_file(line, 0, 0, &old) == 0 && !old);
}

int main(void) {
    every_character();
    every_sequence();
    damaged();
    places();
    old_page();
    if (failed) return 1;
    printf("PASS utf8 (%d checks)\n", checks);
    return 0;
}
