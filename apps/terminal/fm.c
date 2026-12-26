/* fm.aob: a file manager. Up/Down or the wheel: move. Enter or click: open. Backspace: the folder above.
 * D: delete (asks first). Q: quit. */
#include "ao.h"
#include "cp1251.h"

#define MAX_FILES 512
#define TEXT_MAX 65536

#define NORMAL 0x07     /* light grey on black */
#define BAR    0x1F     /* white on blue */
#define CHOSEN 0x70     /* black on light grey */
#define FOLDER 0x0B     /* light cyan */

static ao_dirent_t files[MAX_FILES];
static int count, at, top, cols, rows;
static char text[TEXT_MAX + 1];

static void row_text(int row, const char* s, uint8_t color) {
    for (int x = 0; x < cols; x++) {
        uint32_t c = ' ';
        if (*s) s += utf8_next(s, UTF8_MAX, &c);
        ao_put_cell(row, x, c == '\t' || c == '\r' ? ' ' : c, color);
    }
}

static void load(void) {
    count = 0;
    for (;;) {
        int n = ao_readdir_n((uint32_t)count, files + count, MAX_FILES - count < 64 ? MAX_FILES - count : 64);
        if (n <= 0) break;
        count += n;
        if (count == MAX_FILES) break;
    }
    if (at >= count) at = count ? count - 1 : 0;
}

static void draw(const char* status) {
    char line[256] = " ";
    ao_getcwd(line + 1, sizeof line - 1);
    row_text(0, line, BAR);
    int height = rows - 2;
    if (at < top) top = at;
    if (at >= top + height) top = at - height + 1;
    for (int y = 0; y < height; y++) {
        int i = top + y;
        if (i >= count) { row_text(y + 1, i == 0 ? " (empty)" : "", NORMAL); continue; }
        int n = 1;
        line[0] = ' ';
        int size = utf8_bytes(files[i].name, (int)ao_strlen(files[i].name), 39);
        ao_memcpy(line + 1, files[i].name, (size_t)size);
        n += size;
        for (int k = utf8_count(line, n); k < 40; k++) line[n++] = ' ';
        line[n++] = ' ';
        if (files[i].is_dir) ao_strcpy(line + n, "<DIR>");
        else ao_itoa((int)files[i].size, line + n);
        row_text(y + 1, line, i == at ? CHOSEN : files[i].is_dir ? FOLDER : NORMAL);
    }
    row_text(rows - 1, status, BAR);
}

/* The file, a screen at a time. */
static void view(const char* name) {
    int fd = ao_open(name), size = 0, n, old;
    if (fd < 0) return;
    while (size < TEXT_MAX && (n = ao_read(fd, text + size, TEXT_MAX - size)) > 0) size += n;
    ao_close(fd);
    if (size == TEXT_MAX) size -= utf8_unfinished(text, size);
    if ((n = text_from_file(text, size, TEXT_MAX, &old)) >= 0) size = n;
    text[size] = '\0';

    int first = 0;                          /* where the top line starts */
    for (;;) {
        row_text(0, name, BAR);
        int p = first;
        for (int y = 1; y < rows - 1; y++) {
            char line[1024];
            int len = 0;
            while (p < size && text[p] != '\n') { if (len < 1023) line[len++] = text[p]; p++; }
            if (p < size) p++;
            line[len] = '\0';
            row_text(y, line, NORMAL);
        }
        row_text(rows - 1, " Up/Down: scroll   Q: back", BAR);

        int key = ao_getchar();
        if (key_latin(key) == 'q' || key == '\b') return;
        if (key == AO_KEY_DOWN || key == ' ') {
            int q = first;
            while (q < size && text[q] != '\n') q++;
            if (q + 1 < size) first = q + 1;
        }
        if (key == AO_KEY_UP && first > 0) {
            first--;                        /* onto the newline before */
            while (first > 0 && text[first - 1] != '\n') first--;
        }
    }
}

static int is_program(const char* name) {
    size_t n = ao_strlen(name);
    return n > 4 && ao_strcmp(name + n - 4, ".aob") == 0;
}

static const char* open_chosen(void) {
    if (!count) return 0;
    if (files[at].is_dir) {
        if (ao_chdir(files[at].name) == 0) { at = top = 0; load(); }
    } else if (is_program(files[at].name)) {
        return " A program: quit (Q) and type its name";
    } else {
        view(files[at].name);
    }
    return 0;
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    ao_term_size(&cols, &rows);
    if (cols > 255) cols = 255;
    ao_clear();
    load();
    const char* help = " Enter: open   Backspace: up   D: delete   Q: quit";
    const char* status = help;

    for (;;) {
        draw(status);
        status = help;
        int key;
        ao_mouse_event_t m;
        for (;;) {                          /* the keyboard or the mouse, whichever first */
            key = ao_getkey();
            if (key) break;
            if (ao_mouse_event(&m) == 1) {
                if (m.type == AO_MOUSE_WHEEL) { key = m.button > 0 ? AO_KEY_DOWN : AO_KEY_UP; break; }
                if (m.type == AO_MOUSE_PRESSED && m.button == AO_MOUSE_LEFT && m.row >= 1 && m.row < rows - 1
                    && top + m.row - 1 < count) {
                    at = top + m.row - 1;
                    key = '\n';
                    break;
                }
                continue;
            }
            ao_sleep_ticks(2);
        }

        if (key_latin(key) == 'q') break;
        if (key == AO_KEY_UP && at > 0) at--;
        if (key == AO_KEY_DOWN && at < count - 1) at++;
        if (key == '\n') { const char* why = open_chosen(); if (why) status = why; }
        if (key == '\b' && ao_chdir("..") == 0) { at = top = 0; load(); }
        if ((key_latin(key) == 'd') && count) {
            draw(" Delete the chosen one? Y: yes, any other key: no");
            int answer = ao_getchar();
            if (key_latin(answer) == 'y') {
                if (ao_unlink(files[at].name) != 0) status = " Could not delete it";
                load();
            }
        }
    }
    ao_clear();
    ao_exit(0);
}
