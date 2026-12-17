#ifndef EDITOR_H
#define EDITOR_H

#define EDITOR_BUFFER_SIZE 262145  // 256 KiB of text (the largest ramfs file) and the final NUL

void editor_open(const char* filename);

#endif
