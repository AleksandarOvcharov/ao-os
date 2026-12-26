/* What the kernel may do with its own memory: run its code but not change it, change its data but not run
 * it, and never run a program's, nor touch it by accident. A page that is not there stops a stack that grows too far. */
#include "vmm.h"
#include "cpu.h"
#include "klog.h"
#include "pmm.h"
#include "usercopy.h"

#define CR0_WP   (1ull << 16)           /* read-only is read-only for the kernel too */
#define CR4_SMEP (1ull << 20)
#define CR4_SMAP (1ull << 21)

uint8_t cpu_smap;

extern char _kernel_start[], _text_end[], _rodata_end[];

void vmm_protect_kernel(void) {
    uint64_t kernel = vmm_get_kernel_cr3(), nx = vmm_nx_supported() ? PTE_NX : 0;
    uint64_t code = (uint64_t)(uintptr_t)_kernel_start, code_end = (uint64_t)(uintptr_t)_text_end, constants_end = (uint64_t)(uintptr_t)_rodata_end;

    for (uint64_t at = 0; at < 0x200000; at += PAGE_SIZE) {     /* linker.ld: the kernel's file is below 2 MiB */
        uint64_t flags = at >= code && at < code_end ? 0 : at >= code_end && at < constants_end ? nx : PTE_WRITABLE | nx;
        if (vmm_map_page_in(kernel, at, at, flags) != 0) { klog_error("No memory to protect the kernel"); return; }
    }
    /* All the other pages of the bootloader's tables are 2 MiB of memory, or the screen. */
    uint64_t* gigabytes = (uint64_t*)(uintptr_t)(*(uint64_t*)(uintptr_t)kernel & PTE_ADDR_MASK);
    for (int i = 0; i < 4; i++) {
        if (!(gigabytes[i] & PTE_PRESENT)) continue;
        uint64_t* pages = (uint64_t*)(uintptr_t)(gigabytes[i] & PTE_ADDR_MASK);
        for (int k = 0; k < 512; k++) if (pages[k] & PTE_HUGE) pages[k] |= nx;
    }
    vmm_set_cr3(kernel);

    uint64_t cr0, cr4;
    asm volatile("mov %%cr0, %0; mov %%cr4, %1" : "=r"(cr0), "=r"(cr4));
    asm volatile("mov %0, %%cr0" :: "r"(cr0 | CR0_WP));
    uint32_t has = cpu_get_info()->features_7;
    if (has & CPU_FEAT7_SMEP) cr4 |= CR4_SMEP;
    if (has & CPU_FEAT7_SMAP) cr4 |= CR4_SMAP;
    asm volatile("mov %0, %%cr4" :: "r"(cr4));          /* the other processors start with the same (smp/start.c) */
    cpu_smap = (has & CPU_FEAT7_SMAP) != 0;
    user_access_end();
    klog_info("The kernel's code is read-only and its data does not run");
}

void vmm_guard_page(void* at) {
    uint64_t page = (uint64_t)(uintptr_t)at, kernel = vmm_get_kernel_cr3();
    if (vmm_map_page_in(kernel, page, page, 0) == 0) vmm_unmap_page_in(kernel, page);       /* the first splits a 2 MiB page */
}
