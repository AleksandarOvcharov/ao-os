/* Creating a process and releasing what it owns. */
#include "process_internal.h"
#include "entropy.h"
#include "serial.h"

static uint64_t next_pid = 1;

/* The kernel stacks (PID 0 has the boot stack), each with a page below that is not there */
static uint8_t kernel_stacks[MAX_PROCESSES][PAGE_SIZE + PROCESS_KERNEL_STACK_SIZE]
    __attribute__((aligned(PAGE_SIZE)));

void process_init_stacks(void) {
    for (int i = 0; i < MAX_PROCESSES; i++) vmm_guard_page(kernel_stacks[i]);
}

void process_cleanup(process_t* p) {
    if (!p || p->pid == 0) return;

    net_release_owner(p->pid, 0);
    handle_close_all(p);        /* normally already done on exit */

    if (p->cr3 && p->cr3 != vmm_get_kernel_cr3()) vmm_destroy_address_space(p->cr3);
    p->cr3 = 0;
}

/* Claims the slot in the same step as finding it: the shell and a program
 * can both be creating a process, and the scheduler may switch between. */
process_t* process_claim_slot(const char* name) {
    uint64_t fl = arch_irq_save();
    int slot = 1;
    while (slot < MAX_PROCESSES && processes[slot].state != PROC_UNUSED) slot++;
    if (slot == MAX_PROCESSES) {
        arch_irq_restore(fl);
        klog_error("No free process slots");
        return 0;
    }
    process_t* p = &processes[slot];
    memset(p, 0, sizeof *p);
    p->state = PROC_LOADING;
    p->pid = next_pid++;
    p->program = p;
    arch_irq_restore(fl);

    strncpy(p->name, name, 31);
    p->kernel_stack = kernel_stacks[slot] + PAGE_SIZE;
    p->kernel_stack_top = (uint64_t)(uintptr_t)(p->kernel_stack + PROCESS_KERNEL_STACK_SIZE);
    memset(p->kernel_stack, 0, PROCESS_KERNEL_STACK_SIZE);
    return p;
}

void process_free_slot(process_t* p) {
    pmm_free_pages(p->piece, p->piece_pages);
    p->piece_pages = 0;
    p->program = 0;
    p->pid = 0;
    p->detached = 0;
    p->state = PROC_UNUSED;
}

/* On its kernel stack, as if an interrupt had just come at the entry. */
cpu_context_t* process_first_context(process_t* p, uint64_t entry) {
    cpu_context_t* ctx = (cpu_context_t*)(p->kernel_stack_top - sizeof(cpu_context_t));
    ctx->rip = entry;
    ctx->rflags = 0x202;  /* IF=1, reserved bit 1 */
    ctx->cs = p->is_user ? SEL_USER_CS : SEL_KERNEL_CS;
    ctx->ss = p->is_user ? SEL_USER_DS : SEL_KERNEL_DS;
    p->kernel_rsp = (uint64_t)(uintptr_t)ctx;
    return ctx;
}

process_t* process_create(const char* name, uint64_t entry_point, int is_user) {
    process_t* p = process_claim_slot(name);
    if (!p) return 0;
    const process_t* parent = current_process;
    p->parent_pid = parent->pid;
    p->term = parent->term;
    p->threads = 1;
    p->is_user = is_user;
    p->cr3 = is_user ? vmm_create_address_space() : vmm_get_kernel_cr3();
    if (!p->cr3) {
        klog_error("Failed to create process address space");
        process_free_slot(p);
        return 0;
    }
    for (int i = 0; i < HANDLES_STD; i++) p->handles[i].kind = HANDLE_TERMINAL;
    strcpy(p->cwd, parent->cwd);
    strcpy(p->home, parent->home);
    p->user = parent->user;

    cpu_context_t* ctx = process_first_context(p, entry_point);
    if (is_user) {
        process_areas_init(p);
        ctx->rsp = p->areas[AREA_STACK].end;

        /* The API and argv pages hold data, never code. */
        uint64_t data_flags = p->areas[AREA_STACK].flags;
        if (process_map_user_page(p, USER_API_BASE, data_flags) != 0 ||
            process_map_user_page(p, USER_ARGV_BASE, data_flags) != 0) {
            process_cleanup(p);
            process_free_slot(p);
            return 0;
        }
    } else {
        ctx->rsp = p->kernel_stack_top - 8;   /* as after a call; the entry must end with process_exit() */
    }

    /* User processes aren't schedulable yet - the caller (aob_start)
     * still has to map and write the code/API/argv pages after
     * this returns. Marking PROC_READY here would let the preemptible
     * scheduler switch to this process (entering ring 3 at its entry
     * point) before any of that setup has run, faulting on an
     * unmapped/not-yet-user-accessible code page. process_activate()
     * flips it to PROC_READY once setup actually finishes. Kernel
     * processes do no such setup, so they're ready immediately. */
    if (!is_user) process_ready(p);

    serial_writestring("[INFO]  Process created\n");     /* on the screen it would land on the prompt */
    return p;
}

void process_activate(uint64_t pid) {
    process_t* p = process_get(pid);
    if (p && p->state == PROC_LOADING) process_ready(p);
}
