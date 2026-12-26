/* PS/2 keyboard IRQ handler and input buffer */
#include "keyboard.h"
#include "mouse.h"
#include "io.h"
#include "scancode.h"
#include "entropy.h"
#include "ksignal.h"
#include "sound.h"
#include "terminal.h"

/* Ring buffer for interrupt-driven keyboard input */
#define KB_BUFFER_SIZE 256
static unsigned char kb_buffer[KB_BUFFER_SIZE];
static volatile int kb_head = 0;
static volatile int kb_tail = 0;

/* While the desktop runs it takes the keys and gives each terminal its share. */
static volatile int redirected;

void keyboard_redirect(int on) {
    terminal_t* t = terminal_first();
    t->key_head = t->key_tail = 0;
    redirected = on;
}

void keyboard_give(terminal_t* t, unsigned char ch) {
    int next = (t->key_head + 1) % TERMINAL_KEYS;
    if (next == t->key_tail) return;
    t->keys[t->key_head] = ch;
    t->key_head = next;
}

int keyboard_given(const terminal_t* t) { return t->key_head != t->key_tail; }

/* Timeout for PS/2 controller waits */
#define PS2_TIMEOUT 100000

static int ps2_wait_input(void) {
    for (int i = 0; i < PS2_TIMEOUT; i++) {
        if (!(inb(0x64) & 0x02)) return 0;
    }
    return -1;
}

static int ps2_wait_output(void) {
    for (int i = 0; i < PS2_TIMEOUT; i++) {
        if (inb(0x64) & 0x01) return 0;
    }
    return -1;
}

/* Without a controller the port reads as 0xFF for ever. */
void ps2_drain(void) {
    for (int i = 0; i < PS2_TIMEOUT && (inb(0x64) & 0x01); i++) inb(0x60);
}

void keyboard_init(void) {
    kb_head = 0;
    kb_tail = 0;
    if (inb(0x64) == 0xFF) return;             /* no controller: the keyboard is on USB */

    /* With the keyboard off and no interrupts, the only byte that can arrive
     * after command 0x20 is its answer, not a key pressed meanwhile. */
    uint64_t flags = arch_irq_save();
    if (ps2_wait_input() == 0) outb(0x64, 0xAD);

    /* Drain any stale data from the PS/2 controller output buffer.
     * If the buffer is full, the controller won't raise new IRQ1s. */
    ps2_drain();

    /* Try to read and update controller config to enable IRQ1 */
    if (ps2_wait_input() == 0) {
        outb(0x64, 0x20);
        if (ps2_wait_output() == 0) {
            unsigned char config = inb(0x60);
            config |= 0x01;         /* enable IRQ1 for port 1 */
            config &= ~0x10;        /* enable keyboard clock */
            if (ps2_wait_input() == 0) {
                outb(0x64, 0x60);
                if (ps2_wait_input() == 0)
                    outb(0x60, config);
            }
        }
    }

    /* Drain again after configuration changes */
    ps2_drain();

    if (ps2_wait_input() == 0) outb(0x64, 0xAE);    /* keyboard on */
    arch_irq_restore(flags);
}

/* Called from IRQ1 handler in interrupt.asm */
void keyboard_irq_handler(void) {
    if ((inb(0x64) & 0x21) != 0x01) return;    /* a mouse byte: IRQ12 takes it. None: ps2_poll() was first */
    keyboard_scancode(inb(0x60));
}

void ps2_poll(void) {
    if (inb(0x64) == 0xFF) return;             /* no controller */
    keyboard_irq_handler();
    mouse_irq_handler();
}

/* The keys for it on laptops and larger keyboards; they come after 0xE0. */
static void volume_key(unsigned char scancode) {
    static int extended;
    if (extended && scancode == 0x20) sound_mute();
    if (extended && scancode == 0x2E) sound_set_volume(sound_volume() - 5);
    if (extended && scancode == 0x30) sound_set_volume(sound_volume() + 5);
    extended = scancode == 0xE0;
}

void keyboard_scancode(unsigned char scancode) {
    volume_key(scancode);
    entropy_event(ENTROPY_KEYBOARD);
    int bulgarian = keyboard_bulgarian();
    unsigned char ch = translate_scancode(scancode);
    if (keyboard_bulgarian() != bulgarian) terminal_status_update();
    if (ch == 3 && !redirected && signal_interrupt_foreground()) return;   /* Ctrl+C */
    if (ch != 0) {
        int next = (kb_head + 1) % KB_BUFFER_SIZE;
        if (next != kb_tail) {
            kb_buffer[kb_head] = ch;
            kb_head = next;
        }
    }
}

unsigned char keyboard_getchar(void) {
    unsigned char ch = 0;
    terminal_t* t = terminal_current();
    if (!redirected) ch = keyboard_take();
    else if (keyboard_given(t)) {
        ch = t->keys[t->key_tail];
        t->key_tail = (t->key_tail + 1) % TERMINAL_KEYS;
    }
    return ch >= KEY_UP + KEY_SHIFT && ch <= KEY_DELETE + KEY_SHIFT ? ch - KEY_SHIFT : ch;
}

unsigned char keyboard_take(void) {
    if (kb_tail != kb_head) {
        unsigned char ch = kb_buffer[kb_tail];
        kb_tail = (kb_tail + 1) % KB_BUFFER_SIZE;
        return ch;
    }
    return 0;
}

