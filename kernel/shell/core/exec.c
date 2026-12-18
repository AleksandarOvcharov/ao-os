/* Running programs named on the command line: .aob files. */
#include "shell_internal.h"
#include "aob.h"
#include "fs.h"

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

static int has_suffix(const char* s, size_t len, const char* suffix) {
    return len > 4 && strncmp(s + len - 4, suffix, 4) == 0;
}

/* 1 if the first word of cmdline names a program (which was then run). */
int shell_run_program(const char* cmdline, size_t name_len, int background) {
    char name[256];
    if (!has_suffix(cmdline, name_len, ".aob")) return 0;
    if (name_len >= sizeof(name)) return 0;
    memcpy(name, cmdline, name_len);
    name[name_len] = '\0';
    report_spawn(name, aob_spawn(name, cmdline, background, -1, -1), background);
    return 1;
}
