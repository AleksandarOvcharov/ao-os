/* SYS_THREAD_* and SYS_*_WORD: a program's threads. */
#include "syscall_internal.h"
#include "thread.h"

int sys_thread_join(int tid, uint64_t code_addr) {
    int code;
    if (tid <= 0 || (code_addr && !user_out_ok(code_addr, sizeof code))) return -1;
    int r = thread_join((uint64_t)tid, &code);
    return r == 0 && code_addr ? copy_to_user(code_addr, &code, sizeof code) : r;
}
