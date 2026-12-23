#ifndef NET_H
#define NET_H

#include "ao.h"

#define URL_MAX   1024
#define RAW_MAX   (1024 * 1024)         /* bytes of a page */

/* What ref means in the page at base, without the part after '#'. out has room for URL_MAX. 0, or -1: not a web address, or too long. */
int url_join(const char* base, const char* ref, char* out);

/* cookies.c. now: seconds since any fixed moment. cookies_set takes what follows "Set-Cookie:" in an answer from url.
 * cookies_for writes what a request for url says after "Cookie: " and returns its length; from: the page whose link or form it is, or "". */
void cookies_set(const char* url, const char* line, int now);
int cookies_for(const char* url, const char* from, int post, int now, char* out, int max);

/* Gets url, which becomes the address it was found at. from: the page whose link or form led here, or "". *data: what to send to it, or 0; becomes 0 if a redirect led to a page that does not want it. Returns the bytes in raw, or -1: *why says what is wrong. */
typedef struct { char type[32]; int status, whole; } reply_t;
int fetch(char* url, const char* from, const char** data, char* raw, reply_t* reply, int (*progress)(int bytes), const char** why);    /* progress: not 0 to stop */

#endif
