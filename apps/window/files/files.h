#ifndef FILES_H
#define FILES_H

/* files.aob: main.c has the window, tree.c copies and deletes. */

#include "aoui.h"

extern char cwd[256];                   /* the folder that is shown */

/* tree.c. All give 0, or -1 at the first problem. copy_tree() and delete_tree() take whole paths and leave the
 * current folder anywhere: the caller goes back to cwd. depth: 0 */
int copy_file(const char* from, const char* to);        /* -1: and there is no copy */
int copy_tree(const char* from, const char* to, int depth);
int delete_tree(const char* path, int depth);
/* And these 0 for no */
int is_folder(const char* path);
int is_there(const char* path);
int join(char* out, const char* folder, const char* name);      /* folder/name into out[256]. 0: too long */

#endif
