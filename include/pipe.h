#ifndef PIPE_H
#define PIPE_H

#include <stdint.h>

#define MAX_PIPES     4
#define PIPE_BUF_SIZE 1024

/* Creates a pipe. Returns its index (0..MAX_PIPES-1), or -1 if none free. */
int pipe_create(void);

/* Blocks while the pipe is full and the read end is still open. Returns
 * the number of bytes written (always `len` once it returns, short of a
 * closed read end), or -1 immediately if the read end is already closed
 * (broken pipe) - never blocks forever waiting for a reader that's gone. */
int pipe_write(int idx, const void* data, uint32_t len);

/* Blocks while the pipe is empty and the write end is still open. Returns
 * as soon as at least one byte is available (up to maxlen, may be a short
 * read), or 0 once the pipe is empty AND the write end has been closed
 * (EOF). */
int pipe_read(int idx, void* data, uint32_t maxlen);

/* Closes one end of the pipe. Once both ends are closed the slot is freed
 * for reuse. Safe to call more than once on the same end. */
void pipe_close_read_end(int idx);
void pipe_close_write_end(int idx);

#endif
