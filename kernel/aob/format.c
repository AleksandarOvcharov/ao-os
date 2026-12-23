/* Whether the header of an .aob makes sense. A program file can come from anywhere: everything the loader
 * counts with is checked here, before anything is loaded. */
#include "aob.h"

const char* aob_check(const aob_header_t* h) {
    if (h->magic != AOB_MAGIC) return "Not an AOB file";
    if (h->version != 1 && h->version != 2) return "Unsupported AOB version";
    for (unsigned i = 0; i < sizeof h->name && h->name[i]; i++)
        if ((unsigned char)h->name[i] < ' ') return "Invalid AOB header";       /* it is printed */

    uint64_t memory = (uint64_t)h->code_size + h->bss_size, text = h->version == 1 ? 0 : h->text_size;
    if (memory > AOB_MAX_IMAGE) return "AOB image too big";
    if (h->code_size == 0 || h->entry_point >= h->code_size || text % 4096 || text > (memory + 4095) / 4096 * 4096 ||
        (text && h->entry_point >= text)) return "Invalid AOB header";
    return 0;
}
