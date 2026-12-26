#include "vga.h"
#include "keyboard.h"
#include "mouse.h"
#include "shell.h"
#include "memory.h"
#include "pmm.h"
#include "vmm.h"
#include "gdt.h"
#include "idt.h"
#include "timer.h"
#include "klog.h"
#include "firewall.h"
#include "netconfig.h"
#include "serial.h"
#include "cpu.h"
#include "ahci.h"
#include "ata.h"
#include "fs.h"
#include "installer.h"
#include "process.h"
#include "pci.h"
#include "net.h"
#include "crypto.h"
#include "aob.h"
#include "aode.h"
#include "commands.h"
#include "usb.h"
#include "mmc.h"
#include "nvme.h"
#include "iommu.h"
#include "smp.h"
#include "sound.h"
#include "user.h"

/* Boot flag written by stage2 bootloader at physical 0x7000:
 *   0x00 = normal boot
 *   0x01 = reinstall */
#define BOOT_FLAG_ADDR  ((volatile uint8_t*)0x7000)
#define BOOT_FLAG_REINSTALL  0x01

/* A way out if the desktop crashes at every boot: one second to press Esc. */
static int stay_in_shell(void) {
    terminal_writestring("Starting the desktop. Press Esc for the shell.\n");
    for (uint32_t start = timer_get_ticks(); timer_get_ticks() - start < TIMER_HZ; process_idle())
        if (keyboard_getchar() == 27) return 1;
    return 0;
}

void kernel_main(void) {
    terminal_initialize();
    serial_init();

    klog_info("AO OS Kernel starting...");

    klog_info("Detecting CPU...");
    cpu_detect();

    klog_info("Initializing GDT and TSS...");
    gdt_init();

    klog_info("Initializing IDT...");
    idt_init();

    klog_info("Initializing physical memory manager...");
    pmm_init();

    klog_info("Initializing virtual memory manager...");
    vmm_init();

    klog_info("Initializing PIT timer...");
    timer_init(TIMER_HZ);

    asm volatile("sti");
    timer_check();

    timer_wait(30);

    klog_info("Initializing kernel heap...");
    memory_init();
    vmm_map_memory();
    vmm_protect_kernel();
    timer_wait(20);

    klog_info("Initializing process subsystem...");
    process_init();
    timer_wait(10);

    klog_info("Initializing ATA disk driver...");
    ata_init();
    timer_wait(30);

    klog_info("Scanning PCI bus...");
    pci_init();
    timer_wait(10);

    iommu_init();           /* before any driver that lets a device reach the memory */
    mmc_init();
    nvme_init();
    ahci_init();

    klog_info("Looking for USB devices...");
    usb_init();

    sound_init();

    if (random_init() != 0) klog_info("No trustworthy randomness: HTTPS is disabled");

    klog_info("Initializing network stack...");
    net_init();
    timer_wait(10);

    klog_info("Initializing filesystem...");
    fs_init();
    timer_wait(30);

    firewall_load();        /* before there is an address */
    net_start();

    klog_info("Initializing keyboard driver...");
    keyboard_init();
    timer_wait(30);

    klog_info("Initializing mouse driver...");
    mouse_init();

    klog_info("Kernel initialization complete!");
    timer_wait(50);
    terminal_writestring("\n");

    uint8_t boot_flag = *BOOT_FLAG_ADDR;
    if (boot_flag == BOOT_FLAG_REINSTALL) {
        klog_info("Reinstall requested by bootloader");
        installer_run();
    }

    smp_init();
    scheduler_start();
    usb_start();

    shell_init();
    firewall_start();
    netconf_start();
    if (fs_read_at("/etc/services.cfg", 0, 0, 0) == 0) aob_spawn(FS_BIN "service", "service run", 1, 0);
    login();
    if (aode_boot_wanted() && !stay_in_shell()) aode_start();
    shell_run();

    for (;;) cpu_halt();
}
