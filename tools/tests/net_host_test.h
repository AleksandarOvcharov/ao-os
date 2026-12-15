/* Shared helpers for the host-side network unit tests. */
#ifndef NET_HOST_TEST_H
#define NET_HOST_TEST_H
#include <stdio.h>
#include <stdlib.h>
#include "string.h"   // the kernel's, via -Iinclude

static int tests_run, tests_failed;

/* The kernel's string.h has no memcmp/strstr; tiny local versions. */
__attribute__((unused)) static int t_memcmp(const void* a, const void* b, size_t n) {
    const unsigned char* x = (const unsigned char*)a; const unsigned char* y = (const unsigned char*)b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
__attribute__((unused)) static const char* t_strstr(const char* h, const char* n) {
    size_t nl = strlen(n);
    for (; *h; h++) if (strncmp(h, n, nl) == 0) return h;
    return 0;
}
#define CHECK(cond) do { tests_run++; if (!(cond)) { tests_failed++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define REPORT(name) do { printf("%s %s (%d checks)\n", tests_failed ? "FAIL" : "PASS", name, tests_run); \
    return tests_failed ? 1 : 0; } while (0)
#endif
