#ifndef ELF_H
#define ELF_H

#include <stdint.h>

#define ELF_MAGIC 0x464C457F

typedef struct {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t phoff;
    uint64_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} __attribute__((packed)) elf64_header_t;

typedef struct {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t vaddr;
    uint64_t paddr;
    uint64_t filesz;
    uint64_t memsz;
    uint64_t align;
} __attribute__((packed)) elf64_phdr_t;

int elf_execute(const char* filename, const char* cmdline);
/* stdin_pipe/stdout_pipe: -1 for normal keyboard/terminal, or a pipe index
 * from pipe_create() to redirect this process's I/O (see process_t in
 * process.h). elf_execute()/the 3-arg call site pass -1, -1. */
/* Loads and starts a program without waiting for it: its pid or -1. */
int elf_load(const char* filename, const char* cmdline, int stdin_pipe, int stdout_pipe);
int elf_spawn(const char* filename, const char* cmdline, int background, int stdin_pipe, int stdout_pipe);

#endif
