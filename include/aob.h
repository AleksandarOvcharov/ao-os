#ifndef AOB_H
#define AOB_H

#include <stdint.h>

/* AOB, the only executable format of AO OS. A program is written in C
 * against include/ao.h and turned into an .aob by tools/aobcompile.
 *
 * The file is this header followed by code_size bytes, loaded at
 * USER_CODE_BASE (0x200000), then bss_size zeroed bytes. Version 2 splits
 * the image: the first text_size bytes (page aligned: code and read-only
 * data; it may run past code_size into the last page) are not writable, the
 * rest (data, bss) is not executable. Version 1
 * files have no split and the whole image is writable and executable. */

#define AOB_MAGIC 0x00424F41      /* "AOB\0" */
#define AOB_VERSION 2
#define AOB_FLAG_WINDOW 1         /* opens a window; without it the desktop runs the program in the terminal */

typedef struct {
    uint32_t magic;
    uint16_t version;         /* 1 or 2 */
    uint16_t flags;           /* AOB_FLAG_WINDOW */
    uint32_t entry_point;     /* offset from the start of the code */
    uint32_t code_size;       /* bytes in the file after the header */
    uint32_t text_size;       /* v2: read-only executable part, a multiple of 4096 */
    uint32_t bss_size;        /* zeroed bytes after the code */
    char name[32];            /* program name */
    uint32_t reserved[4];
} __attribute__((packed)) aob_header_t;

#define AOB_MAX_IMAGE 0x600000    /* code and variables, from USER_CODE_BASE to USER_CODE_END */

/* 0, or what is wrong with a header. */
const char* aob_check(const aob_header_t* h);

/* The file that a program's name stands for: "paint" or "paint.aob", here or else in /bin. A name with a
 * folder is looked for only there. path has room for FS_MAX_FILENAME. 0, or -1 if there is none. */
int aob_find(const char* name, char* path);

/* Starts filename, found as above ("cmdline" is its argv) as a new process. stdin_pipe and
 * stdout_pipe are -1 for the keyboard and terminal, or a pipe from
 * pipe_create(). Returns the pid, or -1. */
int aob_start(const char* name, const char* cmdline, int stdin_pipe, int stdout_pipe);

/* aob_start(), then waits for it unless background. Returns the pid of a
 * background program, 0 when a foreground one has ended, -1 if it did not start. */
int aob_spawn(const char* filename, const char* cmdline, int background, int stdin_pipe, int stdout_pipe);

#endif
