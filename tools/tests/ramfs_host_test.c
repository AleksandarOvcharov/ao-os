#include <stdio.h>
#include <stdint.h>
#include "ramfs.h"

/* Kernel services ramfs.c needs; kmalloc counts live blocks to catch leaks. */
void* malloc(__SIZE_TYPE__);
void free(void*);
static int live, fail_alloc;
void* kmalloc(__SIZE_TYPE__ n) { if (fail_alloc) return 0; live++; return malloc(n); }
void kfree(void* p) { if (p) { live--; free(p); } }
uint64_t pmm_alloc_pages(uint64_t n) { if (fail_alloc) return 0; live++; return (uint64_t)(uintptr_t)malloc(n * 4096); }
void pmm_free_pages(uint64_t p, uint64_t n) { (void)n; live--; free((void*)(uintptr_t)p); }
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
    CHECK(ramfs_create("big", in, RAMFS_MAX_BYTES + 1) != 0);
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

    /* growing and patching in place */
    CHECK(ramfs_create("g", in, 100) == 0);
    CHECK(ramfs_write_at("g", 50, in + 1000, 200) == 0 && ramfs_read("g", out, &n, MAX_FILESIZE) == 0 && n == 250
          && same(in, out, 50) && same(in + 1000, out + 50, 200));
    CHECK(ramfs_write_at("g", 251, "x", 1) != 0 && ramfs_write_at("nope", 0, "x", 1) != 0);
    CHECK(ramfs_read_at("g", 240, out, 100) == 10 && ramfs_read_at("g", 250, out, 10) == 0 && ramfs_read_at("nope", 0, out, 1) == -1);
    fail_alloc = 1; CHECK(ramfs_write_at("g", 250, "yy", 2) != 0); fail_alloc = 0;
    CHECK(ramfs_read("g", out, &n, MAX_FILESIZE) == 0 && n == 250);
    CHECK(ramfs_write_at("g", 0, "ab", 2) == 0 && ramfs_read_at("g", 0, out, 3) == 3 && out[0] == 'a' && out[2] == in[2]);
    for (uint32_t at = 250; at < RAMFS_MAX_BYTES; at += 4096)
        CHECK(ramfs_write_at("g", at, in, at + 4096 > RAMFS_MAX_BYTES ? RAMFS_MAX_BYTES - at : 4096) == 0);
    CHECK(ramfs_write_at("g", RAMFS_MAX_BYTES, "z", 1) != 0 && live == 1);
    CHECK(ramfs_delete("g") == 0 && live == 0);

    CHECK(ramfs_create("a", in, 100) == 0 && ramfs_create("b", in + 1, 10) == 0);
    CHECK(ramfs_rename("a", "b") != 0 && ramfs_rename("nope", "c") != 0 && ramfs_rename("a", "") != 0 && ramfs_rename("a", "x/y") != 0);
    CHECK(ramfs_rename("a", "c") == 0 && ramfs_read("a", out, &n, MAX_FILESIZE) != 0 && ramfs_read("c", out, &n, MAX_FILESIZE) == 0 && n == 100 && same(in, out, n));
    CHECK(ramfs_delete("b") == 0 && ramfs_delete("c") == 0 && live == 0);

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
