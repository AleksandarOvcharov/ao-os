#ifndef AOB_H
#define AOB_H

#include <stdint.h>
#include "handle.h"

/* AOB, the only executable format of AO OS: documentation/AOB.md. A program is written in C against
 * include/ao.h and turned into an .aob by tools/aobcompile.
 *
 * The file is this header, code_size bytes, then (version 3) reloc_count offsets of 4 bytes. The image is
 * code_size bytes from the file and bss_size zeros. Its first text_size bytes (whole pages: code and
 * read-only data) are not writable, the rest is not executable.
 * Version 3 runs at any address: each offset names an 8-byte word of the image that the address is added
 * to. Versions 1 and 2 are linked for USER_CODE_BASE; in version 1 all of the image is writable and
 * executable.
 * What a program needs (since 3) is all it may do, and so are the programs it starts; the others may do
 * everything. */

#define AOB_MAGIC 0x00424F41      /* "AOB\0" */
#define AOB_VERSION 3
#define AOB_FLAG_WINDOW 1         /* opens a window; without it the desktop runs the program in the terminal */

typedef struct {
    uint32_t magic;
    uint16_t version;         /* 1, 2 or 3 */
    uint16_t flags;           /* AOB_FLAG_WINDOW */
    uint32_t entry_point;     /* offset from the start of the image */
    uint32_t code_size;       /* bytes in the file after the header */
    uint32_t text_size;       /* since 2: read-only executable part, a multiple of 4096 */
    uint32_t bss_size;        /* zeroed bytes after the code */
    char name[32];            /* program name */
    uint32_t reloc_count;     /* since 3: words to add the address to */
    uint32_t needs;           /* since 3: AOB_READ and so on */
    uint32_t reserved[2];     /* 0 */
} __attribute__((packed)) aob_header_t;

/* needs, the same as AO_READ and so on in ao.h */
#define AOB_READ  1               /* open files, look into folders */
#define AOB_WRITE 2               /* make, change and delete files and folders */
#define AOB_START 4               /* start programs */
#define AOB_NET   8               /* the network */
#define AOB_DISK  16              /* install AO OS on a disk */
#define AOB_ALL   31

#define AOB_MAX_FIXED 0x600000    /* code and variables of versions 1 and 2, from USER_CODE_BASE to USER_CODE_END */
#define AOB_MAX_IMAGE 0x4000000   /* of version 3: 64 MiB */

/* 0, or what is wrong with a header. */
const char* aob_check(const aob_header_t* h);

/* The file that a program's name stands for: "paint" or "paint.aob", here or else in /bin. A name with a
 * folder is looked for only there. path has room for FS_MAX_FILENAME. 0, or -1 if there is none. */
int aob_find(const char* name, char* path);

/* Starts filename, found as above ("cmdline" is its argv) as a new process. stdio is what it
 * has as handles 0, 1 and 2, shared with the caller; 0: the terminal. Returns the pid, or -1. */
int aob_start(const char* name, const char* cmdline, const handle_t* stdio);

/* aob_start(), then waits for it unless background. Returns the pid of a
 * background program, 0 when a foreground one has ended, -1 if it did not start. */
int aob_spawn(const char* filename, const char* cmdline, int background, const handle_t* stdio);

#endif
