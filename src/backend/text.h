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
/* a copy of an array; NULL when there is no memory */
void *lab_copy_of(const void *p, size_t bytes);
/* the same of a text, into *out (what it had is not freed); 0 = no memory for it (one that is NULL is copied well) */
int lab_copy_text(char **out, const char *text);
/* (round 6a) a copy of count texts, each whole (NULL stays NULL); NULL: no memory, or none to copy */
char **lab_texts_copy(char *const *all, size_t count);
/* they are freed, and the array */
void lab_texts_free(char **all, size_t count);
/* a text that may be NULL, as one: "" */
const char *lab_or_none(const char *s);

/* The text, kept while something holds it, and never changed: while it is held, the same text gives the same one, so
 * that what has it can be copied and compared as it is (a job's tags in a lab_job). Each lab_hold is ended by one
 * lab_let_go (a copy of what holds one holds it again); the last one frees it. Any thread may ask. "" for "" and NULL,
 * and when there is no memory for it; lab_let_go takes that too, and any text that is not held (a fixed word), which
 * it leaves as it is. */
const char *lab_hold(const char *s);
void lab_let_go(const char *s);
/* *slot holds s now, and no longer what it held (NULL: nothing) */
void lab_held_set(const char **slot, const char *s);
/* how many texts are held (the tests': that what is not needed is freed) */
size_t lab_held_count(void);

#endif /* LAB_TEXT_H */
