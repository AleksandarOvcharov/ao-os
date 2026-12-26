/* Long file names (VFAT): the entries that precede an 8.3 entry, and the
 * named view of a directory. They are UTF-16 on the disk and UTF-8 here.
 * shortcut: one of up to 255 characters that takes more than 255 bytes (120 Cyrillic letters are fine) shows as its
 * 8.3 alias, until FS_MAX_FILENAME grows. */
#include "fat_internal.h"
#include "utf8.h"

#define LFN_CHARS 13
#define LFN_UNITS 260                           /* of UTF-16, in the 20 entries that a name can have */
#define ALIAS_MAX 24                            /* "NAME.EXT" with letters of two bytes, and the 0 */
#define LFN_LAST  0x40

/* Where the 13 UTF-16 characters sit in an entry. */
static const uint8_t slot[LFN_CHARS] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};

static uint8_t checksum(const fat_dir_entry_t* e) {
    const uint8_t* p = (const uint8_t*)e;           /* the 11 name bytes */
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) sum = (uint8_t)(((sum >> 1) | (sum << 7)) + p[i]);
    return sum;
}

/* 0, or -1 if it is damaged, too long or has what is not text. */
static int from_utf16(const uint16_t* in, char out[FS_MAX_FILENAME]) {
    int n = 0;
    for (; *in; in++) {
        uint32_t u = *in;
        char text[UTF8_MAX];
        if (u >= 0xD800 && u < 0xDC00 && in[1] >= 0xDC00 && in[1] < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (*++in - 0xDC00u);
        int k = utf8_put(u, text);
        if (!utf8_is_text(u) || u == '/' || n + k >= FS_MAX_FILENAME) return -1;
        memcpy(out + n, text, (size_t)k);
        n += k;
    }
    out[n] = 0;
    return n ? 0 : -1;
}

/* name is UTF-8 of at most 255 bytes. How many units it has; out ends with a 0. */
static int to_utf16(const char* name, uint16_t out[LFN_UNITS]) {
    int n = 0;
    uint32_t u;
    while (*name) {
        name += utf8_next(name, UTF8_MAX, &u);
        if (u > 0xFFFF) {
            out[n++] = (uint16_t)(0xD800 + ((u - 0x10000) >> 10));
            u = 0xDC00 + (u & 0x3FF);
        }
        out[n++] = (uint16_t)u;
    }
    out[n] = 0;
    return n;
}

static char lower_if(int lower, char c) { return lower && c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* A letter of an 8.3 name, which other systems write in a code page of DOS: 866, the Cyrillic one, is as good a guess as any. */
static int short_letter(char c, char* out) {
    uint8_t b = (uint8_t)c;
    if (b < 0x80) { *out = b < ' ' || b == 0x7F ? '?' : c; return 1; }
    uint32_t u = b < 0xB0 ? 0x410u + b - 0x80 : b >= 0xE0 && b < 0xF0 ? 0x440u + b - 0xE0 : b == 0xF0 ? 0x401 : b == 0xF1 ? 0x451 : '?';
    return utf8_put(u, out);
}

/* "NAME.EXT" of an 8.3 entry. */
static void short_name(const fat_dir_entry_t* e, char out[ALIAS_MAX]) {
    int p = 0;
    for (int i = 0; i < 8 && e->name[i] != ' '; i++) {
        char c = !i && e->name[0] == 5 ? (char)0xE5 : e->name[i];       /* 0xE5 itself means deleted */
        p += short_letter(lower_if(e->nt_reserved & LOWER_NAME, c), out + p);
    }
    if (e->ext[0] != ' ') {
        out[p++] = '.';
        for (int i = 0; i < 3 && e->ext[i] != ' '; i++) p += short_letter(lower_if(e->nt_reserved & LOWER_EXT, e->ext[i]), out + p);
    }
    out[p] = 0;
}

/* The next file or directory at or after *index: returns the index of its 8.3
 * entry and fills long_name ("" if it has none), or -1 at the end. */
static int dir_next(uint32_t dir, int* index, fat_dir_entry_t* e, char long_name[FS_MAX_FILENAME]) {
    int expect = 0, known = 0;              /* the next ordinal of a run */
    uint8_t sum = 0;
    uint16_t units[LFN_UNITS + 1];
    for (int i = *index; i < MAX_DIR_ENTRIES; i++) {
        if (dir_read(dir, i, e) != 0 || (uint8_t)e->name[0] == 0) break;
        const uint8_t* raw = (const uint8_t*)e;
        if ((uint8_t)e->name[0] == 0xE5) { expect = 0; sum = 0; long_name[0] = 0; continue; }
        if (e->attr == ATTR_LFN) {
            int order = raw[0] & 0x3F;
            if (raw[0] & LFN_LAST) {
                expect = order; sum = raw[13]; known = 1;
                memset(units, 0, sizeof units);
            }
            if (!order || order != expect || raw[13] != sum) { expect = 0; sum = 0; long_name[0] = 0; continue; }
            expect = order - 1 ? order - 1 : -1;            /* -1: run complete */
            for (int c = 0; c < LFN_CHARS; c++) {
                int at = (order - 1) * LFN_CHARS + c;
                uint16_t u = (uint16_t)(raw[slot[c]] | (raw[slot[c] + 1] << 8));
                if (u == 0 || u == 0xFFFF) continue;
                if (at >= LFN_UNITS) known = 0;
                else units[at] = u;
            }
            continue;
        }
        if (e->attr & ATTR_VOLUME_ID) { expect = 0; continue; }
        if (expect != -1 || !known || sum != checksum(e) || from_utf16(units, long_name) != 0) long_name[0] = 0;
        *index = i + 1;
        return i;
    }
    return -1;
}

int find_entry(uint32_t dir, const char* name, fat_dir_entry_t* out, int* out_index) {
    fat_dir_entry_t e;
    char long_name[FS_MAX_FILENAME] = "", alias[ALIAS_MAX];
    int next = 0, i;
    while ((i = dir_next(dir, &next, &e, long_name)) >= 0) {
        short_name(&e, alias);
        if ((long_name[0] && utf8_same(long_name, name)) || utf8_same(alias, name)) {
            if (out) *out = e;
            if (out_index) *out_index = i;
            return 0;
        }
        long_name[0] = 0;
    }
    return -1;
}

int list_entry(uint32_t dir, int* next, fat_dir_entry_t* e, char name[FS_MAX_FILENAME]) {
    name[0] = 0;
    if (dir_next(dir, next, e, name) < 0) return -1;
    if (!name[0]) short_name(e, name);
    return 0;
}

/* Marks the 8.3 entry at index and the long name in front of it as free. */
int remove_entry(uint32_t dir, int index) {
    fat_dir_entry_t e;
    if (dir_read(dir, index, &e) != 0) return -1;
    uint8_t sum = checksum(&e);
    e.name[0] = (char)0xE5;
    if (dir_write(dir, index, &e) != 0) return -1;
    for (int i = index - 1; i >= 0; i--) {
        if (dir_read(dir, i, &e) != 0 || e.attr != ATTR_LFN || (uint8_t)e.name[0] == 0xE5 ||
            ((const uint8_t*)&e)[13] != sum) break;
        int last = (uint8_t)e.name[0] & LFN_LAST;
        e.name[0] = (char)0xE5;
        if (dir_write(dir, i, &e) != 0) return -1;
        if (last) break;
    }
    return 0;
}

/* ── Creating ───────────────────────────────────────────────────────────── */

static int short_char(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return 1;
    for (const char* s = "!#$%&'()-@^_`{}~"; *s; s++) if (c == *s) return 1;
    return 0;
}

static int fits_8_3(const char* name) {
    int base = 0, ext = -1;
    for (const char* p = name; *p; p++) {
        if (*p == '.') {
            if (ext >= 0 || !base) return 0;
            ext = 0;
        } else if (!short_char(*p)) return 0;
        else if (ext < 0) { if (++base > 8) return 0; }
        else if (++ext > 3) return 0;
    }
    return base > 0 && ext != 0;
}

/* Which parts of an 8.3 name have small letters and no capital ones. */
static uint8_t small_letters(const char* name) {
    int small[2] = { 0, 0 }, capital[2] = { 0, 0 }, ext = 0;
    for (; *name; name++) {
        if (*name == '.') ext = 1;
        small[ext] |= *name >= 'a' && *name <= 'z';
        capital[ext] |= *name >= 'A' && *name <= 'Z';
    }
    return (uint8_t)((small[0] && !capital[0] ? LOWER_NAME : 0) | (small[1] && !capital[1] ? LOWER_EXT : 0));
}

static int valid_long_name(const char* name) {
    size_t n = strlen(name);
    if (!utf8_is_name(name) || n >= FS_MAX_FILENAME) return 0;
    for (const char* p = name; *p; p++) for (const char* s = "\\:*?\"<>|"; *s; s++) if (*p == *s) return 0;
    return name[n - 1] != '.' && name[n - 1] != ' ';
}

static int alias_taken(uint32_t dir, const char sfn[11]) {
    fat_dir_entry_t e;
    for (int i = 0; i < MAX_DIR_ENTRIES; i++) {
        if (dir_read(dir, i, &e) != 0 || (uint8_t)e.name[0] == 0) break;
        if ((uint8_t)e.name[0] == 0xE5 || e.attr == ATTR_LFN) continue;
        int k = 0;
        while (k < 11 && ((const char*)&e)[k] == sfn[k]) k++;
        if (k == 11) return 1;
    }
    return 0;
}

/* The character of an 8.3 name for one that starts at p; 0 for a byte that goes on with it. */
static char alias_char(const char* p) {
    if (((unsigned char)*p & 0xC0) == 0x80) return 0;
    return short_char(*p) ? (char)utf8_upper((unsigned char)*p) : '_';
}

/* "Long name.text" -> "LONGNA~1TEX", with the first free number. */
static int make_alias(uint32_t dir, const char* name, char sfn[11]) {
    const char* dot = 0;
    for (const char* p = name; *p; p++) if (*p == '.' && p != name) dot = p;
    char base[8];
    int n = 0, e = 8;
    memset(sfn, ' ', 11);
    for (const char* p = name; *p && p != dot && n < 8; p++)
        if (*p != ' ' && *p != '.' && alias_char(p)) base[n++] = alias_char(p);
    for (const char* p = dot ? dot + 1 : ""; *p && e < 11; p++)
        if (*p != ' ' && alias_char(p)) sfn[e++] = alias_char(p);
    for (int number = 1; number <= MAX_DIR_ENTRIES; number++) {
        char digits[4];
        int d = 0;
        for (int v = number; v; v /= 10) digits[d++] = (char)('0' + v % 10);
        int keep = n < 7 - d ? n : 7 - d, p = 0;
        memset(sfn, ' ', 8);
        while (p < keep) { sfn[p] = base[p]; p++; }
        sfn[p++] = '~';
        while (d) sfn[p++] = digits[--d];
        if (!alias_taken(dir, sfn)) return 0;
    }
    return -1;
}

/* Adds name to dir; e carries everything but the name. 0 or -1. */
int add_entry(uint32_t dir, const char* name, fat_dir_entry_t* e) {
    char sfn[11];
    uint16_t units[LFN_UNITS];
    int length = 0, longs = 0;
    e->nt_reserved = 0;
    if (fits_8_3(name)) {
        make_sfn(name, sfn);
        e->nt_reserved = small_letters(name);
    } else {
        if (!valid_long_name(name) || make_alias(dir, name, sfn) != 0) return -1;
        length = to_utf16(name, units);
        longs = (length + LFN_CHARS - 1) / LFN_CHARS;
    }
    memcpy(e->name, sfn, 8);
    memcpy(e->ext, sfn + 8, 3);
    int first = free_entries(dir, longs + 1);
    if (first < 0) return -1;
    for (int k = 0; k < longs; k++) {           /* stored last part first */
        int order = longs - k;
        fat_dir_entry_t l;
        uint8_t* raw = (uint8_t*)&l;
        memset(&l, 0, sizeof(l));
        raw[0] = (uint8_t)(order | (k == 0 ? LFN_LAST : 0));
        l.attr = ATTR_LFN;
        raw[13] = checksum(e);
        for (int c = 0; c < LFN_CHARS; c++) {
            int at = (order - 1) * LFN_CHARS + c;
            uint16_t u = at <= length ? units[at] : 0xFFFF;
            raw[slot[c]] = (uint8_t)u;
            raw[slot[c] + 1] = (uint8_t)(u >> 8);
        }
        if (dir_write(dir, first + k, &l) != 0) return -1;
    }
    return dir_write(dir, first + longs, e);
}
