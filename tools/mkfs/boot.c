/* The boot sector. */
#include "mkfs.h"

/* mkfs.fat-style "not a bootable disk" real-mode stub. `msg_addr` is where the
 * message ends up in memory (0x7C00 + offset in the sector). */
static size_t boot_stub(uint8_t* out, uint16_t msg_addr) {
    static const uint8_t code[] = {
        0x0E, 0x1F,                    /* push cs; pop ds              */
        0xBE, 0, 0,                    /* mov si, msg   (patched)      */
        0xAC,                          /* lodsb                        */
        0x22, 0xC0,                    /* and al, al                   */
        0x74, 0x0B,                    /* jz  wait                     */
        0x56,                          /* push si                      */
        0xB4, 0x0E,                    /* mov ah, 0x0E                 */
        0xBB, 0x07, 0x00,              /* mov bx, 7                    */
        0xCD, 0x10,                    /* int 0x10                     */
        0x5E,                          /* pop si                       */
        0xEB, 0xF0,                    /* jmp lodsb                    */
        0x32, 0xE4,                    /* wait: xor ah, ah             */
        0xCD, 0x16,                    /* int 0x16                     */
        0xCD, 0x19,                    /* int 0x19                     */
        0xEB, 0xFE                     /* jmp $                        */
    };
    static const char msg[] = "\r\nThis is not a bootable disk. Insert a bootable disk and press a key.\r\n";
    memcpy(out, code, sizeof(code));
    uint16_t addr = (uint16_t)(msg_addr + sizeof(code));
    put16(out + 3, addr);
    memcpy(out + sizeof(code), msg, sizeof(msg));
    return sizeof(code) + sizeof(msg);
}

void build_boot_sector(const layout_t* l, uint8_t* b, const char* label, uint32_t volid) {
    memset(b, 0, SS);
    b[0] = 0xEB; b[1] = l->type == 32 ? 0x58 : 0x3C; b[2] = 0x90;
    memcpy(b + 3, "AOMKFS  ", 8);
    put16(b + 11, SS);
    b[13] = (uint8_t)l->spc;
    put16(b + 14, (uint16_t)l->reserved);
    b[16] = (uint8_t)l->nfats;
    put16(b + 17, (uint16_t)l->root_entries);
    if (l->total < 65536 && l->type != 32) put16(b + 19, (uint16_t)l->total);
    else put32(b + 32, l->total);
    b[21] = l->media;
    if (l->type != 32) put16(b + 22, (uint16_t)l->fat_sectors);
    put16(b + 24, l->spt);
    put16(b + 26, l->heads);
    put32(b + 28, 0);                          /* hidden sectors */

    char lab[11]; memset(lab, ' ', sizeof(lab));
    if (label) for (int i = 0; i < 11 && label[i]; i++) lab[i] = (label[i] >= 'a' && label[i] <= 'z') ? (char)(label[i] - 32) : label[i];
    if (!label) memcpy(lab, "NO NAME    ", 11);

    uint8_t drive = l->media == 0xF0 ? 0x00 : 0x80;
    size_t stub_off;
    if (l->type == 32) {
        put32(b + 36, l->fat_sectors);
        put16(b + 40, 0);                      /* flags: mirror FATs */
        put16(b + 42, 0);                      /* version 0.0 */
        put32(b + 44, 2);                      /* root cluster */
        put16(b + 48, (uint16_t)l->fsinfo);
        put16(b + 50, (uint16_t)l->backup);
        b[64] = drive; b[66] = 0x29;
        put32(b + 67, volid);
        memcpy(b + 71, lab, 11);
        memcpy(b + 82, "FAT32   ", 8);
        stub_off = 90;
    } else {
        b[36] = drive; b[38] = 0x29;
        put32(b + 39, volid);
        memcpy(b + 43, lab, 11);
        memcpy(b + 54, l->type == 16 ? "FAT16   " : "FAT12   ", 8);
        stub_off = 62;
    }
    boot_stub(b + stub_off, (uint16_t)(0x7C00 + stub_off));
    b[510] = 0x55; b[511] = 0xAA;
}
