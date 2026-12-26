#ifndef KMUTEX_H
#define KMUTEX_H

/* A lock inside the kernel for work that may sleep: whoever finds it taken sleeps until it is free
 * (kernel/sync/mutex.c). Not for interrupt handlers, and not twice by the same thread.
 * Order when several are needed: an open file's (kernel/handle/file.c), a program's memory, then the filesystem's (fs.h). */

struct process;
typedef struct { struct process* volatile owner; volatile int waiting; } kmutex_t;

void kmutex_lock(kmutex_t* m);
void kmutex_unlock(kmutex_t* m);

#endif
