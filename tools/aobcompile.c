/* aobcompile: turns a compiled program into an .aob, the executable format of AO OS.
 *
 * The input is what the C compiler links (an ELF file; it never reaches AO OS):
 *   x86_64-elf-gcc -std=gnu99 -ffreestanding -nostdlib -O2 -mno-red-zone -mno-sse -Iinclude -fpie -pie \
 *       -fvisibility=hidden -Wl,--no-dynamic-linker -e _start -Wl,-z,max-page-size=4096 prog.c -o prog.out
 * That runs at any address (version 3). One linked for address 0x200000 with
 * -fno-pie -no-pie -Wl,-Ttext-segment=0x200000 still works (version 2), and so does a raw flat binary for it.
 *   aobcompile [-w] prog.out prog.aob [name]
 * -w: the program opens a window, so the desktop does not run it in the terminal.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "../include/aob.h"

#define BASE 0x200000ULL        /* USER_CODE_BASE */

typedef struct {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} __attribute__((packed)) elf_header_t;

typedef struct {
    uint32_t name, type;
    uint64_t flags, addr, offset, size;
    uint32_t link, info;
    uint64_t align, entsize;
} __attribute__((packed)) elf_shdr_t;

typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} __attribute__((packed)) elf_phdr_t;

static int die(const char* msg) {
    fprintf(stderr, "aobcompile: %s\n", msg);
    return 1;
}

static uint64_t page_up(uint64_t v) { return (v + 4095) & ~4095ULL; }

static int by_value(const void* a, const void* b) {
    uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
    return x < y ? -1 : x > y;
}

/* The words that hold an address, from the linker's table: their offsets go to *relocs, and what is there
 * without the program's address into the image. */
static int relocations(const elf_phdr_t* dynamic, const uint8_t* in, uint8_t* image, aob_header_t* h, uint32_t** relocs) {
    const uint64_t* d = (const uint64_t*)(in + dynamic->offset);
    uint64_t at = 0, size = 0;
    for (uint64_t i = 0; i + 1 < dynamic->filesz / 8 && d[i]; i += 2) {
        if (d[i] == 7) at = d[i + 1];                                   /* DT_RELA */
        else if (d[i] == 8) size = d[i + 1];                            /* DT_RELASZ */
        else if (d[i] == 1) return die("it needs a shared library");    /* DT_NEEDED */
        else if ((d[i] == 2 || d[i] == 35) && d[i + 1]) return die("unknown relocations (link with -Wl,-z,nopack-relative-relocs)");   /* DT_PLTRELSZ, DT_RELRSZ */
    }
    if (at > h->code_size || size > h->code_size - at) return die("broken relocations");
    const uint64_t* r = (const uint64_t*)(image + at);
    uint32_t count = (uint32_t)(size / 24);
    *relocs = malloc(count * 4 + 1);
    if (!*relocs) return die("out of memory");
    for (uint32_t i = 0; i < count; i++) {
        if ((uint32_t)r[3 * i + 1] != 8) return die("something in it is not defined, or it was not compiled with -fpie -fvisibility=hidden");      /* R_X86_64_RELATIVE */
        uint64_t where = r[3 * i];
        if (where % 8) return die("a pointer that is not at a multiple of 8 (a packed structure?)");
        if (where + 8 > h->code_size) return die("broken relocations");
        (*relocs)[i] = (uint32_t)where;
    }
    for (uint32_t i = 0; i < count; i++) memcpy(image + (*relocs)[i], &r[3 * i + 2], 8);
    qsort(*relocs, count, 4, by_value);
    h->reloc_count = count;
    return 0;
}

/* What AO_NEEDS() in ao.h says: a section of its own. */
static int needs(const uint8_t* in, size_t len, uint32_t* out) {
    const elf_header_t* e = (const elf_header_t*)in;
    const elf_shdr_t* s = (const elf_shdr_t*)(in + e->shoff);
    *out = AOB_ALL;
    if (!e->shnum) return 0;
    if (e->shentsize != sizeof *s || e->shoff > len || e->shnum * sizeof *s > len - e->shoff || e->shstrndx >= e->shnum) return die("broken sections");
    const elf_shdr_t* names = &s[e->shstrndx];
    static const char wanted[] = ".ao_needs";
    for (int i = 0; i < e->shnum; i++) {
        uint64_t at = names->offset + s[i].name;
        if (at > len || sizeof wanted > len - at || memcmp(in + at, wanted, sizeof wanted) != 0) continue;
        if (s[i].size != 4 || s[i].offset > len - 4) return die("AO_NEEDS is there more than once");
        memcpy(out, in + s[i].offset, 4);
        if (*out & ~AOB_ALL) return die("AO_NEEDS says something unknown");
    }
    return 0;
}

/* Lays the loadable segments out flat. */
static int from_elf(const uint8_t* in, size_t len, aob_header_t* h, uint8_t** image, uint32_t** relocs) {
    const elf_header_t* e = (const elf_header_t*)in;
    if (len < sizeof *e || e->ident[4] != 2 || e->machine != 62 || (e->type != 2 && e->type != 3))
        return die("not a 64-bit x86-64 executable");
    if (e->phentsize != sizeof(elf_phdr_t) || e->phoff + (uint64_t)e->phnum * sizeof(elf_phdr_t) > len)
        return die("broken program headers");

    h->version = e->type;                                    /* 3: linked with -pie, for any address */
    const uint64_t base = e->type == 3 ? 0 : BASE;
    const elf_phdr_t *ph = (const elf_phdr_t*)(in + e->phoff), *dynamic = 0;
    uint64_t file_end = 0, mem_end = 0, text_end = 0, data_start = ~0ULL;
    for (int i = 0; i < e->phnum; i++) {
        if (ph[i].type == 2 && ph[i].offset + ph[i].filesz <= len) dynamic = &ph[i];     /* PT_DYNAMIC */
        if (ph[i].type != 1) continue;                       /* PT_LOAD */
        if (ph[i].vaddr < base || ph[i].memsz < ph[i].filesz || ph[i].offset + ph[i].filesz > len)
            return die("a segment is not linked at 0x200000 or above (link with -pie, or with -Wl,-Ttext-segment=0x200000)");
        uint64_t f = ph[i].vaddr + ph[i].filesz - base, m = ph[i].vaddr + ph[i].memsz - base;
        if (f > file_end) file_end = f;
        if (m > mem_end) mem_end = m;
        if (ph[i].flags & 2) {                               /* PF_W */
            if (ph[i].vaddr - base < data_start) data_start = ph[i].vaddr - base;
        } else if (page_up(m) > text_end) {
            text_end = page_up(m);
        }
    }
    if (mem_end == 0) return die("nothing to load");
    if (mem_end > (e->type == 3 ? AOB_MAX_IMAGE : AOB_MAX_FIXED)) return die("the program is too big (64 MiB, or 6 for a fixed address)");
    if (e->entry < base || e->entry - base >= file_end) return die("the entry point is outside the code");

    *image = calloc(1, file_end);
    if (!*image) return die("out of memory");
    for (int i = 0; i < e->phnum; i++)
        if (ph[i].type == 1) memcpy(*image + ph[i].vaddr - base, in + ph[i].offset, ph[i].filesz);

    h->entry_point = (uint32_t)(e->entry - base);
    h->code_size = (uint32_t)file_end;
    h->bss_size = (uint32_t)(mem_end - file_end);
    /* Read-only only if no writable byte shares its pages. */
    h->text_size = text_end <= data_start ? (uint32_t)text_end : 0;
    if (e->type == 2) return 0;
    return needs(in, len, &h->needs) || (dynamic && relocations(dynamic, in, *image, h, relocs));
}

int main(int argc, char** argv) {
    int window = argc > 1 && strcmp(argv[1], "-w") == 0;
    if (window) { argv++; argc--; }
    if (argc < 3) {
        fprintf(stderr, "Usage: aobcompile [-w] <linked program> <output.aob> [name]\n");
        return 1;
    }

    FILE* f = fopen(argv[1], "rb");
    if (!f) return die("cannot open the input");
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* in = len > 0 ? malloc(len) : NULL;
    if (!in || fread(in, 1, len, f) != (size_t)len) return die("cannot read the input");
    fclose(f);

    aob_header_t h;
    memset(&h, 0, sizeof h);
    h.magic = AOB_MAGIC;
    h.flags = window ? AOB_FLAG_WINDOW : 0;
    uint8_t* image = in;
    uint32_t* relocs = 0;
    if (len >= 4 && memcmp(in, "\x7f" "ELF", 4) == 0) {
        if (from_elf(in, len, &h, &image, &relocs)) return 1;
    } else {                                    /* flat binary: all of it writable */
        if ((uint64_t)len > AOB_MAX_FIXED) return die("the program is bigger than 6 MiB");
        h.version = 2;
        h.code_size = (uint32_t)len;
    }

    const char* name = argc >= 4 ? argv[3] : argv[2];
    const char* slash = strrchr(name, '/');
    if (argc < 4 && slash) name = slash + 1;
    strncpy(h.name, name, sizeof h.name - 1);

    FILE* out = fopen(argv[2], "wb");
    if (!out || fwrite(&h, sizeof h, 1, out) != 1 || fwrite(image, 1, h.code_size, out) != h.code_size ||
        (relocs && fwrite(relocs, 4, h.reloc_count, out) != h.reloc_count) || fclose(out) != 0)
        return die("cannot write the output");
    printf("%s: version %u, %u bytes of code (%u read-only), %u of bss, entry +0x%x, %u relocations, needs %u\n",
           argv[2], h.version, h.code_size, h.text_size, h.bss_size, h.entry_point, h.reloc_count, h.needs);
    return 0;
}
