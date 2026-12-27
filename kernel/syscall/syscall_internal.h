#ifndef SYSCALL_INTERNAL_H
#define SYSCALL_INTERNAL_H

/* Private to kernel/syscall/. */

#include "syscall.h"
#include "process.h"
#include "string.h"
#include "usercopy.h"

/* rights.c */
int syscall_allowed(uint64_t num, uint64_t arg1, uint64_t arg2);

/* user.c - checks on pointers coming from ring 3 */
int user_buf_ok(uint64_t addr, uint64_t len);
int user_out_ok(uint64_t addr, uint64_t len);
long user_str_len(uint64_t addr);
#define PIECE_MAX 0x10000               /* four of TLS's largest records */
void* user_piece(uint32_t* size);
void* user_whole(uint64_t addr, uint32_t size);
void user_whole_free(void* whole, uint32_t size);
long user_str_copy(char* out, uint64_t addr, uint32_t size);

/* console.c */
int sys_readline(uint64_t addr, uint32_t maxlen);
int sys_sysinfo(uint64_t addr, uint32_t maxlen);

/* files.c */
int sys_open(uint64_t name_addr, uint32_t flags);
int sys_read(int fd, uint64_t addr, uint32_t len);
int sys_close(int fd);
int sys_fwrite(int fd, uint64_t addr, uint32_t len);
int sys_pipe(uint64_t out_addr);
int sys_seek(int fd, int64_t offset, int whence);

/* folders.c */
int sys_readdir(uint32_t index, uint64_t out_addr, uint32_t count, int whole_names);
int sys_write_file(uint64_t name_addr, uint64_t addr, uint32_t len);
int sys_mkdir(uint64_t name_addr);
int sys_chdir(uint64_t name_addr);
int sys_getcwd(uint64_t addr, uint32_t len);
int sys_rmdir(uint64_t name_addr);
int sys_unlink(uint64_t name_addr);
int sys_rename(uint64_t path_addr, uint64_t name_addr);
int sys_disk(uint64_t total_addr, uint64_t free_addr);

/* clock.c */
int sys_time(uint64_t out);

/* sound.c */
int sys_beep(int hz, int hundredths);
int sys_sound(uint64_t addr, uint32_t count);
int sys_volume(int volume);

/* gfx.c */
int sys_getkey(void);
int sys_gfx_info(uint64_t out);
int sys_gfx_fill(uint64_t xy, uint64_t wh, uint32_t rgb);
int sys_gfx_text(uint64_t xy, uint64_t text, uint64_t colors);
int sys_gfx_blit(uint64_t xy, uint64_t wh, uint64_t pixels);
int sys_mouse(uint64_t out);
int sys_put_cell(int row, int col, uint32_t cell);
int sys_window(uint64_t title, int w, int h);
int sys_clip_set(uint64_t text, uint32_t len);
int sys_clip_get(uint64_t out, uint32_t max);
int sys_window_title(uint64_t title);
int sys_window_size(void);
int sys_mouse_event(uint64_t out);

/* ../window/calls.c */
int sys_desktop(int what, uint64_t a, uint64_t b);

/* ../installer/calls.c */
int sys_install(int what, uint64_t a, uint64_t b);

/* memory.c */
int64_t sys_sbrk(int64_t delta);
int64_t sys_mmap(uint64_t name_addr, uint64_t size);
int64_t sys_shared(uint64_t name_addr, uint64_t size);
int sys_munmap(uint64_t addr);

/* process.c */
int sys_spawn(uint64_t cmd_addr, uint64_t handles_addr);
int sys_waitpid(int pid, uint64_t status_addr, int options);
int sys_kill(int pid, int sig);
int sys_processes(uint64_t out_addr, int max, uint64_t usage_addr);
int sys_end_process(int pid);

/* thread.c */
int sys_thread_join(int tid, uint64_t code_addr);

/* net/ - sockets */
int net_socket_use(int sock, int alone);
int sys_resolve(uint64_t name_addr, uint64_t ip_addr);
int sys_connect(uint32_t ip, uint32_t port);
int sys_lookup(uint64_t name_addr, uint64_t out_addr);
int sys_connecthost(uint64_t host_addr, uint32_t port);
int sys_sendtoaddr(int sock, uint64_t msg_addr);
int sys_recvfromaddr(int sock, uint64_t msg_addr);
int sys_listen(uint32_t port);
int sys_accept(int sock, uint32_t timeout_ticks);
int sys_send(int sock, uint64_t addr, uint32_t len);
int sys_recv(int sock, uint64_t addr, uint32_t len);
int sys_sockclose(int sock);
int sys_udpopen(uint32_t port);
int sys_sendto(int sock, uint64_t msg_addr);
int sys_recvfrom(int sock, uint64_t msg_addr);
int sys_tlsconnect(uint64_t host_addr, uint32_t port);
int sys_tlserror(uint64_t addr, uint32_t len);
int sys_connectstart(uint64_t ip_addr, uint32_t port);
int sys_sockoption(int sock, int option, uint32_t value);
int sys_poll(uint64_t list_addr, uint32_t n, uint32_t timeout_ticks);
void sys_net_exit(void);

#endif
