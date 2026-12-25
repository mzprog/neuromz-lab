/* names.h — a set of names: those that are selected in a table, or open there (names.c). */
#ifndef LAB_NAMES_H
#define LAB_NAMES_H

#include <stddef.h>

/* sorted; all 0 is an empty one */
typedef struct lab_names {
    char **all;
    size_t count, room;
} lab_names;

int lab_names_has(const lab_names *s, const char *name);
/* Put it in, or (in 0) take it out. (Without memory for it, it stays out.) */
void lab_names_set(lab_names *s, const char *name, int in);
/* Take out all of them, and free what they need. */
void lab_names_clear(lab_names *s);

#endif /* LAB_NAMES_H */
