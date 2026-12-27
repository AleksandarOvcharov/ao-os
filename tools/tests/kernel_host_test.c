/* Host test: paths with directories (kernel/fs/vfs/ over ramfs), page ranges (pmm.c) and the table of IOMMUs (dmar.c). */
#include <stdio.h>
#include <stdint.h>
#include "ramfs.h"
#include "vfs.h"
#include "pmm.h"
#include "string.h"
#include "keyboard.h"
#include "scancode.h"
#include "spinlock.h"
#include "../../kernel/editor/editor_internal.h"
#include "utf8.h"
#include "pci.h"
#include "aob.h"
#include "power.h"
#include "timer.h"
#include "../../kernel/drivers/iommu/dmar.h"

void* malloc(__SIZE_TYPE__);
void* calloc(__SIZE_TYPE__, __SIZE_TYPE__);
void free(void*);
void* kmalloc(__SIZE_TYPE__ n) { return malloc(n); }
void kfree(void* p) { free(p); }
void klog_info(const char* m) { (void)m; }
void klog_warn(const char* m) { (void)m; }
void klog_error(const char* m) { (void)m; }
uint64_t arch_irq_save(void) { return 0; }
uint64_t spin_lock(spinlock_t* l) { (void)l; return 0; }
void spin_unlock(spinlock_t* l, uint64_t f) { (void)l; (void)f; }
void arch_irq_restore(uint64_t f) { (void)f; }
char _kernel_start[1], _kernel_end[1];

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

#define BAD(field, value) do { aob_header_t h = good; h.field = (value); CHECK(aob_check(&h) != 0); } while (0)

/* What the loader may count on */
static int loadable(const aob_header_t* h) {
    uint64_t memory = (uint64_t)h->code_size + h->bss_size, text = h->version == 1 ? 0 : h->text_size;
    return memory <= (h->version == 3 ? AOB_MAX_IMAGE : AOB_MAX_FIXED) && h->entry_point < h->code_size && text <= memory + 4095 && text % 4096 == 0 &&
        (h->version != 3 || (uint64_t)h->reloc_count * 8 <= h->code_size);
}

static void aob_checks(void) {
    aob_header_t good = { .magic = AOB_MAGIC, .version = 3, .entry_point = 100, .code_size = 9000, .text_size = 8192, .bss_size = 50, .name = "good", .reloc_count = 5 };
    CHECK(aob_check(&good) == 0);
    BAD(magic, 0); BAD(version, 0); BAD(version, 99); BAD(name[1], '\n');
    BAD(code_size, 0); BAD(code_size, 0xFFFFFFFF); BAD(bss_size, 0xFFFFFFFF); BAD(bss_size, AOB_MAX_IMAGE - 8999);
    BAD(entry_point, 9000); BAD(entry_point, 8192); BAD(text_size, 100); BAD(text_size, 0xFFFFF000); BAD(text_size, 16384);
    BAD(flags, 2); BAD(reloc_count, 1126); BAD(reserved[0], 1); BAD(reserved[1], 1); BAD(needs, 32);
    aob_header_t most = good;
    most.bss_size = AOB_MAX_IMAGE - 9000;
    CHECK(aob_check(&most) == 0);
    most.version = 2;
    CHECK(aob_check(&most) != 0);
    most.bss_size = AOB_MAX_FIXED - 9000;
    CHECK(aob_check(&most) == 0);
    most = good; most.text_size = 12288;            /* up to the end of the last page */
    CHECK(aob_check(&most) == 0);

    /* Damaged in random places: refused, or still loadable */
    uint32_t seed = 1;
    int passed = 0, wrong = 0;
    for (int i = 0; i < 300000; i++) {
        aob_header_t h = good;
        for (int n = 0; n < 1 + i % 3; n++) {
            seed = seed * 1103515245 + 12345;
            uint32_t at = (seed >> 16) % sizeof h;
            seed = seed * 1103515245 + 12345;
            ((uint8_t*)&h)[at] = i % 2 ? (uint8_t)(seed >> 16) : ((uint8_t*)&h)[at] ^ (uint8_t)(1 << (seed >> 16) % 8);
        }
        if (aob_check(&h) == 0) { passed++; wrong += !loadable(&h); }
    }
    CHECK(passed > 100 && wrong == 0);
}

/* What power.c needs to do its work, which only a real computer can show. */
const uint8_t* acpi_find(const char* name, uint32_t* length) { (void)name; (void)length; return 0; }
void* vmm_map_device(uint64_t phys, uint64_t bytes) { (void)phys; (void)bytes; return 0; }
stopwatch_t stopwatch_start(void) { return (stopwatch_t){ 0, 0, 0, 0 }; }
int stopwatch_ms(stopwatch_t* t) { (void)t; return 0; }

static int off_kinds(const char* aml, uint32_t len, int kinds[2]) {
    uint8_t table[36 + 32] = { 0 };
    memcpy(table + 36, aml, len);
    return acpi_off_kinds(table, 36 + len, kinds);
}

static void power_checks(void) {
    int k[2];
    CHECK(off_kinds("\x08_S5_\x12\x06\x04\x00\x00\x00\x00", 12, k) == 1 && k[0] == 0 && k[1] == 0);             /* QEMU */
    CHECK(off_kinds("\x08\\_S5_\x12\x0A\x04\x0A\x05\x0A\x07\x00\x00", 15, k) == 1 && k[0] == 5 && k[1] == 7);       /* laptops */
    CHECK(off_kinds("\x08_S5_\x12\x40\x07\x04\x0A\x05\x0B\x05\x00\x00", 14, k) == 1 && k[0] == 5 && k[1] == 5);
    CHECK(off_kinds("\x08_S5_\x12\x04\x01\x01\x00\x00", 10, k) == 1 && k[0] == 1);
    CHECK(off_kinds("\x08_S5_\x12\x0A\x04\x0A\x09\x0A\x09\x00\x00", 14, k) == 0);            /* there are 8 kinds */
    CHECK(off_kinds("\x08_S4_\x12\x06\x04\x00\x00\x00\x00", 12, k) == 0 && off_kinds("_S5_\x14\x06\x04\x00\x00", 9, k) == 0);
    for (uint32_t n = 0; n < 15; n++) off_kinds("\x08\\_S5_\x12\xCA\x04\x0A\x05\x0C\x07\x00\x00", n, k);     /* cut off: nothing behind it is read */
}

/* One bridge, at 0:1.0, with the buses 2 to 4 behind it. */
uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset) {
    return offset == 0x18 && !bus && slot == 1 && !function ? 0x00040200 : 0;
}

static void dmar_checks(void) {
    static uint8_t t[] = {
        [48] = 0, 0, 24, 0, 0, 0, 0, 0,  0, 0, 0xD6, 0xFE, 0, 0, 0, 0,  1, 8, 0, 0, 0, 0, 2, 0,        /* a unit for 0:2.0 */
        0, 0, 48, 0, 1, 0, 0, 0,  0, 0, 0xD7, 0xFE, 0, 0, 0, 0,                                        /* one for the rest, */
        3, 8, 0, 0, 0, 0xF0, 31, 0,  1, 10, 0, 0, 0, 0, 1, 0, 5, 1,  2, 8, 0, 0, 0, 0, 1, 0,  4, 6 + 2, 0, 0, 0, 0,   /* by name 2:5.1 and the bridge */
    };
    static dmar_t d;
    uint32_t size = 48 + 24 + 16 + 8 + 10 + 8 + 8;
    t[48 + 24 + 2] = (uint8_t)(size - 72);
    CHECK(dmar_parse(t, size, &d) == 0 && d.nunits == 2 && d.nregions == 0 && d.units[0].registers == 0xFED60000);
    CHECK(d.units[1].scope.count == 2 && d.units[1].scope.ranges[0].first == 0x229 && d.units[1].scope.ranges[1].last == 0x4FF);
    CHECK(dmar_unit_of(&d, 0x10) == &d.units[0] && dmar_unit_of(&d, 0x11) == &d.units[1] && dmar_has(&d.units[1].scope, 0x300) && !dmar_has(&d.units[1].scope, 0x500));
    for (uint32_t n = 49; n < size; n++) CHECK(n == 72 || dmar_parse(t, n, &d) == -1);      /* cut off anywhere but between two */
    t[50] = 0;
    CHECK(dmar_parse(t, size, &d) == -1);                   /* a length of 0 must not go on forever */
    t[50] = 24; t[65] = 0;
    CHECK(dmar_parse(t, size, &d) == -1);
    CHECK(dmar_parse(t, 48, &d) == -1);
}

/* Memory as a computer with 6 GiB has it: a hole below 4 GiB, and something reserved in the middle. It is not there,
 * only the place where the table of its pages goes. */
static void pmm_checks(void) {
    static const e820_entry_t big[] = {
        { 0, 0x9FC00, E820_USABLE, 0 }, { 0xF0000, 0x10000, E820_RESERVED, 0 }, { 0x100000, 0x3FF00000, E820_USABLE, 0 },
        { 0x40000000, 0x5000, E820_RESERVED, 0 }, { 0x40005800, 0x7FFFA000, E820_USABLE, 0 },           /* to 0xBFFFF800: not whole pages */
        { 0xFD00000000ull, 0x300000000ull, E820_RESERVED, 0 }, { 0x100000000ull, 0xC0000000, E820_USABLE, 0 },
    };
    static const e820_entry_t small[] = { { 0, 0x9FC00, E820_USABLE, 0 }, { 0x100000, 0x1F00000, E820_USABLE, 0 } };
    const uint64_t first = 0x1000000, table = 0x1C0000 / 8 / PAGE_SIZE;
    uint8_t* memory = calloc(1, first + 0x100000);

    pmm_use(big, 7, first, memory);
    uint64_t below = (0x40000000 - first) / PAGE_SIZE + 0x3FFFA - table;
    CHECK(pmm_get_free_pages() == below && pmm_get_total_memory() == 0x9FC00 + 0x3FF00000ull + 0x7FFFA000 + 0xC0000000);
    CHECK(pmm_alloc_page() == first + table * PAGE_SIZE);                       /* above 2 GiB nothing is mapped yet */
    pmm_add(0x80000000, 0xBFFFF800);
    pmm_add(0x100000000ull, 0x1C0000000ull);
    CHECK(pmm_get_free_pages() == below - 1 + 0x3FFFF + 0xC0000);
    CHECK(pmm_alloc_page() == 0x100000000ull && pmm_alloc_pages(3) == 0x100001000ull);   /* the first 4 GiB are kept for devices */
    CHECK(pmm_alloc_pages_low(2) == first + (table + 1) * PAGE_SIZE);
    CHECK(pmm_alloc_pages(0xBFFFC) == 0x100004000ull && pmm_alloc_page() == first + (table + 3) * PAGE_SIZE);   /* until there are none above */
    pmm_free_page(0x1BFFFF000ull);
    pmm_free_page(0x100001000ull);
    CHECK(pmm_alloc_pages_low(0x3FFF0) == 0x40006000);                          /* the reserved pages are not in it */
    CHECK(pmm_alloc_pages_low(0x41000) == 0 && pmm_alloc_page() == 0x100001000ull && pmm_alloc_page() == 0x1BFFFF000ull);
    pmm_free_pages(0x100000000ull, 0xC0000);
    pmm_free_page(0x100000000ull);                                              /* twice changes nothing */
    pmm_free_page(~0ull);
    CHECK(pmm_get_free_pages() == below - 4 + 0x3FFFF + 0xC0000 - 0x3FFF0);

    pmm_use(small, 2, first, memory);                                           /* 32 MiB: all is low */
    CHECK(pmm_get_free_pages() == 0xFFF && pmm_alloc_page() == first + PAGE_SIZE && pmm_alloc_pages_low(0xFFE) == first + 2 * PAGE_SIZE);
    CHECK(pmm_alloc_page() == 0 && pmm_alloc_pages_low(1) == 0 && pmm_get_free_pages() == 0);
    pmm_free_pages(first + PAGE_SIZE, 0xFFF);
    CHECK(pmm_get_free_pages() == 0xFFF);
}

static const vfs_ops_t ops = {
    .name = "ramfs", .create = ramfs_create, .read = ramfs_read, .delete = ramfs_delete,
    .mkdir = ramfs_mkdir, .rmdir = ramfs_rmdir, .chdir = ramfs_chdir, .getcwd = ramfs_getcwd,
    .read_at = ramfs_read_at, .write_at = ramfs_write_at, .rename = ramfs_rename,
};

static int cwd_is(const char* d) { return strcmp(vfs_getcwd(), d) == 0; }

/* The editor's keys: each letter of keys is one, the others are typed. '|' in the result is the cursor. */
static const char* edited(const char* text, const char* keys) {
    static editor_t e;
    static char out[128];
    e.cols = 10; e.top = 0; e.size = e.cursor = (int)strlen(text);
    memcpy(e.text, text, (size_t)e.size);
    e.goal = edit_column(&e, e.cursor);
    for (; *keys; keys++) {
        static const char names[] = "<>^vHEDUN";
        static const int codes[] = { KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END, KEY_DELETE, KEY_PAGEUP, KEY_PAGEDOWN };
        uint32_t u;
        keys += utf8_next(keys, UTF8_MAX, &u) - 1;
        int key = (int)u;
        for (int i = 0; names[i]; i++) if (names[i] == *keys) key = codes[i];
        edit_key(&e, key, 3);
        edit_follow(&e, 3);
        int rows = 0;                               /* the cursor is on the screen */
        for (int p = e.top; p >= 0 && p != edit_row(&e, e.cursor); p = edit_next_row(&e, p)) rows++;
        if (rows > 2) return "off the screen";
    }
    memcpy(out, e.text, (size_t)e.cursor);
    out[e.cursor] = '|';
    memcpy(out + e.cursor + 1, e.text + e.cursor, (size_t)(e.size - e.cursor));
    out[e.size + 1] = 0;
    return out;
}

static void edit_checks(void) {
    static const char* const cases[][3] = {
        { "", "<>^vHED\bUN", "|" }, { "", "ab<x", "ax|b" }, { "one\ntwo", "Hx", "one\nx|two" },
        { "one\ntwo", "^E!", "one!|\ntwo" }, { "one\ntwo", "^ED", "one|two" }, { "one\ntwo", "H\b", "one|two" },
        { "one\ntwo", "D", "one\ntwo|" }, { "one\ntwo", "HDD", "one\n|o" },
        { "long line\na\nother li", "^^", "long lin|e\na\nother li" },             /* the column is kept over a short line */
        { "a\nb\nc\nd\ne\nf", "UU", "a\nb|\nc\nd\ne\nf" }, { "a\nb\nc\nd\ne", "UUN", "a\nb\nc|\nd\ne" },
        { "0123456789abcdefghijxy", "^", "0123456789ab|cdefghijxy" },                  /* rows of a long line */
        { "0123456789abcdefghijxy", "^^^", "01|23456789abcdefghijxy" }, { "0123456789abc", "^EH", "|0123456789abc" },
        { "0123456789", "^", "|0123456789" }, { "0123456789\nz", "^", "0123456789|\nz" },
        { "\tab\nabcdef", "^", "\tab|\nabcdef" }, { "\tab\nabc", "^", "|\tab\nabc" },
        { "а€", "<<x>б", "xаб|€" }, { "аб€в", "<\b", "аб|в" }, { "аб€в", "<<D", "аб|в" }, { "а", "\b\b", "|" },      /* two and three bytes */
        { "жжж\nабвг", "^", "жжж|\nабвг" }, { "abcd\nжж", "^", "ab|cd\nжж" },                                     /* a column is a character */
        { "абвгдежзийклмн", "^", "абвг|дежзийклмн" }, { "абвгдежзий\nя", "^E", "абвгдежзий|\nя" },                 /* a row is full after ten of them */
        { "абвгдежзий", "^", "|абвгдежзий" }, { "абвгдежзийк", "HEх", "абвгдежзийкх|" },
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const char* got = edited(cases[i][0], cases[i][1]);
        if (strcmp(got, cases[i][2])) printf("edit case %u: %s\n", i, got);
        CHECK(strcmp(got, cases[i][2]) == 0);
    }
}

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
    CHECK(vfs_rename("/a/b/f", "g") == 0 && vfs_read_at("/a/b/f", 0, out, 1) < 0 && vfs_read_at("/a/b/g", 0, out, 1) == 1 && cwd_is("/c"));
    CHECK(vfs_rename("/a/b/g", "x/f") != 0 && vfs_rename("/a/b/g", "..") != 0 && vfs_rename("/a/b/g", "") != 0 && vfs_rename("/a", "c") != 0);
    CHECK(vfs_rename("/a", "d") == 0 && vfs_rename("/d/b/g", "f") == 0 && vfs_rename("/d", "a") == 0 && cwd_is("/c"));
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

    /* a second filesystem (the same files) at /usb: paths go in and out of it, and so does the current directory */
    vfs_ops_t usb = ops;
    fs_file_info_t* list; int n;
    usb.list = ramfs_list; usb.shown = 1;
    CHECK(vfs_mount("/usb", &usb) == 0 && vfs_mkdir("/usb/in") == 0 && cwd_is("/c"));
    CHECK(vfs_chdir("../usb") == 0 && cwd_is("/usb") && vfs_chdir("in") == 0 && cwd_is("/usb/in"));
    CHECK(vfs_create("f", "u", 1) == 0 && vfs_read_at("/usb/in/f", 0, out, 1) == 1 && cwd_is("/usb/in"));
    CHECK(vfs_read_at("../../usb/in/f", 0, out, 1) == 1 && vfs_read_at("../usb/in/f", 0, out, 1) < 0);
    CHECK(vfs_chdir("nope") != 0 && vfs_chdir("/usbx") != 0 && cwd_is("/usb/in"));
    CHECK(vfs_chdir("../..") == 0 && cwd_is("/") && vfs_go("/usb/in") == 0 && cwd_is("/usb/in"));
    CHECK(vfs_umount("/usb") == 0 && strcmp(vfs_getcwd(), "/usb/in") != 0);
    CHECK(vfs_mount("/", &usb) == 0 && vfs_mount("/usb", &usb) == 0 && vfs_go("/") == 0 && vfs_list(&list, &n) == 0);
    CHECK(strcmp(list[n - 1].name, "usb") == 0 && list[n - 1].is_directory);
    CHECK(vfs_delete("/in/f") == 0 && vfs_rmdir("/in") == 0);

    pmm_checks();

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

    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0x47) == KEY_HOME && translate_scancode(0x47) == 0);
    CHECK(translate_scancode(0xE0) == 0 && translate_scancode(0x4F) == KEY_END && translate_scancode(0xE0) == 0 && translate_scancode(0x53) == KEY_DELETE);
    edit_checks();

    /* Alt+Shift changes the letters, in any order, but not with another key in between */
    CHECK(translate_scancode(0x38) == 0 && translate_scancode(0x2A) == 0 && !keyboard_bulgarian());
    CHECK(translate_scancode(0xAA) == 0 && keyboard_bulgarian() && translate_scancode(0xB8) == 0 && keyboard_bulgarian());
    CHECK(translate_scancode(0x1E) == 0x430 && translate_scancode(0x10) == 0x44F && translate_scancode(0x02) == '1');   /* a, q, 1 */
    CHECK(translate_scancode(0x1D) == 0 && translate_scancode(0x2E) == 3 && translate_scancode(0x9D) == 0);          /* Ctrl+C */
    CHECK(translate_scancode(0x2A) == 0 && translate_scancode(0x29) == 0x427);                                       /* Shift+` */
    CHECK(translate_scancode(0x38) == 0 && translate_scancode(0x3E) == KEY_ALT_F4);
    CHECK(translate_scancode(0xB8) == 0 && translate_scancode(0xAA) == 0 && keyboard_bulgarian());
    keyboard_set_bulgarian(0);
    CHECK(translate_scancode(0x1E) == 'a');

    /* Damaged UTF-8 is no name and no path, and neither is what cannot be seen */
    CHECK(vfs_go("/") == 0 && vfs_create("/папка", "x", 1) == 0 && vfs_read_at("/папка", 0, out, 1) == 1 && vfs_delete("/папка") == 0);
    CHECK(vfs_create("/\xEF", "x", 1) == -1 && vfs_create("a\xC0\xAF" "b", "x", 1) == -1 && vfs_create("a\x01", "x", 1) == -1 && vfs_create("a\xC2\x85", "x", 1) == -1);
    char path[64];
    CHECK(vfs_full_path(path, sizeof path, "\xC0\xAE") == -1 && vfs_read_at("/\xC0\xAE\xC0\xAE/a", 0, out, 1) < 0 && vfs_chdir("\xD0") != 0);
    CHECK(vfs_full_path(path, sizeof path, "я") == 0 && strcmp(path, "/я") == 0);

    power_checks();
    dmar_checks();
    aob_checks();

    if (failed) return 1;
    printf("PASS kernel (%d checks)\n", checks);
    return 0;
}
