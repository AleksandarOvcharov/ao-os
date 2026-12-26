#include "system.h"
#include "io.h"
#include "keyboard.h"
#include "power.h"
#include "vga.h"

void system_reboot(void) {
    asm volatile("cli");
    
    ps2_drain();
    acpi_reset();
    for (int i = 0; i < 100000; i++) io_wait();
    outb(0x64, 0xFE);
    for (int i = 0; i < 100000; i++) io_wait();
    outb(0xCF9, 0x06);                  /* no PS/2 controller: the chipset's own reset */
    
    asm volatile("hlt");
}

void system_shutdown(void) {
    terminal_writestring("\nShutting down AO OS...\n");
    asm volatile("cli");
    acpi_power_off();
    for (int i = 0; i < 1000000; i++) io_wait();
    terminal_writestring("It is now safe to turn off your computer.\n");

    while(1) {
        asm volatile("hlt");
    }
}
