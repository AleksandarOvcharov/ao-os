/* Finds the other processors in the firmware's table and starts them. */
#include "smp.h"
#include "acpi.h"
#include "apic.h"
#include "entropy.h"
#include "gdt.h"
#include "idt.h"
#include "klog.h"
#include "pmm.h"
#include "string.h"
#include "timer.h"
#include "vmm.h"

#define START_AT 0x8000ull      /* they begin in real mode: a page below 1 MiB, also in smp.asm */
#define MSR_EFER 0xC0000080
#define MSR_PAT  0x277

cpu_t cpus[CPU_MAX];
int cpu_count = 1;

/* boot/smp.asm */
extern const uint8_t ap_start[], ap_values[], ap_end[];
extern uint64_t ap_stack;
typedef struct __attribute__((packed)) {
    uint32_t cr0, cr3, cr4, efer;
    uint16_t gdt_limit;
    uint32_t gdt_base;
} ap_values_t;

static volatile int starting;
static uint32_t tick_steps, pat_lo, pat_hi;

static uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return (uint64_t)hi << 32 | lo;
}

void cpu_clock(int on) { if (cpu_id()) apic_tick_start(on ? tick_steps : 0, VECTOR_TICK); }

/* Where a new processor arrives, on the stack of its idle process. It does not have the kernel yet. */
void ap_main(void) {
    int me = starting;
    gdt_load_cpu(me);
    idt_load_cpu();
    asm volatile("wrmsr" :: "a"(pat_lo), "d"(pat_hi), "c"(MSR_PAT));      /* how the screen's memory is written */
    vmm_set_cr3(vmm_get_kernel_cr3());
    apic_enable();
    cpus[me].online = 1;
    kernel_enter();
    cpu_clock(1);
    process_idle_main();
}

/* The page must be free memory: under UEFI the firmware may have kept it. */
static int page_is_free(uint64_t at) {
    const e820_entry_t* e = pmm_get_e820_entries();
    for (uint32_t i = 0; i < pmm_get_e820_count(); i++)
        if (e[i].type == E820_USABLE && e[i].base <= at && at + PAGE_SIZE <= e[i].base + e[i].length) return 1;
    return 0;
}

static void prepare_page(void) {
    uint64_t cr0, cr4;
    asm volatile("mov %%cr0, %0; mov %%cr4, %1" : "=r"(cr0), "=r"(cr4));
    uintptr_t at = START_AT;
    asm("" : "+r"(at));                     /* the compiler takes a small constant for a null pointer */
    memcpy((void*)at, ap_start, (size_t)(ap_end - ap_start));
    ap_values_t* v = (ap_values_t*)(at + (uintptr_t)(ap_values - ap_start));
    v->cr0 = (uint32_t)cr0;
    v->cr3 = (uint32_t)vmm_get_kernel_cr3();
    v->cr4 = (uint32_t)cr4;
    v->efer = (uint32_t)rdmsr(MSR_EFER) & ~(1u << 10);         /* "long mode is active" is not ours to say */
    memcpy(&v->gdt_limit, gdt_descriptor, 6);
    vmm_map_page_in(vmm_get_kernel_cr3(), START_AT, START_AT, 0);       /* code now: it runs and is not written */
    pat_lo = (uint32_t)rdmsr(MSR_PAT);
    pat_hi = (uint32_t)(rdmsr(MSR_PAT) >> 32);
}

static int start(int n, uint32_t apic_id) {
    uint64_t stack = pmm_alloc_pages(1 + PROCESS_KERNEL_STACK_SIZE / PAGE_SIZE);
    if (!stack) return -1;
    cpus[n].apic_id = apic_id;
    process_init_idle(&cpus[n], (uint8_t*)(uintptr_t)stack);
    cpus[n].current = &cpus[n].idle;
    ap_stack = cpus[n].idle.kernel_stack_top;
    starting = n;

    apic_send(apic_id, APIC_INIT);
    timer_wait(2);
    for (int tries = 0; tries < 2 && !cpus[n].online; tries++) {
        apic_send(apic_id, APIC_START | START_AT >> 12);
        for (int i = 0; i < 10 && !cpus[n].online; i++) timer_wait(1);
    }
    return cpus[n].online ? 0 : -1;
}

void smp_init(void) {
    uint32_t length, ids[CPU_MAX];
    int found = 0;
    const uint8_t* madt = acpi_find("APIC", &length);
    if (!madt) return;
    for (uint32_t at = 44; at + 2 <= length && madt[at + 1] >= 2 && at + madt[at + 1] <= length; at += madt[at + 1])
        if (madt[at] == 0 && madt[at + 1] >= 8 && madt[at + 4] & 1 && found < CPU_MAX) ids[found++] = madt[at + 3];
    if (found < 2) return;
    if (!page_is_free(START_AT) || apic_enable() != 0 || !(tick_steps = apic_steps())) {
        klog_warn("The other processors cannot be started");
        return;
    }

    cpus[0].apic_id = apic_id();
    cpus[0].online = 1;                     /* or tlb_flush_others() would leave it out */
    prepare_page();
    for (int i = 0; i < found; i++) {
        if (ids[i] == cpus[0].apic_id) continue;
        if (cpu_count == CPU_MAX) break;
        /* One that comes late would take the values of the next: no more after it. */
        if (start(cpu_count, ids[i]) != 0) { klog_warn("A processor does not start"); break; }
        cpu_count++;
    }
    klog_info("Several processors are running");
}
