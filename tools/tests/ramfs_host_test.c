#include <stdio.h>
#include <stdint.h>
#include "ramfs.h"

/* Kernel services ramfs.c needs; kmalloc counts live blocks to catch leaks. */
void* malloc(__SIZE_TYPE__);
void free(void*);
static int live, fail_alloc;
void* kmalloc(__SIZE_TYPE__ n) { if (fail_alloc) return 0; live++; return malloc(n); }
void kfree(void* p) { if (p) { live--; free(p); } }
void klog_info(const char* m) { (void)m; }

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static char in[MAX_FILESIZE + 1], out[MAX_FILESIZE + 1];

static int same(const char* a, const char* b, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

int main(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < sizeof(in); i++) in[i] = (char)(i * 7 + i / 251);
    ramfs_init();

    CHECK(ramfs_create("big", in, MAX_FILESIZE) == 0);
    CHECK(ramfs_read("big", out, &n, MAX_FILESIZE) == 0 && n == MAX_FILESIZE && same(in, out, n));
    CHECK(ramfs_create("big", in, MAX_FILESIZE + 1) != 0);
    CHECK(ramfs_read("big", out, &n, 100) != 0 && n == MAX_FILESIZE);   /* buffer too small */

    CHECK(ramfs_create("big", in + 1, 600) == 0 && live == 1);          /* rewrite frees the old */
    CHECK(ramfs_read("big", out, &n, MAX_FILESIZE) == 0 && n == 600 && same(in + 1, out, n));

    fail_alloc = 1;                                                     /* out of memory */
    CHECK(ramfs_create("big", in, 700) != 0);
    CHECK(ramfs_create("new", in, 700) != 0);
    fail_alloc = 0;
    CHECK(ramfs_read("big", out, &n, MAX_FILESIZE) == 0 && n == 600);
    CHECK(ramfs_read("new", out, &n, MAX_FILESIZE) != 0);

    CHECK(ramfs_create("big", "", 0) == 0 && live == 0);
    CHECK(ramfs_read("big", out, &n, MAX_FILESIZE) == 0 && n == 0);

    CHECK(ramfs_create("big", in, 100) == 0);
    CHECK(ramfs_delete("big") == 0 && live == 0);

    /* table full: the refused file must not leak its buffer */
    char name[8] = "f00";
    for (int i = 0; i < MAX_FILES; i++) {
        name[1] = (char)('0' + i / 10); name[2] = (char)('0' + i % 10);
        CHECK(ramfs_create(name, in, 10) == 0);
    }
    CHECK(ramfs_create("extra", in, 10) != 0 && live == MAX_FILES);

    if (failed) return 1;
    printf("PASS ramfs (%d checks)\n", checks);
    return 0;
}
