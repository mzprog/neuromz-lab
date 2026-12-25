/* text.h — a text that grows (text.c). */
#ifndef LAB_TEXT_H
#define LAB_TEXT_H

#include <stddef.h>

/* One that is all 0 is empty. */
typedef struct lab_text {
    char *s; /* NULL: it is empty */
    size_t n, room;
    int is_broken; /* there was no memory for all of it */
} lab_text;

void lab_text_add(lab_text *t, const char *s, size_t n);
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void lab_text_say(lab_text *t, const char *format, ...);
/* what it has; "": nothing */
const char *lab_text_of(const lab_text *t);
void lab_text_free(lab_text *t);

#endif /* LAB_TEXT_H */
