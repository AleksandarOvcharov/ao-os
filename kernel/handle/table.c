/* The handles of a program. What they stand for counts its users: file.c and kernel/ipc/pipe.c. */
#include "handle.h"
#include "pipe.h"
#include "process.h"

handle_t handle_share(handle_t h) {
    if (h.kind == HANDLE_FILE) file_share(h.at);
    if (h.kind == HANDLE_PIPE_READ) pipe_share_read_end(h.at);
    if (h.kind == HANDLE_PIPE_WRITE) pipe_share_write_end(h.at);
    return h;
}

void handle_drop(handle_t h) {
    if (h.kind == HANDLE_FILE) file_drop(h.at);
    if (h.kind == HANDLE_PIPE_READ) pipe_close_read_end(h.at);
    if (h.kind == HANDLE_PIPE_WRITE) pipe_close_write_end(h.at);
}

handle_t handle_use(process_t* p, int n) {
    handle_t h = { HANDLE_FREE, 0 };
    uint64_t flags = spin_lock(&p->handles_lock);
    if (n >= 0 && n < HANDLES) h = handle_share(p->handles[n]);
    spin_unlock(&p->handles_lock, flags);
    return h;
}

int handle_new(process_t* p, handle_t h) {
    uint64_t flags = spin_lock(&p->handles_lock);
    int n = HANDLES_STD;
    while (n < HANDLES && p->handles[n].kind != HANDLE_FREE) n++;
    if (n < HANDLES) p->handles[n] = h;
    spin_unlock(&p->handles_lock, flags);
    if (n < HANDLES) return n;
    handle_drop(h);
    return -1;
}

int handle_close(process_t* p, int n) {
    if (n < 0 || n >= HANDLES) return -1;
    uint64_t flags = spin_lock(&p->handles_lock);
    handle_t h = p->handles[n];
    p->handles[n].kind = HANDLE_FREE;
    spin_unlock(&p->handles_lock, flags);
    handle_drop(h);
    return h.kind == HANDLE_FREE ? -1 : 0;
}

void handle_close_all(process_t* p) { for (int n = 0; n < HANDLES; n++) handle_close(p, n); }
