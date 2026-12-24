/* conffile.h — the format of the client configuration: lines, sections and keys, as the neuromz program takes them
 * apart (conffile.c). What the keys mean is in config.c. */
#ifndef LAB_CONFFILE_H
#define LAB_CONFFILE_H

#include <stddef.h>

/* where a function writes what went wrong */
typedef struct lab_message {
    char *text;
    size_t size;
} lab_message;

/* a file being read, line by line; a line longer than the buffer comes in pieces, as with fgets */
typedef struct lab_conffile {
    const char *path, *text;
    size_t at, next;  /* in the text: the line read last begins at `at` and ends at `next` (with its "\n") */
    int number;       /* of that line, from 1 */
    char section[64]; /* it is in this one; "": above the profiles */
    char *key, *value; /* in line */
    char line[1024];
} lab_conffile;

typedef enum lab_conf_item {
    LAB_CONF_BROKEN = -1, /* the file is not well-formed */
    LAB_CONF_END = 0,
    LAB_CONF_SECTION, /* a [section] line; value is its name, as written */
    LAB_CONF_KEY      /* key and value are set */
} lab_conf_item;

/* Write the text and return -1. */
int lab_fail(lab_message *m, const char *fmt, ...);
/* the same after "PATH:LINE: " */
int lab_fail_at(lab_message *m, const lab_conffile *f, const char *what);

/* Begin to read this text of the file at path; both are used until the end. */
void lab_conf_begin(lab_conffile *f, const char *path, const char *text);
/* the next line, trimmed; NULL at the end */
char *lab_conf_line(lab_conffile *f);
/* Take "KEY = VALUE" apart, into f->key and f->value; 0 = ok, -1 = it has no "=". */
int lab_conf_split(lab_conffile *f, char *line);
/* the next [section] or key; comments and empty lines are passed over */
lab_conf_item lab_conf_next(lab_conffile *f, lab_message *m);

#endif /* LAB_CONFFILE_H */
