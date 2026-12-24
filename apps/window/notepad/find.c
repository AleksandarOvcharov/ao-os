/* Looking for text. */
#include "notepad.h"

static char wanted[128];

static int small(char c) {                  /* capitals count as the small letters */
    unsigned char u = (unsigned char)c;
    return (u >= 'A' && u <= 'Z') || (u >= 0xC0 && u < 0xE0) ? u + 32 : u == 0xA8 ? 0xB8 : u;
}

static int found_at(int p) {
    int n = 0;
    while (wanted[n] && p + n < size && small(text[p + n]) == small(wanted[n])) n++;
    return !wanted[n];
}

/* Selects the next place after the cursor, or from the start again. */
void find_next(void) {
    if (!wanted[0]) { find(); return; }
    for (int i = 0; i <= size; i++) {
        int p = (cursor + i) % (size + 1);
        if (!found_at(p)) continue;
        mark = p;
        cursor = p + (int)ao_strlen(wanted);
        goal = cursor - line_start(cursor);
        follow();
        return;
    }
    ui_message("It is not in the text.", "OK");
}

void find(void) {
    int from = sel_from(), n = sel_to() - from;
    if (n && n < (int)sizeof wanted && line_end(from) >= from + n) {        /* what is selected, if it is on one line */
        for (int i = 0; i < n; i++) wanted[i] = text[from + i];
        wanted[n] = '\0';
    }
    if (ui_ask("Find:", wanted, sizeof wanted) && wanted[0]) find_next();
}
