/* Opening and saving. */
#include "notepad.h"
#include "cp1251.h"

char name[256];
static int old;                     /* the file was not UTF-8 but in the page of cp1251.h, and is saved like that */
static char encoded[TEXT_MAX];

/* The file's name in the window's title and so on the taskbar. */
static void show_name(void) {
    char title[64] = "Notepad";
    const char* file = name;
    for (const char* p = name; *p; p++) if (*p == '/') file = p + 1;
    int n = utf8_cut(file, 53);
    if (n) { ao_memcpy(title, file, (size_t)n); ao_strcpy(title + n, " - Notepad"); }
    ao_window_title(title);
}

void empty(void) {
    size = cursor = mark = top = left = goal = dirty = old = 0;
    text[0] = name[0] = '\0';
    forget_changes();
    show_name();
}

void load(const char* file) {
    int fd = ao_open(file), n = 0, got;
    if (fd < 0) { ui_message("The file cannot be opened.", "OK"); return; }
    empty();
    while (n <= TEXT_MAX && (got = ao_read(fd, text + n, (uint32_t)(TEXT_MAX + 1 - n))) > 0) n += got;
    ao_close(fd);
    const char* why = n > TEXT_MAX ? "The file is too big (over 512 KB)." : 0;
    for (int i = 0; i < n && !why; i++) if (!text[i]) why = "This is not a text file.";
    if (why) { ui_message(why, "OK"); return; }
    n = text_from_file(text, n, TEXT_MAX, &old);
    if (n < 0) { old = 0; ui_message("The file is too big (over 512 KB) as UTF-8.", "OK"); return; }
    size = n;
    ao_strcpy(name, file);
    show_name();
}

/* 1 if the text is in the file now. */
int save(int ask_name) {
    char file[256];
    ao_strcpy(file, name);
    if (ask_name || !name[0]) {
        if (!ui_ask("Save as:", file, sizeof file)) return 0;
        int fd = ao_strcmp(file, name) != 0 ? ao_open(file) : -1;
        if (fd >= 0) {
            ao_close(fd);
            if (ui_message("This file exists. Replace it?", "Yes|No") != 0) return 0;
        }
    }
    int length = old ? cp1251_from_utf8(text, size, encoded) : -1;       /* -1 also if it has other characters now: UTF-8, then */
    if (ao_write_file(file, length < 0 ? text : encoded, (uint32_t)(length < 0 ? size : length)) != 0) { ui_message("The file could not be saved.\nThe text is still here.", "OK"); return 0; }
    ao_strcpy(name, file);
    show_name();
    dirty = 0;
    return 1;
}

/* 1 if the text may go: it is saved, or the user does not want it. */
int may_lose(void) {
    if (!dirty) return 1;
    int answer = ui_message("Save the changes?", "Yes|No|Cancel");
    return answer == 1 || (answer == 0 && save(0));
}
