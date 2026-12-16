/* Running programs named on the command line: .aob, .elf and raw .bin. */
#include "shell_internal.h"
#include "aob.h"
#include "elf.h"
#include "fs.h"

/* Raw binaries run in the kernel with argc/argv at a fixed address:
 * [uint64_t argc][uint64_t argv[0..15]][strings...] */
#define ARGV_BASE 0x00091000
#define ARGV_MAX  16
#define BIN_BASE  0x00200000
#define BIN_MAX   16384

static void setup_args(const char* full_cmd) {
    volatile uint64_t* base = (volatile uint64_t*)ARGV_BASE;
    char* strbuf = (char*)(ARGV_BASE + 8 + ARGV_MAX * 8);
    int pos = 0, argc = 0;
    const char* p = full_cmd;
    while (*p && argc < ARGV_MAX) {
        while (*p == ' ') p++;
        if (!*p) break;
        base[1 + argc] = (uint64_t)(uintptr_t)(strbuf + pos);
        while (*p && *p != ' ') strbuf[pos++] = *p++;
        strbuf[pos++] = '\0';
        argc++;
    }
    base[0] = (uint64_t)argc;
}

static void report_started(int pid) {
    char digits[12], text[12];
    int n = 0, i = 0;
    while (pid > 0) { digits[n++] = (char)('0' + pid % 10); pid /= 10; }
    while (n > 0) text[i++] = digits[--n];
    text[i] = '\0';
    terminal_writestring("[bg] started pid ");
    terminal_writestring(text);
    terminal_writestring("\n");
}

/* A spawn can fail even after a successful load (no free process slot). */
static void report_spawn(const char* name, int result, int background) {
    if (background && result > 0) report_started(result);
    else if (result != 0) shell_error("Error: Failed to load or execute ", name);
}

static void run_bin(const char* name, const char* cmdline) {
    static char buffer[BIN_MAX];
    uint32_t size;
    if (fs_read(name, buffer, &size, sizeof(buffer)) != 0) {
        shell_error("Error: Failed to load ", name);
        return;
    }
    if (size == 0 || size > BIN_MAX) {
        shell_error("Error: Binary size invalid (0 or >16KB)", 0);
        return;
    }
    /* Linked for 0x200000, so string literals resolve. */
    memcpy((char*)BIN_BASE, buffer, size);
    setup_args(cmdline);
    ((void (*)(void))BIN_BASE)();
}

static int has_suffix(const char* s, size_t len, const char* suffix) {
    return len > 4 && strncmp(s + len - 4, suffix, 4) == 0;
}

/* 1 if the first word of cmdline names a program (which was then run). */
int shell_run_program(const char* cmdline, size_t name_len, int background) {
    char name[256];
    int aob = has_suffix(cmdline, name_len, ".aob");
    int elf = has_suffix(cmdline, name_len, ".elf");
    if (!aob && !elf && !has_suffix(cmdline, name_len, ".bin")) return 0;
    if (name_len >= sizeof(name)) return 0;
    memcpy(name, cmdline, name_len);
    name[name_len] = '\0';

    if (aob) {
        aob_context_t ctx;
        if (aob_load(name, &ctx) != 0) {
            shell_error("Error: Failed to load or execute ", name);
            return 1;
        }
        report_spawn(name, aob_spawn(&ctx, cmdline, background, -1, -1), background);
        aob_unload(&ctx);
    } else if (elf) {
        report_spawn(name, elf_spawn(name, cmdline, background, -1, -1), background);
    } else {
        run_bin(name, cmdline);
    }
    return 1;
}
