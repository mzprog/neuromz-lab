/* library.h — the NeuroMZ library, by one thread at a time (library.c): how much memory it may take is one number for
 * the whole program. */
#ifndef LAB_LIBRARY_H
#define LAB_LIBRARY_H

/* before the first use; 0 = ok */
int lab_library_init(void);
void lab_library_lock(void);
void lab_library_unlock(void);
/* A long training has the library: let those that wait for it use it now, and go on when they are done. */
void lab_library_yield(void);

#endif /* LAB_LIBRARY_H */
