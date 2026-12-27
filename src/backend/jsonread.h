/* jsonread.h — a text in JSON, read strictly: what is not JSON is refused (jsonread.c). */
#ifndef LAB_JSONREAD_H
#define LAB_JSONREAD_H

#include <stddef.h>

typedef struct json {
    char kind;  /* '{', '[', '"', '0' (a number), 't', 'f', 'n' */
    char *key;  /* in an object */
    char *text; /* of a string, without its escapes, or of a number as it is written */
    struct json **items;
    size_t count;
} json;

/* To free; NULL: it is no JSON, or an object has a key twice. */
json *json_read(const char *text);
/* the same, but an object may have a key twice: json_get gives the first (the program's step of `train` on files
 * names each file's upload_bytes, one after the other) */
json *json_read_repeats(const char *text);
void json_free(json *j);
/* NULL: there is none (j NULL is allowed) */
const json *json_at(const json *j, size_t i);
const json *json_get(const json *j, const char *key);
/* of a string or a number; "": it is none */
const char *json_text(const json *j);

#endif /* LAB_JSONREAD_H */
