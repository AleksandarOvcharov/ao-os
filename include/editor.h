#ifndef EDITOR_H
#define EDITOR_H

#define EDITOR_BUFFER_SIZE (2 * 262144 + 1)  // the largest ramfs file, also when its letters take two bytes as UTF-8, and the final NUL

void editor_open(const char* filename);

#endif
