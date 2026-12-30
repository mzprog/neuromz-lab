/* text.h — a text that grows (text.c). */
#ifndef LAB_TEXT_H
#define LAB_TEXT_H

#include <stdarg.h>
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

/* *out: the text of printf's format, whole, in memory of its own (what it had is freed; an argument may not be it).
 * 0 = ok; -1 = there is no memory for it: *out is NULL. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
int lab_say(char **out, const char *format, ...);
int lab_vsay(char **out, const char *format, va_list args);
/* a text that may be NULL, as one: "" */
const char *lab_or_none(const char *s);

/* The text, kept until the program ends, and never changed: the same text gives the same one, so that what has it can
 * be copied and compared as it is (a job's tags in a lab_job). Any thread may ask. "" for "", and when there is no
 * memory for it. */
const char *lab_lasting(const char *s);

#endif /* LAB_TEXT_H */
