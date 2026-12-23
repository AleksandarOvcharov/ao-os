#include "system.h"
#include "io.h"
#include "keyboard.h"
#include "vga.h"

void system_reboot(void) {
    asm volatile("cli");
    
    ps2_drain();
    outb(0x64, 0xFE);
    for (int i = 0; i < 100000; i++) io_wait();
    outb(0xCF9, 0x06);                  /* no PS/2 controller: the chipset's own reset */
    
    asm volatile("hlt");
}

void system_shutdown(void) {
    terminal_writestring("\nShutting down AO OS...\n");
    terminal_writestring("It is now safe to turn off your computer.\n");
    
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    
    asm volatile("cli; hlt");
    
    while(1) {
        asm volatile("hlt");
    }
}
