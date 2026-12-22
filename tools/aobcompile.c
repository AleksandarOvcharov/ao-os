/* aobcompile: turns a compiled program into an .aob, the executable format of AO OS.
 *
 * The input is what the C compiler links for address 0x200000 (an ELF file;
 * it never reaches AO OS) or a raw flat binary that starts at 0x200000:
 *   x86_64-elf-gcc -std=gnu99 -ffreestanding -nostdlib -O2 -mno-red-zone -mno-sse -Iinclude \
 *       -e _start -Wl,-Ttext-segment=0x200000 -Wl,-z,max-page-size=4096 prog.c -o prog.out
 *   aobcompile [-w] prog.out prog.aob [name]
 * -w: the program opens a window, so the desktop does not run it in the terminal.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define AOB_MAGIC   0x00424F41
#define AOB_VERSION 2
#define AOB_FLAG_WINDOW 1
#define BASE        0x200000ULL
#define MAX_IMAGE   (0x800000ULL - BASE)    /* up to the user stack */

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;
    uint32_t entry_point;
    uint32_t code_size;
    uint32_t text_size;
    uint32_t bss_size;
    char name[32];
    uint32_t reserved[4];
} __attribute__((packed)) aob_header_t;

typedef struct {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} __attribute__((packed)) elf_header_t;

typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} __attribute__((packed)) elf_phdr_t;

static int die(const char* msg) {
    fprintf(stderr, "aobcompile: %s\n", msg);
    return 1;
}

static uint64_t page_up(uint64_t v) { return (v + 4095) & ~4095ULL; }

/* Lays the loadable segments out flat from BASE. */
static int from_elf(const uint8_t* in, size_t len, aob_header_t* h, uint8_t** image) {
    const elf_header_t* e = (const elf_header_t*)in;
    if (len < sizeof *e || e->ident[4] != 2 || e->machine != 62 || e->type != 2)
        return die("not a 64-bit x86-64 executable");
    if (e->phentsize != sizeof(elf_phdr_t) || e->phoff + (uint64_t)e->phnum * sizeof(elf_phdr_t) > len)
        return die("broken program headers");

    const elf_phdr_t* ph = (const elf_phdr_t*)(in + e->phoff);
    uint64_t file_end = 0, mem_end = 0, text_end = 0, data_start = ~0ULL;
    for (int i = 0; i < e->phnum; i++) {
        if (ph[i].type != 1) continue;                       /* PT_LOAD */
        if (ph[i].vaddr < BASE || ph[i].memsz < ph[i].filesz || ph[i].offset + ph[i].filesz > len)
            return die("a segment is not linked at 0x200000 or above (link with -Wl,-Ttext-segment=0x200000)");
        uint64_t f = ph[i].vaddr + ph[i].filesz - BASE, m = ph[i].vaddr + ph[i].memsz - BASE;
        if (f > file_end) file_end = f;
        if (m > mem_end) mem_end = m;
        if (ph[i].flags & 2) {                               /* PF_W */
            if (ph[i].vaddr - BASE < data_start) data_start = ph[i].vaddr - BASE;
        } else if (page_up(m) > text_end) {
            text_end = page_up(m);
        }
    }
    if (mem_end == 0) return die("nothing to load");
    if (mem_end > MAX_IMAGE) return die("the program is bigger than the 6 MiB user area");
    if (e->entry < BASE || e->entry - BASE >= file_end) return die("the entry point is outside the code");

    *image = calloc(1, file_end);
    if (!*image) return die("out of memory");
    for (int i = 0; i < e->phnum; i++)
        if (ph[i].type == 1) memcpy(*image + ph[i].vaddr - BASE, in + ph[i].offset, ph[i].filesz);

    h->entry_point = (uint32_t)(e->entry - BASE);
    h->code_size = (uint32_t)file_end;
    h->bss_size = (uint32_t)(mem_end - file_end);
    /* Read-only only if no writable byte shares its pages. */
    h->text_size = text_end <= data_start ? (uint32_t)text_end : 0;
    return 0;
}

int main(int argc, char** argv) {
    int window = argc > 1 && strcmp(argv[1], "-w") == 0;
    if (window) { argv++; argc--; }
    if (argc < 3) {
        fprintf(stderr, "Usage: aobcompile [-w] <program linked at 0x200000> <output.aob> [name]\n");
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
    h.version = AOB_VERSION;
    h.flags = window ? AOB_FLAG_WINDOW : 0;
    uint8_t* image = in;
    if (len >= 4 && memcmp(in, "\x7f" "ELF", 4) == 0) {
        if (from_elf(in, len, &h, &image)) return 1;
    } else {                                    /* flat binary: all of it writable */
        if ((uint64_t)len > MAX_IMAGE) return die("the program is bigger than the 6 MiB user area");
        h.code_size = (uint32_t)len;
    }

    const char* name = argc >= 4 ? argv[3] : argv[2];
    const char* slash = strrchr(name, '/');
    if (argc < 4 && slash) name = slash + 1;
    strncpy(h.name, name, sizeof h.name - 1);

    FILE* out = fopen(argv[2], "wb");
    if (!out || fwrite(&h, sizeof h, 1, out) != 1 || fwrite(image, 1, h.code_size, out) != h.code_size || fclose(out) != 0)
        return die("cannot write the output");
    printf("%s: %u bytes of code (%u read-only), %u of bss, entry +0x%x\n",
           argv[2], h.code_size, h.text_size, h.bss_size, h.entry_point);
    return 0;
}
