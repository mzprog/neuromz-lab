/* json.h — a text in JSON, indented by two spaces (json.c). */
#ifndef LAB_JSON_H
#define LAB_JSON_H

#include "text.h"

/* One that is all 0 is empty. */
typedef struct lab_json {
    lab_text out;
    int depth;      /* so many arrays and objects are open */
    int has_one;    /* there is something before the next one, in the innermost of them */
    int is_value;   /* a key was written: what comes next is its value */
} lab_json;

/* It is the value of a key at this depth in another text: lab_json_raw() puts it there. */
void lab_json_begin_value(lab_json *j, int depth);
/* '[' or '{', and the end of the innermost one: ']' or '}' */
void lab_json_open(lab_json *j, char bracket);
void lab_json_close(lab_json *j, char bracket);
void lab_json_key(lab_json *j, const char *key);
/* A text; a byte that is none of a character becomes U+FFFD, as where it shows. */
void lab_json_string(lab_json *j, const char *text);
/* the number that this text is, in its own digits; a text that is none stays a text */
void lab_json_number(lab_json *j, const char *text);
void lab_json_unsigned(lab_json *j, unsigned long long n);
void lab_json_bool(lab_json *j, int is_true);
void lab_json_null(lab_json *j);
/* a value that is written already */
void lab_json_raw(lab_json *j, const char *value);

#endif /* LAB_JSON_H */
