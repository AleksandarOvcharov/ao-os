/* BOOTX64.EFI: starts AO OS on computers whose firmware is UEFI.
 *
 * It does what stage1 and stage2 do on a BIOS: reads the kernel from the boot area of the disk it was
 * started from, leaves the memory map, the screen and the font where the kernel looks for them, and
 * jumps to 1 MiB with the same page tables. */
#include <stdint.h>
#include "bootinfo.h"
#include "bootlayout.h"
#include "font.h"

#define EFIAPI __attribute__((ms_abi))
typedef uint64_t status_t;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } guid_t;

typedef struct text_out {
    void* reset;
    status_t (EFIAPI *write)(struct text_out*, const uint16_t*);
} text_out_t;

typedef struct { uint32_t type, pad; uint64_t start, virt, pages, attributes; } memory_t;

typedef struct {
    uint8_t header[24];
    void *raise_tpl, *restore_tpl;
    status_t (EFIAPI *allocate_pages)(int how, int type, uint64_t pages, uint64_t* address);
    void* free_pages;
    status_t (EFIAPI *get_memory_map)(uint64_t* size, void* map, uint64_t* key, uint64_t* each, uint32_t* version);
    void *allocate_pool, *free_pool, *events[6], *install[3];
    status_t (EFIAPI *handle_protocol)(void* handle, const guid_t* protocol, void** interface);
    void *more[9];
    status_t (EFIAPI *exit_boot_services)(void* image, uint64_t key);
    void* monotonic;
    status_t (EFIAPI *stall)(uint64_t microseconds);
    status_t (EFIAPI *set_watchdog)(uint64_t seconds, uint64_t code, uint64_t size, void* data);
    void *more2[7];
    status_t (EFIAPI *locate_protocol)(const guid_t* protocol, void* key, void** interface);
} boot_services_t;

typedef struct {
    uint8_t header[24];
    void* vendor;
    uint64_t revision;
    void *in_handle, *in, *out_handle;
    text_out_t* out;
    void *err_handle, *err, *runtime;
    boot_services_t* boot;
    uint64_t ntables;
    struct { guid_t id; void* table; } *tables;
} system_table_t;

typedef struct { uint32_t revision, pad; void *parent, *system, *device; } loaded_image_t;
typedef struct { uint32_t id; uint8_t removable, present, partition, read_only, caching, pad[3]; uint32_t block_size; } media_t;
typedef struct block_io {
    uint64_t revision;
    media_t* media;
    void* reset;
    status_t (EFIAPI *read)(struct block_io*, uint32_t media, uint64_t lba, uint64_t size, void* buffer);
} block_io_t;

typedef struct { uint32_t version, width, height, format, masks[4], line; } mode_info_t;
typedef struct { uint32_t max, mode; mode_info_t* info; uint64_t info_size, fb, fb_size; } gop_mode_t;
typedef struct { void *query, *set, *blt; gop_mode_t* mode; } gop_t;

static const guid_t LOADED_IMAGE = { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
static const guid_t BLOCK_IO = { 0x964E5B21, 0x6459, 0x11D2, { 0x8E, 0x39, 0, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
static const guid_t GOP = { 0x9042A9DE, 0x23DC, 0x4A38, { 0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A } };
static const guid_t ACPI2 = { 0x8868E871, 0xE4F1, 0x11D3, { 0xBC, 0x22, 0, 0x80, 0xC7, 0x3C, 0x88, 0x81 } };

#define KERNEL_AT     0x100000ull
#define KERNEL_BYTES  (BOOT_KERNEL_MAX_SECTORS * 512ull)
#define E820_AT       0x6000ull
#define E820_MAX      128

typedef struct { uint64_t base, length; uint32_t type, extended; } e820_t;

static uint8_t map[32768] __attribute__((aligned(16)));

static void fail(system_table_t* st, const uint16_t* why) {
    st->out->write(st->out, u"\r\nAO OS cannot start: ");
    st->out->write(st->out, why);
    st->out->write(st->out, u"\r\n");
    st->boot->stall(15 * 1000000);
}

/* As the BIOS numbers them: 1 usable, 2 reserved, 3 ACPI tables, 4 ACPI's own. The firmware's memory is free once it is left. */
static uint32_t e820_type(uint32_t type) {
    return (type >= 1 && type <= 4) || type == 7 ? 1 : type == 9 ? 3 : type == 10 ? 4 : 2;
}

/* Whether the kernel can have all of this: the firmware may keep some of it for itself. */
static int is_free(uint64_t size, uint64_t each, uint64_t from, uint64_t to) {
    while (from < to) {
        uint64_t next = from;
        for (uint64_t at = 0; at < size; at += each) {
            const memory_t* m = (const memory_t*)(map + at);
            uint64_t end = m->start + m->pages * 4096;
            if (m->start <= from && from < end && e820_type(m->type) == 1) next = end;
        }
        if (next == from) return 0;
        from = next;
    }
    return 1;
}

static void put_memory_map(uint64_t size, uint64_t each) {
    e820_t* out = (e820_t*)(E820_AT + 4);
    uint32_t n = 0;
    for (uint64_t at = 0; at < size; at += each) {
        const memory_t* m = (const memory_t*)(map + at);
        uint32_t type = e820_type(m->type);
        if (n && out[n - 1].type == type && out[n - 1].base + out[n - 1].length == m->start) {
            out[n - 1].length += m->pages * 4096;
        } else if (n < E820_MAX) {
            out[n++] = (e820_t){ m->start, m->pages * 4096, type, 0 };
        }
    }
    *(volatile uint16_t*)E820_AT = (uint16_t)n;
}

/* The same tables as stage2/modes.asm: 2 GiB as they are, and the GiB of the framebuffer if it is above. */
static void put_page_tables(uint64_t fb) {
    volatile uint64_t* t = (volatile uint64_t*)0x1000;
    for (int i = 0; i < 5 * 512; i++) t[i] = 0;
    t[0] = 0x2003;
    t[512] = 0x3003;
    t[513] = 0x4003;
    for (uint64_t i = 0; i < 1024; i++) t[1024 + i] = i << 21 | 0x83;
    if (fb < 0x80000000ull) return;
    t[512 + (fb >> 30)] = 0x5003;
    for (uint64_t i = 0; i < 512; i++) t[2048 + i] = ((fb >> 30 << 30) + (i << 21)) | 0x1083;     /* PAT entry 4: the kernel sets it */
}

EFIAPI status_t efi_main(void* image, system_table_t* st) {
    boot_services_t* bs = st->boot;
    loaded_image_t* self;
    block_io_t* disk;
    gop_t* gop;
    uint64_t kernel = 0x7FFFFFFF;                       /* below 2 GiB: the last jump, after it, must be in the new page tables */

    bs->set_watchdog(0, 0, 0, 0);
    st->out->write(st->out, u"AO OS is starting...\r\n");

    if (bs->handle_protocol(image, &LOADED_IMAGE, (void**)&self) || bs->handle_protocol(self->device, &BLOCK_IO, (void**)&disk) ||
        disk->media->block_size != 512) { fail(st, u"its disk cannot be read"); return 1; }
    if (bs->allocate_pages(1, 1, KERNEL_BYTES / 4096 + 1, &kernel)) { fail(st, u"there is not enough memory"); return 1; }
    if (disk->read(disk, disk->media->id, BOOT_KERNEL_LBA, KERNEL_BYTES, (void*)kernel)) { fail(st, u"the kernel cannot be read"); return 1; }
    if (*(uint8_t*)kernel != 0xFC) { fail(st, u"there is no kernel in front of this volume"); return 1; }     /* boot.asm: cld */

    if (bs->locate_protocol(&GOP, 0, (void**)&gop) || gop->mode->info->format != 1 || gop->mode->fb + gop->mode->fb_size > 1ull << 32) {
        fail(st, u"the screen has no framebuffer AO OS can use"); return 1;
    }
    uint64_t fb = gop->mode->fb;
    mode_info_t info = *gop->mode->info;
    uint64_t acpi = 0;
    for (uint64_t i = 0; i < st->ntables; i++) {
        const uint64_t *a = (const uint64_t*)&st->tables[i].id, *b = (const uint64_t*)&ACPI2;
        if (a[0] == b[0] && a[1] == b[1]) acpi = (uint64_t)st->tables[i].table;
    }

    uint64_t size, key, each;
    uint32_t version;
    for (int tries = 0; ; tries++) {                    /* the map may change while it is read */
        size = sizeof map;
        if (tries == 8 || bs->get_memory_map(&size, map, &key, &each, &version)) { fail(st, u"the memory map is too long"); return 1; }
        if (!is_free(size, each, 0x1000, 0x8000) || !is_free(size, each, 0x70000, 0x71000) ||
            !is_free(size, each, KERNEL_AT, KERNEL_AT + KERNEL_BYTES) || !is_free(size, each, BOOT_BSS_START, BOOT_BSS_END)) {
            fail(st, u"the firmware keeps memory that AO OS needs"); return 1;
        }
        if (bs->exit_boot_services(image, key) == 0) break;
    }

    /* From here on there is no firmware, and no way to say that something is wrong. */
    asm volatile("cli");
    put_memory_map(size, each);
    *(volatile uint8_t*)0x7000 = 0;
    *(volatile uint64_t*)(uintptr_t)BOOT_ACPI = acpi;
    volatile boot_video_t* v = (volatile boot_video_t*)(uintptr_t)BOOT_VIDEO;
    v->fb_addr = (uint32_t)fb;
    v->pitch = (uint16_t)(info.line * 4);
    v->width = (uint16_t)info.width;
    v->height = (uint16_t)info.height;
    v->bpp = 32;
    v->graphics = 1;
    uint8_t* to = (uint8_t*)(uintptr_t)BOOT_FONT;
    for (unsigned i = 0; i < sizeof font; i++) to[i] = font[i];
    put_page_tables(fb);
    static const uint8_t jump[] = { 0x0F, 0x22, 0xD8, 0xFF, 0xE2 };         /* mov cr3, rax; jmp rdx */
    uint8_t* last = (uint8_t*)(kernel + KERNEL_BYTES);
    for (unsigned i = 0; i < sizeof jump; i++) last[i] = jump[i];
    uint64_t cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    asm volatile("mov %0, %%cr0" :: "r"(cr0 & ~0x10000ull));                /* no write protection in ring 0, as after a BIOS */
    asm volatile("cld; rep movsb; jmp *%%rbx"
                 :: "S"(kernel), "D"(KERNEL_AT), "c"(KERNEL_BYTES), "a"(0x1000ull), "d"(KERNEL_AT), "b"(last));
    __builtin_unreachable();
}
