/* Creating a process and releasing what it owns. */
#include "process_internal.h"
#include "entropy.h"
#include "fs.h"
#include "serial.h"

static uint64_t next_pid = 1;

/* Kernel stacks for processes 1-7 (PID 0 uses boot stack) */
static uint8_t kernel_stacks[MAX_PROCESSES][PROCESS_KERNEL_STACK_SIZE]
    __attribute__((aligned(16)));

/* Each end is closed exactly once: the slot may be handed to a new pipeline
 * as soon as both ends are gone. */
void close_process_pipes(process_t* p) {
    if (p->stdout_pipe >= 0) pipe_close_write_end(p->stdout_pipe);
    if (p->stdin_pipe >= 0) pipe_close_read_end(p->stdin_pipe);
    p->stdout_pipe = -1;
    p->stdin_pipe = -1;
}

void process_cleanup(process_t* p) {
    if (!p || p->pid == 0) return;

    syscall_close_process_fds(p->pid);
    net_release_owner(p->pid, 0);
    /* Normally already done on exit; kept as a safety net. */
    close_process_pipes(p);

    for (int i = 0; i < p->user_page_count; i++) {
        if (p->user_pages[i]) pmm_free_page(p->user_pages[i]);
        p->user_pages[i] = 0;
    }
    p->user_page_count = 0;

    if (p->cr3 && p->cr3 != vmm_get_kernel_cr3()) vmm_destroy_address_space(p->cr3);
    p->cr3 = 0;
}

process_t* process_create(const char* name, uint64_t entry_point, int is_user) {
    /* Find unused slot */
    process_t* p = 0;
    int slot = -1;
    /* Claim the slot in the same step as finding it: the shell and a program
     * can both be creating a process, and the scheduler may switch between. */
    uint64_t fl = arch_irq_save();
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_UNUSED) {
            p = &processes[i];
            slot = i;
            p->state = PROC_LOADING;
            p->pid = next_pid++;
            p->parent_pid = current_process->pid;
            break;
        }
    }
    arch_irq_restore(fl);
    if (!p) {
        klog_error("No free process slots");
        return 0;
    }

    strncpy(p->name, name, 31);
    p->name[31] = '\0';
    p->is_user = is_user;
    p->cr3 = is_user ? vmm_create_address_space() : vmm_get_kernel_cr3();
    if (!p->cr3) {
        klog_error("Failed to create process address space");
        p->state = PROC_UNUSED;
        p->pid = 0;
        return 0;
    }
    p->exit_code = 0;
    p->detached = 0;
    p->sig_pending = 0;
    memset(p->sig_handler, 0, sizeof(p->sig_handler));
    p->sig_restorer = 0;
    p->in_signal = 0;
    p->wake_tick = 0;
    p->urgent = 0;
    p->stdin_pipe = -1;
    p->stdout_pipe = -1;
    p->user_page_count = 0;
    p->heap_end = USER_HEAP_BASE;
    strncpy(p->cwd, current_process && current_process->pid ? current_process->cwd : fs_getcwd(), sizeof(p->cwd) - 1);
    p->cwd[sizeof(p->cwd) - 1] = '\0';

    /* Set up kernel stack */
    p->kernel_stack = kernel_stacks[slot];
    p->kernel_stack_top = (uint64_t)(uintptr_t)(p->kernel_stack + PROCESS_KERNEL_STACK_SIZE);
    memset(p->kernel_stack, 0, PROCESS_KERNEL_STACK_SIZE);
    *(uint64_t*)(uintptr_t)p->kernel_stack = STACK_GUARD;

    /* Set up initial CPU context on kernel stack */
    cpu_context_t* ctx = (cpu_context_t*)(p->kernel_stack_top - sizeof(cpu_context_t));
    memset(ctx, 0, sizeof(cpu_context_t));

    ctx->rip = entry_point;
    ctx->rflags = 0x202;  /* IF=1, reserved bit 1 */

    if (is_user) {
        ctx->cs = SEL_USER_CS;
        ctx->ss = SEL_USER_DS;
        ctx->rsp = USER_STACK_TOP;

        /* Stack, API, and argv pages hold data, never code - mark them
         * non-executable (W^X) so a stack/data buffer overflow can't be
         * turned into shellcode execution. */
        uint64_t data_flags = PTE_WRITABLE | (vmm_nx_supported() ? PTE_NX : 0);

        /* User stack pages */
        for (int i = 0; i < PROCESS_USER_STACK_PAGES; i++) {
            uint64_t addr = USER_STACK_BASE + (uint64_t)i * PAGE_SIZE;
            if (process_map_user_page(p, addr, data_flags) != 0) {
                process_cleanup(p);
                p->state = PROC_UNUSED;
                return 0;
            }
        }

        /* API and argv pages */
        if (process_map_user_page(p, USER_API_BASE, data_flags) != 0 ||
            process_map_user_page(p, USER_ARGV_BASE, data_flags) != 0) {
            process_cleanup(p);
            p->state = PROC_UNUSED;
            return 0;
        }
    } else {
        ctx->cs = SEL_KERNEL_CS;
        ctx->ss = SEL_KERNEL_DS;
        ctx->rsp = p->kernel_stack_top - 8;   /* as after a call; the entry must end with process_exit() */
    }

    p->kernel_rsp = (uint64_t)(uintptr_t)ctx;
    /* User processes aren't schedulable yet - the caller (aob_start)
     * still has to map and write the code/API/argv pages after
     * this returns. Marking PROC_READY here would let the preemptible
     * scheduler switch to this process (entering ring 3 at its entry
     * point) before any of that setup has run, faulting on an
     * unmapped/not-yet-user-accessible code page. process_activate()
     * flips it to PROC_READY once setup actually finishes. Kernel
     * processes do no such setup, so they're ready immediately. */
    p->state = is_user ? PROC_LOADING : PROC_READY;

    serial_writestring("[INFO]  Process created\n");     /* on the screen it would land on the prompt */
    return p;
}

void process_activate(uint64_t pid) {
    process_t* p = process_get(pid);
    if (p && p->state == PROC_LOADING) p->state = PROC_READY;
}
