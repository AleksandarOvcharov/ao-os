/* Loading and starting .aob programs */
#include "aob.h"
#include "fs.h"
#include "klog.h"
#include "string.h"
#include "process.h"
#include "vmm.h"
#include "gfx.h"
#include "mouse.h"
#include "vga.h"
#include "aode.h"

#define AO_API_MAGIC 0x414F4150   /* the info page at USER_API_BASE, as ao.h expects */
#define CHUNK 1024                /* read a piece at a time: the image may be megabytes */

static void discard(uint64_t pid) {
    process_terminate(pid);
    process_waitpid(pid, 0, 1);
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

int aob_start(const char* name, const char* cmdline, int stdin_pipe, int stdout_pipe) {
    char filename[FS_MAX_FILENAME];
    if (!name || aob_find(name, filename) != 0) return fail("No such program");

    aob_header_t h;
    if (fs_read_at(filename, 0, (char*)&h, sizeof h) != (int)sizeof h) return fail("Cannot read AOB file");
    if (h.magic != AOB_MAGIC) return fail("Not an AOB file");
    if (h.version != 1 && h.version != 2) return fail("Unsupported AOB version");
    if (h.version == 1) h.text_size = 0;

    /* The image must fit, and the entry point must lie in its code. */
    uint64_t room = USER_CODE_END - USER_CODE_BASE;
    if (h.code_size == 0 || h.code_size > room || h.bss_size > room - h.code_size)
        return fail("AOB image too big");
    if (h.entry_point >= h.code_size || (h.text_size & 4095) ||
        h.text_size > ((uint64_t)h.code_size + h.bss_size + 4095) / 4096 * 4096)
        return fail("Invalid AOB header");

    char pname[32];
    memcpy(pname, h.name[0] ? h.name : filename, sizeof pname - 1);
    pname[sizeof pname - 1] = '\0';

    process_t* proc = process_create(pname, USER_CODE_BASE + h.entry_point, 1);
    if (!proc) return -1;
    proc->stdin_pipe = stdin_pipe;
    proc->stdout_pipe = stdout_pipe;

    /* Text: user, read-only. The rest: writable and, where the CPU can, not executable. */
    uint64_t data_flags = PTE_WRITABLE | ((h.text_size && vmm_nx_supported()) ? PTE_NX : 0);
    uint64_t end = USER_CODE_BASE + (h.code_size > h.text_size ? ((uint64_t)h.code_size + 4095) / 4096 * 4096 : h.text_size);
    proc->areas[AREA_BSS] = (area_t){ .start = end, .end = USER_CODE_BASE + (uint64_t)h.code_size + h.bss_size, .flags = data_flags };      /* the rest, all zero */
    for (uint64_t va = USER_CODE_BASE; va < end; va += 4096) {
        uint64_t flags = va < USER_CODE_BASE + h.text_size ? 0 : data_flags;
        if (process_map_user_page(proc, va, flags) != 0) { discard(proc->pid); return fail("Out of memory for AOB"); }
    }

    char buf[CHUNK];
    for (uint32_t done = 0; done < h.code_size; ) {
        uint32_t want = h.code_size - done < CHUNK ? h.code_size - done : CHUNK;
        if (fs_read_at(filename, sizeof h + done, buf, want) != (int)want ||
            process_write_user(proc, USER_CODE_BASE + done, buf, want) != 0) {
            discard(proc->pid);
            return fail("AOB file is shorter than its header says");
        }
        done += want;
    }

    uint64_t api[8] = { AO_API_MAGIC };
    process_write_user(proc, USER_API_BASE, api, sizeof api);
    process_setup_user_args(proc, cmdline ? cmdline : name);

    /* What it needs to start is mapped and written: let it run. */
    process_activate(proc->pid);
    return (int)proc->pid;
}

int aob_spawn(const char* filename, const char* cmdline, int background, int stdin_pipe, int stdout_pipe) {
    int pid = aob_start(filename, cmdline, stdin_pipe, stdout_pipe);
    if (pid < 0) return -1;

    if (background) {
        process_detach((uint64_t)pid);
        return pid;
    }

    /* Only the foreground process reads the keyboard (process_set_foreground()).
     * One reading a pipe has no need to claim it. */
    if (stdin_pipe < 0) { if (!aode_active()) mouse_flush(); process_set_foreground((uint64_t)pid); }
    process_wait((uint64_t)pid);
    if (stdin_pipe < 0) process_set_foreground(0);
    if (gfx_take_dirty() || aode_active()) terminal_repaint();     /* it drew over the terminal; which one is not known */
    return 0;
}
