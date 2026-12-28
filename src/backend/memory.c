/* memory.c — giving freed memory back to the system. */
#include "memory.h"

#include <stdlib.h> /* (it says whether this is glibc) */
#if defined(__GLIBC__)
#include <malloc.h>
#endif

void lab_give_back_memory(void) {
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
}
