/* lsusb: what is plugged in. */
#include "commands_internal.h"
#include "usb.h"

void cmd_lsusb(void) {
    char line[80];
    int n = 0;
    while (usb_describe(n, line, sizeof line)) {
        terminal_writestring(line);
        terminal_writestring("\n");
        n++;
    }
    if (!n) terminal_writestring("No USB devices\n");
}
