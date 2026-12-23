#include "gdt.h"
#include "klog.h"
#include "smp.h"
#include "string.h"

#define TSS_SIZE 104

/* Each processor has its own: which stack to use when an interrupt comes in a program. */
static uint8_t tss[CPU_MAX][TSS_SIZE] __attribute__((aligned(16)));
/* and IST1, the double fault's own stack */
static uint8_t ist1_stack[CPU_MAX][4096] __attribute__((aligned(16)));

void gdt_load_cpu(int cpu) {
    uint64_t at = (uint64_t)(uintptr_t)tss[cpu];
    uint64_t ist1 = (uint64_t)(uintptr_t)ist1_stack[cpu + 1];
    uint16_t io_map = TSS_SIZE;                 /* none */
    memcpy(tss[cpu] + 36, &ist1, 8);
    memcpy(tss[cpu] + 102, &io_map, 2);

    /* Present, 64-bit TSS (0x89), its address in four pieces */
    uint64_t* entry = (uint64_t*)(uintptr_t)gdt_tss_entries + 2 * cpu;
    entry[0] = (TSS_SIZE - 1) | (at & 0xFFFFFF) << 16 | 0x89ull << 40 | (at >> 24 & 0xFF) << 56;
    entry[1] = at >> 32;

    gdt_load(gdt_descriptor);
    asm volatile("ltr %0" :: "r"((uint16_t)(SEL_TSS + 16 * cpu)));
}

void gdt_init(void) {
    gdt_load_cpu(0);
    extern char stack_top[];
    tss_set_rsp0((uint64_t)(uintptr_t)stack_top);
    klog_info("GDT and TSS initialized (with ring 3 segments)");
}

void tss_set_rsp0(uint64_t rsp0) { memcpy(tss[cpu_id()] + 4, &rsp0, 8); }
