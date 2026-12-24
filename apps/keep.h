/* A text file as a list of lines, for programs that keep small things: read whole, written whole. */
#ifndef KEEP_H
#define KEEP_H

#define KEEP_MAX  500
#define KEEP_LINE 100

static char kept[KEEP_MAX][KEEP_LINE];          /* in letters (letters.h); the file has UTF-8 */
static int keeps;
static char keep_text[KEEP_MAX * KEEP_LINE * 3];

/* 0, also if there is no file yet. -1 if it is more than fits here: it must not be written then. */
static int keep_load(const char* file, int longest) {
    int n = 0, got, fd = ao_open(file);
    keeps = 0;
    if (fd < 0) return 0;
    while (n < (int)sizeof keep_text - 1 && (got = ao_read(fd, keep_text + n, (uint32_t)((int)sizeof keep_text - 1 - n))) > 0) n += got;
    ao_close(fd);
    if (n >= (int)sizeof keep_text - 1) return -1;
    keep_text[n] = '\0';
    for (char* p = keep_text; *p; ) {
        char* end = p;
        while (*end && *end != '\n') end++;
        int more = *end, size = 0;
        *end = '\0';
        if (end > p && end[-1] == '\r') end[-1] = '\0';
        for (const char* c = p; *c; c++) size += (*c & 0xC0) != 0x80;
        if (size) {
            if (keeps == KEEP_MAX || size > longest) return -1;
            letters_from_utf8(kept[keeps++], KEEP_LINE, p);
        }
        p = end + (more != 0);
    }
    return 0;
}

static void keep_save(const char* file) {
    int n = 0;
    for (int i = 0; i < keeps; i++) {
        letters_to_utf8(keep_text + n, KEEP_LINE * 3, kept[i]);
        n += (int)ao_strlen(keep_text + n);
        keep_text[n++] = '\n';
    }
    if (ao_write_file(file, keep_text, (uint32_t)n) != 0) ui_message("This could not be saved: is the disk full?", "OK");
}

/* 1 if there was room. */
static int keep_add(int at, const char* text) {
    if (keeps == KEEP_MAX) { ui_message("The list is full.", "OK"); return 0; }
    for (int i = keeps++; i > at; i--) ao_strcpy(kept[i], kept[i - 1]);
    ao_strcpy(kept[at], text);
    return 1;
}

static void keep_remove(int at) {
    for (keeps--; at < keeps; at++) ao_strcpy(kept[at], kept[at + 1]);
}

#endif
