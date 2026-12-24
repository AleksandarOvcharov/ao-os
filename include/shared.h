#ifndef SHARED_H
#define SHARED_H

#include <stdint.h>

/* Memory with a name, for several programs. It is there from the first that opens it to the last that ends. */
int shared_open(const char* name, uint64_t size);       /* its number, with one more user; -1 */
uint64_t shared_page(int at, uint64_t offset);          /* in the computer's memory */
void shared_drop(int at);

#endif
