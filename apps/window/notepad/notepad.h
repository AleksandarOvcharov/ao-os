#ifndef NOTEPAD_H
#define NOTEPAD_H

#include "aoui.h"

#define TEXT_MAX (512 * 1024)       /* the largest file on a live system, also when its letters take two bytes as UTF-8 */
#define TOP 58                      /* the buttons and the file's name */
#define PAD 4

/* text.c. The text is UTF-8; places in it are bytes, between two characters. */
extern char text[TEXT_MAX + 1];
extern int size, cursor, dirty;
extern int mark;                    /* the text from here to the cursor is selected */
extern int top, left;               /* the first line and column shown */
extern int goal;                    /* the column Up and Down try to keep */
int rows(void);
int cols(void);
int line_start(int p);
int line_end(int p);
int column(int p);                  /* how many characters its line has before it */
int sel_from(void);
int sel_to(void);
int start_of(int n);
int line_of(int p);
void put_cursor(int line, int col);
void follow(void);

/* draw.c */
extern ui_button_t buttons[5];
extern int nbuttons;
void draw(void);

/* file.c */
extern char name[256];
void empty(void);
void load(const char* file);
int save(int ask_name);
int may_lose(void);

/* edit.c */
int copy(void);
void edit_key(int key);
void forget_changes(void);          /* there is nothing to undo in another file */

/* find.c */
void find(void);
void find_next(void);

#endif
