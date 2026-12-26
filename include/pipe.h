#ifndef PIPE_H
#define PIPE_H

#include <stdint.h>

#define MAX_PIPES     128
#define PIPE_BUF_SIZE 4096

/* Creates a pipe, with one user of each end. Returns its index (0..MAX_PIPES-1), or -1 if none free. */
int pipe_create(void);

/* Blocks while the pipe is full and the read end is still open. Returns
 * the number of bytes written (always `len` once it returns, short of a
 * closed read end), or -1 immediately if the read end is already closed
 * (broken pipe) - never blocks forever waiting for a reader that's gone. */
int pipe_write(int idx, const void* data, uint32_t len);

/* Blocks while the pipe is empty and the write end is still open. Returns
 * as soon as at least one byte is available (up to maxlen, may be a short
 * read), or 0 once the pipe is empty AND the write end has been closed
 * (EOF). -1: the program is to end. */
int pipe_read(int idx, void* data, uint32_t maxlen);

/* One more or one less user of an end. An end is closed with its last user, the pipe is free with both. */
void pipe_share_read_end(int idx);
void pipe_share_write_end(int idx);
void pipe_close_read_end(int idx);
void pipe_close_write_end(int idx);

#endif
