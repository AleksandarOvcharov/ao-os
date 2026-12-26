/* volume: how loud everything is. */
#include "commands_internal.h"
#include "sound.h"

void cmd_volume(const char* args) {
    if (!sound_ready()) { terminal_writestring("No sound: no HD Audio in this computer that AO OS can use\n"); return; }
    if (args && *args) {
        int n = 0;
        const char* p = args;
        for (; *p >= '0' && *p <= '9' && n <= 100; p++) n = n * 10 + *p - '0';
        if (*p || n > 100) { terminal_writestring("Usage: volume [0-100]\n"); return; }
        sound_set_volume(n);
    }
    terminal_writestring("Volume: ");
    put_u32((uint32_t)sound_volume());
    terminal_writestring("%\n");
}
