/* Reading files. */
#include "ext4_internal.h"

static int find_file(const char* name, inode_t* node) {
    uint32_t number;
    return path_find(name, &number, node) == 0 && (node->mode & MODE_KIND) == MODE_FILE && inode_may(node, MAY_READ) ? 0 : -1;
}

int ext4_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    inode_t node;
    if (find_file(name, &node) != 0) return -1;
    *size = node.size > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)node.size;     /* tells the caller the file exists, even if reading fails */
    return node.size > max_size ? -1 : inode_data(&node, 0, buffer, *size);
}

int ext4_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    inode_t node;
    if (find_file(name, &node) != 0) return -1;
    if (offset >= node.size) return 0;
    if (len > node.size - offset) len = (uint32_t)(node.size - offset);
    return inode_data(&node, offset, buffer, len) == 0 ? (int)len : -1;
}
