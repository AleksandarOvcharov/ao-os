/* Which system calls need a right (aob.h). What is not here is for everyone: the screen, the keys, memory,
 * the clock, and what the program already has open. */
#include "syscall_internal.h"
#include "aob.h"

static uint32_t needed(uint64_t num, uint64_t arg1, uint64_t arg2) {
    switch (num) {
        case SYS_OPEN: return (uint32_t)arg2 == AO_O_READ ? AOB_READ : AOB_WRITE;
        case SYS_MMAP: return arg1 ? AOB_READ : 0;
        case SYS_READDIR: case SYS_READNAMES: case SYS_CHDIR: return AOB_READ;
        case SYS_WRITE_FILE: case SYS_MKDIR: case SYS_RMDIR: case SYS_UNLINK: case SYS_RENAME: return AOB_WRITE;
        case SYS_SPAWN: case SYS_SPAWN_WITH: case SYS_SHARED: case SYS_END_PROCESS: return AOB_START;
        case SYS_RESOLVE: case SYS_CONNECT: case SYS_LISTEN: case SYS_UDPOPEN: case SYS_TLSCONNECT:
        case SYS_LOOKUP: case SYS_CONNECTHOST: case SYS_CONNECTSTART: return AOB_NET;
        case SYS_INSTALL: return AOB_DISK;
        default: return 0;
    }
}

int syscall_allowed(uint64_t num, uint64_t arg1, uint64_t arg2) {
    return !(needed(num, arg1, arg2) & ~process_get_current()->may);
}
