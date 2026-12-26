#ifndef PROCESS_H
#define PROCESS_H

#include <stdint.h>
#include "handle.h"
#include "kmutex.h"
#include "spinlock.h"

/* Programs and their threads together. Each slot costs one process_t (some 6 KiB, most of it file
 * names), 1.6 MiB in all, and one in use a kernel stack (16 KiB, enough for a TLS handshake).
 * shortcut: a fixed table; let it grow when 256 are not enough, or 1.6 MiB too much. */
#define MAX_PROCESSES 256
#define THREADS_EACH 8                /* of a program, besides its first */
#define PROCESS_KERNEL_STACK_SIZE 16384
#define PROCESS_SPARE_PAGES 256      /* programs leave this much for the kernel: 1 MiB */

/* GDT segment selectors */
#define SEL_KERNEL_CS  0x08
#define SEL_KERNEL_DS  0x10
#define SEL_USER_DS    0x2B   /* 0x28 | RPL 3 */
#define SEL_USER_CS    0x33   /* 0x30 | RPL 3 */

/* User memory layout. Programs that are linked for one address (aob.h): */
#define USER_CODE_BASE  0x00200000
#define USER_CODE_END   0x00800000   /* with its variables; the stack and the heap are elsewhere (areas.c) */
#define USER_API_BASE   0x00090000
#define USER_ARGV_BASE  0x00091000

/* What a program may touch besides its code: a page gets memory at the first touch. */
enum { AREA_BSS, AREA_STACK, AREA_HEAP, AREA_MAPS, AREA_STACKS = AREA_MAPS + 8, AREAS = AREA_STACKS + THREADS_EACH };
typedef struct {
    uint64_t start, end;        /* end 0: not there */
    uint64_t flags;
    char file[256];             /* what a mapping shows, from the root; empty: zeros */
    int shared;                 /* memory of several programs (shared.h), its number + 1 */
} area_t;

typedef enum {
    PROC_UNUSED = 0,
    PROC_LOADING,  /* process_create() returned it, but the caller hasn't
                    * finished mapping/writing its code, API, and argv pages
                    * yet - not schedulable until process_activate(). */
    PROC_LEAVING,  /* somebody is emptying the slot: nobody else may look into it */
    PROC_READY,
    PROC_RUNNING,
    PROC_BLOCKED,
    PROC_SLEEPING,
    PROC_TERMINATED,
    PROC_FINISHED  /* the first thread of a program has ended, others go on */
} process_state_t;

/* CPU context saved on kernel stack during interrupt/context switch.
 * Layout must match the push order in interrupt.asm irq0_handler. */
typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    /* Pushed by CPU on interrupt */
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed)) cpu_context_t;

typedef struct process {
    /* What it does now. The lock is for these, up to kernel_rsp; it is always there, also when the slot is free. */
    spinlock_t lock;
    volatile process_state_t state;
    volatile int on_cpu;        /* a processor is on its stack: whatever its state, no other may take or release it */
    const void* volatile waits_for;     /* process_wait_on() */
    volatile uint64_t wake_tick;
    int poke;                   /* a signal came: it does not sleep before it has looked (signal_interrupted()) */
    int cpu;                    /* where it ran last */
    struct process* next;       /* in that processor's queue */
    int common;                 /* how often it has the common lock (smp.h) */

    uint64_t pid;                /* a thread has a number of its own */
    char name[32];

    uint64_t kernel_rsp;        /* Saved kernel stack pointer */
    uint8_t* kernel_stack;      /* Kernel stack base */
    uint64_t kernel_stack_top;  /* Kernel stack top (grows down) */

    uint64_t cr3;               /* Process page table */
    int is_user;                /* 1 = ring 3 process */
    int exit_code;
    uint64_t parent_pid;        /* only the parent (or the shell) may wait */
    struct terminal* term;      /* where it prints and gets keys, its parent's; 0: the first (terminal.h) */
    int detached;               /* 1 = background process, reap automatically */
    uint64_t cpu_time;          /* of a program: how long its threads ran, in arch_cycles() */
    uint32_t page_count;        /* and how many pages of memory they have */
    int urgent;                 /* runs as soon as it wakes, not when its turn comes */

    /* Threads, see thread.h. Those of a program share the slot of the first one, from "The program" on. */
    struct process* program;    /* its own slot, if it is the first */
    int stack_area;             /* another one's stack, in the program's areas */
    int holds;                  /* locks of the kernel it has: it is not ended before it gave them back */
    int socket;                 /* the one it is sending to or waiting for, + 1; 0: none */
    uint64_t piece;             /* user_piece() (kernel/syscall/user.c): it goes with the slot */
    uint32_t piece_pages;
    struct tls_shake* shaking;  /* the TLS handshake it is in the middle of, or 0 */

    /* The program */
    int threads;                /* that have not ended */
    int had_threads;            /* more than one, now or before */
    int ending;                 /* its threads end as soon as they notice */
    kmutex_t memory;            /* for whoever changes the areas; and then, in the moment they do, */
    spinlock_t space;           /* this one, which is enough to look at them, and for the page tables and page_count */
    spinlock_t handles_lock;
    handle_t handles[HANDLES];

    /* Signals, see ksignal.h. */
    uint32_t sig_pending;
    uint64_t sig_handler[32];
    uint64_t sig_restorer;      /* user code that calls SYS_SIGRETURN */
    int in_signal;              /* a handler is running: others wait */

    uint32_t user;              /* whose it is, its parent's; 0: the system's, which may do everything (user.h) */
    char home[32];              /* the folder with that user's files */
    char cwd[256];              /* current directory (absolute path), starts as the parent's */
    uint32_t may;               /* a program's rights: AOB_READ and so on (aob.h) */
    uint64_t image_start, image_end;    /* code and variables */
    area_t areas[AREAS];
    uint64_t sound_at;          /* sound.h: where what it plays next goes */
} process_t;

/* Process management */
void process_init(void);
/* LOADING: it runs once process_activate() was called. A thread of the kernel has the common lock (smp.h) whenever it runs. */
process_t* process_create(const char* name, uint64_t entry_point, int is_user);
void process_activate(uint64_t pid);
void process_discard(process_t* p);         /* instead: it never ran */
process_t* process_get_current(void);       /* the program; thread_current() is the thread */
int process_may_end(const process_t* p);    /* whether the current one's user may */
/* The table of processes. Whoever looks at another process than its own has it locked, or it could be gone. */
uint64_t process_table_lock(void);
void process_table_unlock(uint64_t flags);
process_t* process_get(uint64_t pid);       /* a program, not a thread */
int process_list(process_t** list);
int process_there(const process_t* p);      /* 0: a free place in the list */
void process_exit(int exit_code);
void process_wait(uint64_t pid);
/* Waits for a child (the shell: for any process); pid -1 = any child. Returns
 * the pid reaped, 0 with WNOHANG (options 1) while it runs, or -1. */
int process_waitpid(uint64_t pid, int* status, int options);
int process_reap_terminated(void);
void process_detach(uint64_t pid);

/* Sleeping. l is the spinlock that guards what is waited for: it is given back while the thread sleeps, so nothing can
 * happen between looking and sleeping. 0: the common lock does, or "interrupts off" on the only processor that changes it. */
void process_sleep_ticks(uint64_t ticks);
void process_charge(void);  /* counts the time until now for what runs on this processor */
void process_yield(void);   /* lets another ready process run now, or returns at once */
/* Sleeps until process_wake_all() is called for the same address, or a signal comes. Call it with
 * interrupts off, right after looking. Look again afterwards. */
void process_wait_on(const void* what, spinlock_t* l);
/* The same for at most so many ticks (0: any time). 0, or -1 if the time is over. */
int process_wait_on_for(const void* what, uint64_t ticks, spinlock_t* l);
int process_others_ready(void);                 /* somebody waits for a processor */
void process_sleep_urgent(const void* what, uint64_t ticks, spinlock_t* l);    /* the same, and runs at once when it wakes. Also for process 0 */
int process_wake(const void* what, int count);  /* at most so many: how many it were. After the change, which was made with l */
void process_wake_all(const void* what);
void process_idle(void);    /* for loops that wait: others run, or the CPU halts until an interrupt */
int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags);
int process_write_user(process_t* p, uint64_t virt, const void* data, uint64_t size);
int process_unmap_user_page(process_t* p, uint64_t virt);   /* gives the page back */
int process_zero_user(process_t* p, uint64_t virt, uint64_t size);
int process_setup_user_args(process_t* p, const char* full_cmd);

/* areas.c */
void process_areas_init(process_t* p);
uint64_t process_code_address(void);    /* somewhere for a program that runs anywhere */
/* The current program touched this address: 0 if it has memory now, else why it may not. */
#define FAULT_FORBIDDEN 1
#define FAULT_NO_MEMORY 2
int process_fault(uint64_t addr, int there);        /* there: the page is, but not for this use */
/* The kernel did, after it had checked it: another thread has given the memory away meanwhile. 0: go on. */
int process_fault_in_kernel(uint64_t addr);
int process_touch(uint64_t addr, uint64_t size);    /* the same for a whole range, before the kernel uses it. 0 or -1 */
#define AREA_NONE (~0ull)
uint64_t process_heap_move(process_t* p, int64_t delta);    /* where its end was, or AREA_NONE */
uint64_t process_map(process_t* p, uint64_t size, const char* file, int shared);    /* where it is, or AREA_NONE */
void process_drop_shared(process_t* p);     /* when it ends */
int process_unmap(process_t* p, uint64_t start);
int process_stack_new(process_t* p);        /* for a thread: the number of its area, or -1 */
void process_stack_free(process_t* p, int area);

/* Keyboard input ownership. A terminal has one queue of keys and no queues for
 * its processes, so with multiple processes able
 * to call ao_getchar()/ao_readline() concurrently (any backgrounded job),
 * keystrokes meant for whichever one the user is actually looking at could
 * otherwise be stolen by any other process also polling for input. Only
 * the foreground pid's SYS_GETCHAR/SYS_READLINE are allowed to consume
 * from the buffer (see syscall.c); everyone else just never reads from it.
 * Defaults to 0 in each terminal (no user process - i.e. only the kernel/shell's own direct
 * keyboard_getchar() calls go through). Set/restored around a *foreground*
 * aob_spawn waits; a background ('&') job is never made
 * foreground, so it can never consume input meant for the shell. */
void process_set_foreground(uint64_t pid);     /* in the caller's terminal, as the next two */
int process_is_foreground(uint64_t pid);
uint64_t process_foreground(void);

/* Scheduler */
void scheduler_start(void);  /* Enable scheduling (call after boot completes) */
/* The interrupts that may switch (boot/interrupt/irq.asm): from the stack pointer to the one to go on with */
uint64_t schedule_tick(uint64_t current_rsp);       /* IRQ 0, on the first processor */
uint64_t schedule_cpu_tick(uint64_t current_rsp);   /* the clock of the others */
uint64_t schedule_nudge(uint64_t current_rsp);
uint64_t schedule_device(uint64_t current_rsp, uint64_t n);        /* pci_interrupt() */
uint64_t schedule_yield(uint64_t current_rsp);
void schedule_done(void);   /* after each of them, on the new stack: nobody uses the old one any more */

/* Human-readable name for a process state (ps, /proc/processes). */
const char* process_state_name(process_state_t s);

#endif
