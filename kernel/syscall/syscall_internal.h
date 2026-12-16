#ifndef SYSCALL_INTERNAL_H
#define SYSCALL_INTERNAL_H

/* Private to kernel/syscall/. */

#include "syscall.h"
#include "process.h"

/* user.c - checks on pointers coming from ring 3 */
int user_buf_ok(uint64_t addr, uint64_t len);
int user_out_ok(uint64_t addr, uint64_t len);
long user_str_len(uint64_t addr);

/* console.c */
int write_stdout(process_t* self, const char* data, uint32_t len);
int read_stdin_byte(process_t* self);
int sys_readline(uint64_t addr, uint32_t maxlen);
int sys_sysinfo(uint64_t addr, uint32_t maxlen);

/* files.c */
void fd_table_init(void);
int sys_open(uint64_t name_addr);
int sys_read(int fd, uint64_t addr, uint32_t len);
int sys_close(int fd);

#endif
