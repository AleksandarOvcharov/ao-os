/* Loading and starting .aob programs */
#include "aob.h"
#include "fs.h"
#include "klog.h"
#include "string.h"
#include "utf8.h"
#include "process.h"
#include "vmm.h"
#include "gfx.h"
#include "mouse.h"
#include "vga.h"
#include "aode.h"

#define AO_API_MAGIC 0x414F4150   /* the info page at USER_API_BASE, as ao.h expects */
#define CHUNK 1024                /* read a piece at a time: the image may be megabytes */

/* The words of version 3 that hold an address, in order. */
static int relocate(process_t* proc, const char* filename, const aob_header_t* h, uint64_t base) {
    uint32_t at[CHUNK / 4];
    int64_t last = -8;
    for (uint32_t done = 0; done < h->reloc_count; ) {
        uint32_t n = h->reloc_count - done < CHUNK / 4 ? h->reloc_count - done : CHUNK / 4;
        if (fs_read_at(filename, sizeof *h + h->code_size + done * 4, (char*)at, n * 4) != (int)(n * 4)) return -1;
        for (uint32_t i = 0; i < n; i++) {
            if (at[i] % 8 || at[i] <= last || (uint64_t)at[i] + 8 > h->code_size) return -1;
            last = at[i];
            *(uint64_t*)(uintptr_t)vmm_get_physical_in(proc->cr3, base + at[i]) += base;      /* aligned: in one page */
        }
        done += n;
    }
    return 0;
}

static int fail(const char* why) {
    klog_error(why);
    return -1;
}

int aob_find(const char* name, char* path) {
    size_t n = strlen(name);
    const char* end = n > 4 ? name + n - 4 : "";
    int whole = end[0] == '.' && (end[1] | 32) == 'a' && (end[2] | 32) == 'o' && (end[3] | 32) == 'b', folder = 0;
    for (size_t i = 0; i < n; i++) folder |= name[i] == '/';
    if (n == 0 || n + sizeof FS_BIN + 4 > FS_MAX_FILENAME) return -1;
    for (int in_bin = 0; in_bin <= !folder; in_bin++) {
        strcpy(path, in_bin ? FS_BIN : "");
        strcat(path, name);
        if (!whole) strcat(path, ".aob");
        if (fs_read_at(path, 0, 0, 0) == 0) return 0;
    }
    return -1;
}

int aob_start(const char* name, const char* cmdline, const handle_t* stdio) {
    char filename[FS_MAX_FILENAME];
    if (!name || aob_find(name, filename) != 0) return fail("No such program");

    aob_header_t h;
    if (fs_read_at(filename, 0, (char*)&h, sizeof h) != (int)sizeof h) return fail("Cannot read AOB file");
    const char* wrong = aob_check(&h);
    if (wrong) return fail(wrong);
    if (h.version == 1) h.text_size = 0;

    char pname[32];
    memcpy(pname, h.name[0] ? h.name : filename, sizeof pname - 1);
    pname[sizeof pname - 1] = '\0';
    size_t plen = strlen(pname);
    pname[plen - (size_t)utf8_unfinished(pname, (int)plen)] = '\0';

    uint64_t base = h.version == 3 ? process_code_address() : USER_CODE_BASE;
    process_t* proc = process_create(pname, base + h.entry_point, 1);
    if (!proc) return -1;
    const process_t* starter = process_get_current();
    proc->may = (h.version == 3 ? h.needs : AOB_ALL) & (starter->is_user ? starter->may : AOB_ALL);
    proc->image_start = base;
    proc->image_end = base + (uint64_t)h.code_size + h.bss_size;
    for (int i = 0; stdio && i < HANDLES_STD; i++) proc->handles[i] = handle_share(stdio[i]);

    /* Text: user, read-only. The rest: writable and, where the CPU can, not executable. */
    uint64_t data_flags = PTE_WRITABLE | ((h.text_size && vmm_nx_supported()) ? PTE_NX : 0);
    uint64_t end = base + (h.code_size > h.text_size ? ((uint64_t)h.code_size + 4095) / 4096 * 4096 : h.text_size);
    proc->areas[AREA_BSS] = (area_t){ .start = end, .end = proc->image_end, .flags = data_flags };      /* the rest, all zero */
    for (uint64_t va = base; va < end; va += 4096) {
        uint64_t flags = va < base + h.text_size ? 0 : data_flags;
        if (process_map_user_page(proc, va, flags) != 0) { process_discard(proc); return fail("Out of memory for AOB"); }
    }

    char buf[CHUNK];
    for (uint32_t done = 0; done < h.code_size; ) {
        uint32_t want = h.code_size - done < CHUNK ? h.code_size - done : CHUNK;
        if (fs_read_at(filename, sizeof h + done, buf, want) != (int)want ||
            process_write_user(proc, base + done, buf, want) != 0) {
            process_discard(proc);
            return fail("AOB file is shorter than its header says");
        }
        done += want;
    }
    if (h.version == 3 && relocate(proc, filename, &h, base) != 0) {
        process_discard(proc);
        return fail("Invalid addresses in AOB file");
    }

    uint64_t api[8] = { AO_API_MAGIC };
    process_write_user(proc, USER_API_BASE, api, sizeof api);
    process_setup_user_args(proc, cmdline ? cmdline : name);

    /* What it needs to start is mapped and written: let it run. */
    uint64_t pid = proc->pid;                   /* another thread may wait for it, and then the slot is gone */
    process_activate(pid);
    return (int)pid;
}

int aob_spawn(const char* filename, const char* cmdline, int background, const handle_t* stdio) {
    int pid = aob_start(filename, cmdline, stdio);
    if (pid < 0) return -1;

    if (background) {
        process_detach((uint64_t)pid);
        return pid;
    }

    /* Only the foreground process reads the keyboard (process_set_foreground()). */
    if (!aode_active()) mouse_flush();
    process_set_foreground((uint64_t)pid);
    process_wait((uint64_t)pid);
    process_set_foreground(0);
    if (gfx_take_dirty() || aode_active()) terminal_repaint();     /* it drew over the terminal; which one is not known */
    return 0;
}
