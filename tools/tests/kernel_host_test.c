/* Host test: paths with directories (vfs.c over ramfs) and page ranges (pmm.c). */
#include <stdio.h>
#include <stdint.h>
#include "ramfs.h"
#include "vfs.h"
#include "pmm.h"
#include "string.h"
#include "keyboard.h"
#include "scancode.h"
#include "cp1251.h"

void* malloc(__SIZE_TYPE__);
void free(void*);
void* kmalloc(__SIZE_TYPE__ n) { return malloc(n); }
void kfree(void* p) { free(p); }
void klog_info(const char* m) { (void)m; }
void klog_warn(const char* m) { (void)m; }
uint64_t arch_irq_save(void) { return 0; }
void arch_irq_restore(uint64_t f) { (void)f; }
char _kernel_start[1], _kernel_end[1];

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static const vfs_ops_t ops = {
    .name = "ramfs", .create = ramfs_create, .read = ramfs_read, .delete = ramfs_delete,
    .mkdir = ramfs_mkdir, .rmdir = ramfs_rmdir, .chdir = ramfs_chdir, .getcwd = ramfs_getcwd,
    .read_at = ramfs_read_at, .write_at = ramfs_write_at,
};

static int cwd_is(const char* d) { return strcmp(vfs_getcwd(), d) == 0; }

int main(void) {
    char out[8];
    ramfs_init();
    vfs_init();
    vfs_mount_root(&ops);

    CHECK(vfs_mkdir("a") == 0 && vfs_mkdir("a/b") == 0 && vfs_mkdir("c") == 0);
    CHECK(vfs_create("/a/b/f", "hi", 2) == 0 && cwd_is("/"));
    CHECK(vfs_chdir("c") == 0);
    CHECK(vfs_read_at("/a/b/f", 0, out, 2) == 2 && out[0] == 'h' && cwd_is("/c"));
    CHECK(vfs_read_at("../a/b/f", 1, out, 1) == 1 && out[0] == 'i' && cwd_is("/c"));
    CHECK(vfs_read_at("/a/nope/f", 0, out, 1) < 0 && cwd_is("/c"));
    CHECK(vfs_create("/top", "x", 1) == 0 && vfs_read_at("top", 0, out, 1) < 0);   /* not in /c */
    CHECK(vfs_chdir("/a/b") == 0 && cwd_is("/a/b"));
    CHECK(vfs_chdir("/c") == 0 && cwd_is("/c"));          /* one absolute name */
    CHECK(vfs_chdir("/nope") != 0 && cwd_is("/c"));
    CHECK(vfs_chdir("/a/b") == 0);
    CHECK(vfs_chdir("/a/nope") != 0 && cwd_is("/a/b"));
    CHECK(vfs_chdir("../../c") == 0 && cwd_is("/c"));
    CHECK(vfs_delete("/a/b/f") == 0 && vfs_rmdir("/a/b") == 0 && cwd_is("/c"));

    char text[8] = "1234567";
    strncpy(text, "a", 4);
    CHECK(memcmp(text, "a\0\0\0" "567", 8) == 0);        /* fills up to the limit, not past it */
    strncpy(text, "bcdefg", 4);
    CHECK(memcmp(text, "bcde567", 8) == 0);

    static const char* const lines[][2] = {             /* a line, and its words with | after each */
        { "a.aob  one two ", "a.aob|one|two|" }, { "", "" }, { "   ", "" },
        { "\"/my docs/x.aob\" \"b  c\" d", "/my docs/x.aob|b  c|d|" },
        { "a \"\" b", "a||b|" }, { "a \"\"", "a||" }, { "a \"b c", "a|b c|" }, { "a \"", "a||" }, { "a b\"c d", "a|b\"c|d|" },
    };
    for (unsigned i = 0; i < sizeof lines / sizeof lines[0]; i++) {
        char got[64] = { 0 };
        const char *at = lines[i][0], *word;
        for (int n; (n = next_word(&at, &word)) >= 0; strcat(got, "|")) memcpy(got + strlen(got), word, (size_t)n);
        if (strcmp(got, lines[i][1]) != 0) printf("<%s> gives <%s>\n", lines[i][0], got);
        CHECK(strcmp(got, lines[i][1]) == 0);
    }

    /* page ranges: in one piece, and a freed gap too small is skipped */
    uint64_t x = pmm_alloc_pages(3), y = pmm_alloc_pages(2);
    CHECK(x && y == x + 3 * PAGE_SIZE);
    pmm_free_pages(x, 3);
    CHECK(pmm_alloc_pages(4) == y + 2 * PAGE_SIZE);
    CHECK(pmm_alloc_pages(3) == x);
    CHECK(pmm_alloc_pages(0) == 0 && pmm_alloc_pages(1u << 30) == 0);

    /* Shift with the arrows; the Shift codes a keyboard adds around them (after 0xE0) mean nothing */
    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0x4B) == KEY_LEFT);
    CHECK(translate_scancode(0x2A) == 0);
    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0xAA) == 0);
    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0x4B) == KEY_LEFT + KEY_SHIFT);
    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0x2A) == 0 && translate_scancode(0x1E) == 'A');
    CHECK(translate_scancode(0xAA) == 0 && translate_scancode(0x1E) == 'a');

    /* Alt+Shift changes the letters, in any order, but not with another key in between */
    CHECK(translate_scancode(0x38) == 0 && translate_scancode(0x2A) == 0 && !keyboard_bulgarian());
    CHECK(translate_scancode(0xAA) == 0 && keyboard_bulgarian() && translate_scancode(0xB8) == 0 && keyboard_bulgarian());
    CHECK(translate_scancode(0x1E) == 0xE0 && translate_scancode(0x10) == 0xFF && translate_scancode(0x02) == '1');   /* a, q, 1 */
    CHECK(translate_scancode(0x1D) == 0 && translate_scancode(0x2E) == 3 && translate_scancode(0x9D) == 0);          /* Ctrl+C */
    CHECK(translate_scancode(0x2A) == 0 && translate_scancode(0x29) == 0xD7);                                       /* Shift+` */
    CHECK(translate_scancode(0x38) == 0 && translate_scancode(0x3E) == KEY_ALT_F4);
    CHECK(translate_scancode(0xB8) == 0 && translate_scancode(0xAA) == 0 && keyboard_bulgarian());
    keyboard_set_bulgarian(0);
    CHECK(translate_scancode(0x1E) == 'a');
    CHECK(cp1251_latin(0xDF) == 'q' && cp1251_latin(0xE4) == 'd' && cp1251_latin('Y') == 'y' && cp1251_latin(0x80) == 0x80);

    /* UTF-8 */
    char line[32] = "a\xD0\xBF\xD1\x8F\xE2\x80\x9E";                /* a, small pe, small ya, low quote */
    CHECK(utf8_to_cp1251(line, 8, 0) == 4 && memcmp(line, "a\xEF\xFF\x84", 4) == 0);
    CHECK(cp1251_to_utf8(line, 4, 0) == 8 && cp1251_to_utf8(line, 4, out) == 8 && memcmp(out, "a\xD0\xBF\xD1\x8F\xE2\x80\x9E", 8) == 0);
    CHECK(utf8_to_cp1251(line, 4, 1) == -1 && memcmp(line, "a\xEF\xFF\x84", 4) == 0);          /* it is not UTF-8: left alone */
    memcpy(line, "\xD0\xBF\xE4\xB8\xAD", 5);                         /* a Chinese character */
    CHECK(utf8_to_cp1251(line, 5, 0) == -1 && utf8_to_cp1251(line, 5, 1) == 2 && line[1] == '?');
    CHECK(utf8_to_cp1251(line, 0, 1) == 0 && utf8_unfinished("ab\xD0", 3) == 1 && utf8_unfinished("a\xE2\x80", 3) == 2);
    CHECK(utf8_unfinished("\xD0\xBF", 2) == 0 && utf8_unfinished("ab", 2) == 0 && utf8_unfinished("\x80\x80\x80\x80", 4) == 0);

    if (failed) return 1;
    printf("PASS kernel (%d checks)\n", checks);
    return 0;
}
