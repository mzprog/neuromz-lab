/* memory.h — giving freed memory back to the system (memory.c). */
#ifndef LAB_MEMORY_H
#define LAB_MEMORY_H

/* After much is freed (the monitor of a plan left, a page freed): what the allocator keeps of it goes back to the
 * system, where it can (malloc_trim on glibc; nothing elsewhere). */
void lab_give_back_memory(void);

#endif /* LAB_MEMORY_H */
