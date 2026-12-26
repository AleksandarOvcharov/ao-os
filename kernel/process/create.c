/* Creating a process and releasing what it owns. */
#include "process_internal.h"
#include "entropy.h"
#include "serial.h"

static uint64_t next_pid = 1;

/* Where the kernel stacks are (PID 0 has the boot stack), each with a page below that is not there. Away from
 * the memory they are made of: the tables for this place are common to all programs, so no other table shows
 * the page that is missing. A stack has memory while its slot is used. */
#define STACKS_AT  0xFFFF800010000000ull
#define STACK_STEP (PAGE_SIZE + PROCESS_KERNEL_STACK_SIZE)

/* Makes the tables, before there is any program. */
void process_init_stacks(void) {
    for (int i = 0; i < MAX_PROCESSES; i++) vmm_guard_page((void*)(uintptr_t)(STACKS_AT + (uint64_t)i * STACK_STEP));
}

static int stack_make(process_t* p) {
    uint64_t at = (uint64_t)(uintptr_t)p->kernel_stack, flags = PTE_WRITABLE | (vmm_nx_supported() ? PTE_NX : 0);
    for (uint64_t o = 0; o < PROCESS_KERNEL_STACK_SIZE; o += PAGE_SIZE) {
        uint64_t phys = pmm_alloc_page();
        if (!phys) return -1;
        if (vmm_map_page_in(vmm_get_kernel_cr3(), at + o, phys, flags) != 0) { pmm_free_page(phys); return -1; }
    }
    memset(p->kernel_stack, 0, PROCESS_KERNEL_STACK_SIZE);
    return 0;
}

static void stack_free(process_t* p) {
    uint64_t at = (uint64_t)(uintptr_t)p->kernel_stack, pages[PROCESS_KERNEL_STACK_SIZE / PAGE_SIZE];
    for (int i = 0; i < PROCESS_KERNEL_STACK_SIZE / PAGE_SIZE; i++) {
        pages[i] = vmm_unmap_page_in(vmm_get_kernel_cr3(), at + (uint64_t)i * PAGE_SIZE);
        vmm_invlpg(at + (uint64_t)i * PAGE_SIZE);
    }
    tlb_flush_others(TLB_ALL);          /* before anyone else may get the pages, or the slot */
    for (int i = 0; i < PROCESS_KERNEL_STACK_SIZE / PAGE_SIZE; i++) if (pages[i]) pmm_free_page(pages[i]);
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
process_t* process_claim_slot(const char* name, process_t* program) {
    uint64_t fl = spin_lock(&process_table);
    int slot = 1;
    while (slot < MAX_PROCESSES && processes[slot].state != PROC_UNUSED) slot++;
    if (slot == MAX_PROCESSES) {
        spin_unlock(&process_table, fl);
        klog_error("No free process slots");
        return 0;
    }
    process_t* p = &processes[slot];
    memset((uint8_t*)p + sizeof p->lock, 0, sizeof *p - sizeof p->lock);
    p->space.rank = LOCK_SPACE;
    p->handles_lock.rank = LOCK_HANDLES;
    p->state = PROC_LOADING;
    p->pid = next_pid++;
    p->program = program ? program : p;
    if (slot >= process_slots) process_slots = slot + 1;
    spin_unlock(&process_table, fl);

    strncpy(p->name, name, 31);
    p->kernel_stack = (uint8_t*)(uintptr_t)(STACKS_AT + (uint64_t)slot * STACK_STEP + PAGE_SIZE);
    p->kernel_stack_top = (uint64_t)(uintptr_t)(p->kernel_stack + PROCESS_KERNEL_STACK_SIZE);
    if (pmm_get_free_pages() > PROCESS_SPARE_PAGES && stack_make(p) == 0) return p;
    klog_error("No memory for a process");
    process_free_slot(p);
    return 0;
}

void process_free_slot(process_t* p) {
    pmm_free_pages(p->piece, p->piece_pages);
    p->piece_pages = 0;
    stack_free(p);
    uint64_t fl = spin_lock(&process_table);
    p->program = 0;
    p->pid = 0;
    p->detached = 0;
    p->state = PROC_UNUSED;
    spin_unlock(&process_table, fl);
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
    process_t* p = process_claim_slot(name, 0);
    if (!p) return 0;
    const process_t* parent = current_process;
    uint64_t fl = spin_lock(&process_table);
    p->parent_pid = parent->pid;
    p->term = parent->term;                     /* or it is gone already: termwin_gone() */
    strcpy(p->cwd, parent->cwd);
    spin_unlock(&process_table, fl);
    p->threads = 1;
    p->common = !is_user;
    p->is_user = is_user;
    p->cr3 = is_user ? vmm_create_address_space() : vmm_get_kernel_cr3();
    if (!p->cr3) {
        klog_error("Failed to create process address space");
        process_free_slot(p);
        return 0;
    }
    for (int i = 0; i < HANDLES_STD; i++) p->handles[i].kind = HANDLE_TERMINAL;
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

    serial_writestring("[INFO]  Process created\n");     /* on the screen it would land on the prompt */
    return p;
}

/* Not before: with several processors it would run while its memory is still being filled. */
void process_activate(uint64_t pid) {
    uint64_t fl = spin_lock(&process_table);
    process_t* p = process_get(pid);
    if (p && p->state == PROC_LOADING) process_ready(p);
    spin_unlock(&process_table, fl);
}
