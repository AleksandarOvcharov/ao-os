/* Looking for text. */
#include "notepad.h"

static char wanted[128];

static int found_at(int p) { return !wanted[utf8_alike(text + p, wanted)]; }       /* in any case; the text ends with a 0 here */

/* Selects the next place after the cursor, or from the start again. */
void find_next(void) {
    if (!wanted[0]) { find(); return; }
    text[size] = '\0';
    for (int i = 0; i <= size; i++) {
        int p = (cursor + i) % (size + 1);
        if (!found_at(p)) continue;
        mark = p;
        cursor = p + (int)ao_strlen(wanted);
        goal = column(cursor);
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
