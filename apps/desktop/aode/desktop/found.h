#ifndef AODE_FOUND_H
#define AODE_FOUND_H

/* What the menu's search looks through: found.c reads it from the disk */

#define MAX_PROGRAMS 100
#define MAX_NAME 28                     /* with ".aob" */
extern char programs[MAX_PROGRAMS][MAX_NAME + 1];       /* "snake.aob", sorted */
extern int program_count;

#define MAX_FILES_FOUND 250
#define MAX_PATH 128
/* What else the disk has, as "/folder/name" */
typedef struct { char path[MAX_PATH]; int folder; } found_t;
extern found_t files[MAX_FILES_FOUND];
extern int file_count;

void read_programs(void);
int  read_files(void);                  /* 0: the disk is busy */
int  begins(const char* s, const char* part);           /* in any case */
int  has(const char* s, const char* part);
const char* last_name(const char* path);
void short_name(char out[MAX_NAME + 1], int program);   /* without ".aob" */
const char* opener(int file);           /* the program that opens a file or folder. A program: itself, 0 */

#endif
