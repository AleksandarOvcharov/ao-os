#ifndef NET_H
#define NET_H

#include "ao.h"

#define URL_MAX   1024
#define RAW_MAX   (1024 * 1024)         /* bytes of a page */

/* What ref means in the page at base, without the part after '#'. out has room for URL_MAX. 0, or -1: not a web address, or too long. */
int url_join(const char* base, const char* ref, char* out);

/* Gets url, which becomes the address it was found at. *data: what to send to it, or 0; becomes 0 if a redirect led to a page that does not want it. Returns the bytes in raw, or -1: *why says what is wrong. */
typedef struct { char type[32]; int status, whole; } reply_t;
int fetch(char* url, const char** data, char* raw, reply_t* reply, int (*progress)(int bytes), const char** why);    /* progress: not 0 to stop */

#endif
