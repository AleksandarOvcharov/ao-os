/* Shared helpers for the host-side network unit tests. */
#ifndef NET_HOST_TEST_H
#define NET_HOST_TEST_H
#include <stdio.h>
#include <stdlib.h>
#include "string.h"   // the kernel's, via -Iinclude

static int tests_run, tests_failed;

/* The kernel's string.h has no memcmp/strstr; tiny local versions. */
#define t_memcmp memcmp

/* net_rand32()'s source. */
#include <stdint.h>
#include <stddef.h>
int random_bytes(void* out, size_t len) {
    static uint32_t state = 0x9E3779B9u;
    unsigned char* p = out;
    for (size_t i = 0; i < len; i++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        p[i] = (unsigned char)state;
    }
    return 0;
}
/* The buffers of TCP connections. */
uint64_t pmm_alloc_pages(uint64_t count) { return (uint64_t)(uintptr_t)malloc(count * 4096); }
__attribute__((unused)) static const char* t_strstr(const char* h, const char* n) {
    size_t nl = strlen(n);
    for (; *h; h++) if (strncmp(h, n, nl) == 0) return h;
    return 0;
}
#define CHECK(cond) do { tests_run++; if (!(cond)) { tests_failed++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define REPORT(name) do { printf("%s %s (%d checks)\n", tests_failed ? "FAIL" : "PASS", name, tests_run); \
    return tests_failed ? 1 : 0; } while (0)
__attribute__((unused)) static int fw_shut;       /* what the firewall refuses: FW_TCP, FW_UDP, FW_PING */
#endif
