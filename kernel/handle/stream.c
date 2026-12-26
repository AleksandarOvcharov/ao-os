/* Reading and writing through a handle, whatever it stands for. */
#include "handle.h"
#include "aode.h"
#include "utf8.h"
#include "keyboard.h"
#include "ksignal.h"
#include "pipe.h"
#include "process.h"
#include "smp.h"
#include "terminal.h"
#include "vga.h"

/* The next key (keyboard.h), once this program is in the foreground. */
static int wait_key(process_t* p) {
    int c = 0;
    common_lock();
    while (c == 0) {
        if (aode_has_window()) c = aode_getkey();
        else if (process_is_foreground(p->pid)) c = keyboard_getchar();
        signal_interrupted();           /* a fatal signal ends the wait */
        if (!c) process_idle();
    }
    common_unlock();
    return c;
}

/* A line from the keyboard, with its '\n' if there is room. The bytes of a character that are too many are for the next read. */
static int terminal_read(process_t* p, char* data, uint32_t len) {
    common_lock();
    terminal_t* t = terminal_current();
    uint32_t n = 0;
    for (; n < len && t->rest_len; t->rest_len--) {
        data[n++] = t->rest[0];
        for (int i = 1; i < t->rest_len; i++) t->rest[i - 1] = t->rest[i];
    }
    while (n < len) {
        int c = wait_key(p);
        if (c == '\n' || c == '\r') {
            terminal_putchar('\n');
            data[n++] = '\n';
            break;
        }
        if (c == '\b' && n > 0) { n -= (uint32_t)utf8_before(data, (int)n); terminal_backspace(); }
        else if (utf8_is_text((uint32_t)c)) {
            char text[UTF8_MAX];
            int k = utf8_put((uint32_t)c, text);
            terminal_write(text, (size_t)k);
            for (int i = 0; i < k; i++) if (n < len) data[n++] = text[i]; else t->rest[t->rest_len++] = text[i];
        }
    }
    common_unlock();
    return (int)n;
}

void handle_hold(handle_t h) { if (h.kind == HANDLE_FILE) file_hold(h.at); }
void handle_release(handle_t h) { if (h.kind == HANDLE_FILE) file_release(h.at); }

int handle_get(process_t* p, handle_t h, char* data, uint32_t len) {
    if (h.kind == HANDLE_TERMINAL) return terminal_read(p, data, len);
    if (h.kind == HANDLE_FILE) return file_read(h.at, data, len);
    if (h.kind == HANDLE_PIPE_READ) return pipe_read(h.at, data, len);
    return -1;
}

int handle_read(process_t* p, int n, char* data, uint32_t len) {
    handle_t h = handle_use(p, n);
    handle_hold(h);
    int got = handle_get(p, h, data, len);
    handle_release(h);
    handle_drop(h);
    return got;
}

int handle_put(handle_t h, const char* data, uint32_t len) {
    int put = -1;
    if (h.kind == HANDLE_TERMINAL) {
        common_lock();
        for (uint32_t i = 0; i < len; i++) terminal_putchar(data[i]);
        common_unlock();
        put = (int)len;
    }
    if (h.kind == HANDLE_FILE) put = file_write(h.at, data, len);
    if (h.kind == HANDLE_PIPE_WRITE) put = pipe_write(h.at, data, len);
    return put;
}

int handle_write(process_t* p, int n, const char* data, uint32_t len) {
    handle_t h = handle_use(p, n);
    handle_hold(h);
    int put = handle_put(h, data, len);
    handle_release(h);
    handle_drop(h);
    return put;
}

int handle_read_byte(process_t* p) {
    if (p->handles[0].kind == HANDLE_TERMINAL) return wait_key(p);
    unsigned char c;
    return handle_read(p, 0, (char*)&c, 1) == 1 ? c : -1;
}
