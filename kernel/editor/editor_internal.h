#ifndef EDITOR_INTERNAL_H
#define EDITOR_INTERNAL_H

/* Private to kernel/editor/. */

#include "editor.h"

typedef struct {
    int size, cursor;
    int cols;                       /* a longer line goes on in the next row */
    int top;                        /* where the first row on the screen starts */
    int goal;                       /* the column Up and Down try to keep */
    int old;                        /* the file was not UTF-8 but in the code page before it (cp1251.h), and is saved like that */
    const char* status;
    char text[EDITOR_BUFFER_SIZE];
} editor_t;

/* text.c. Places are offsets in the text, which is UTF-8, in bytes. The cursor is at the start of a character. */
int edit_cell(char c, int col);             /* how many cells c takes in this column; 0: it goes on with a character */
int edit_next_row(const editor_t* e, int row);      /* where the row after this one starts, or -1 */
int edit_row(const editor_t* e, int p);             /* where the row with p starts */
int edit_column(const editor_t* e, int p);          /* of p in its row */
int edit_key(editor_t* e, int key, int rows);     /* 1 if it changed the text */
void edit_follow(editor_t* e, int rows);            /* scrolls until the cursor is on one of rows rows */

#endif
