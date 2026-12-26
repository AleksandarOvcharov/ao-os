#ifndef HANDLE_H
#define HANDLE_H

/* Handles: the numbers by which a program calls its open files, pipes and its terminal (kernel/handle/).
 * Each program has a table of its own. Several handles, also of several programs, may stand for one open
 * file or one end of a pipe; it is closed with the last of them. */

#include <stdint.h>

#define HANDLES      16         /* for one program */
#define HANDLES_STD  3          /* 0 input, 1 output, 2 errors: filled when a program starts */

struct process;

enum { HANDLE_FREE, HANDLE_TERMINAL, HANDLE_FILE, HANDLE_PIPE_READ, HANDLE_PIPE_WRITE };
typedef struct {
    int16_t kind;
    int16_t at;                 /* which file (file.c) or pipe (pipe.h) */
} handle_t;

/* table.c. Whoever has a handle_t from share or use must drop it again. */
handle_t handle_share(handle_t h);                      /* one more user of the same thing */
void handle_drop(handle_t h);
handle_t handle_use(struct process* p, int n);          /* p's handle n, shared: another thread may close it meanwhile */
int handle_new(struct process* p, handle_t h);          /* takes h over. Its number, or -1: then h is dropped */
int handle_close(struct process* p, int n);
void handle_close_all(struct process* p);

/* stream.c: what works the same for a file, a pipe and the terminal. data is memory of the kernel. */
void handle_hold(handle_t h);                           /* a file: around the next two, so that what is read or written is in one piece */
void handle_release(handle_t h);
int handle_get(struct process* p, handle_t h, char* data, uint32_t len);
int handle_put(handle_t h, const char* data, uint32_t len);
int handle_read(struct process* p, int n, char* data, uint32_t len);
int handle_write(struct process* p, int n, const char* data, uint32_t len);
int handle_read_byte(struct process* p);                /* of the standard input: it, or -1 at its end */

/* file.c */
handle_t file_open(const char* name, const char* dir, uint32_t flags);      /* HANDLE_FREE if it cannot be */
void file_hold(int at);                                 /* the next three are for whoever has it: threads and children may share the position */
void file_release(int at);
int file_read(int at, char* data, uint32_t len);
int file_write(int at, const char* data, uint32_t len);
int file_seek(int at, int64_t offset, int whence);
void file_share(int at);
void file_drop(int at);

#endif
