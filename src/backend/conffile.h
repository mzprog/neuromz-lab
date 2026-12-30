/* conffile.h — the format of the client configuration: lines, sections and keys, as the neuromz program takes them
 * apart (conffile.c). What the keys mean is in config.c. */
#ifndef LAB_CONFFILE_H
#define LAB_CONFFILE_H

#include <neuromz_client.h>
#include <stddef.h>
#include <stdint.h>

/* where a function writes what went wrong */
/* What is wrong with the file, for a user who never saw it: no path, no line numbers, none of the program's words. Its
 * texts are whole, in memory of their own (NULL is ""): lab_fault_free frees them. (Round 5c: text[1024], why[200],
 * and a longer line could not be corrected.) */
typedef struct lab_fault {
    int64_t line; /* the line to correct, from 1; 0: it is not about a line */
    char *text;   /* that line */
    char *why;    /* "": nothing is wrong */
} lab_fault;

/* its texts freed, and f all 0 */
void lab_fault_free(lab_fault *f);
/* *to: a copy of *from (what was in *to is not freed); 0 = ok; -1 = no memory (*to is all 0) */
int lab_fault_copy(lab_fault *to, const lab_fault *from);

typedef struct lab_message {
    char *text;       /* as the neuromz program says it, whole, to free (lab_message_give); NULL: nothing is said, or
                       * there was no memory to say it (round 5c: a buffer of the caller's size, which cut it) */
    lab_fault *fault; /* NULL: not wanted */
} lab_message;

/* Returns failed. If it failed, *out has m's text (what was there is freed; NULL: no memory to say it); else, or with
 * out NULL, the text is freed. m's text is NULL after it. */
int lab_message_give(lab_message *m, char **out, int failed);

/* a file being read, line by line, by the layer's reader (nmzc_conf_line_next), each line whole */
typedef struct lab_conffile {
    const char *path, *text;
    size_t at, next;  /* in the text: the line read last begins at `at` and ends at `next` (with its "\n") */
    int64_t number;   /* of that line, from 1 */
    const char *section; /* it is in this one, whole (the layer's, until the next line); "": above the profiles (round
                          * 5c: section[64]) */
    char *key, *value; /* in the layer's line */
    char *line;        /* the line, whole, as the layer has it: key and value are in it */
    nmzc_conf_line read; /* (the layer's) */
    int kind;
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
/* Say in m's fault why, and which line it is (f: the one read last; NULL: none), and return -1. */
int lab_blame(lab_message *m, const lab_conffile *f, const char *fmt, ...);
/* how long the line read last is in the text, without its end */
size_t lab_conf_length(const lab_conffile *f);

/* Begin to read this text of the file at path; both are used until the end. f is all 0 the first time, or was begun
 * before. */
void lab_conf_begin(lab_conffile *f, const char *path, const char *text);
/* It is not read further: what the layer holds of a long line goes. (It may be begun again.) */
void lab_conf_end(lab_conffile *f);
/* the next line, trimmed; NULL at the end */
char *lab_conf_line(lab_conffile *f);
/* Take "KEY = VALUE" apart, into f->key and f->value; 0 = ok, -1 = it has no "=". */
int lab_conf_split(lab_conffile *f, char *line);
/* the next [section] or key; comments and empty lines are passed over */
lab_conf_item lab_conf_next(lab_conffile *f, lab_message *m);

#endif /* LAB_CONFFILE_H */
