#ifndef EDITOR_H
#define EDITOR_H

#define EDITOR_BUFFER_SIZE 16385  // FS_MAX_FILESIZE + 1: any file can be opened

void editor_open(const char* filename);

#endif
