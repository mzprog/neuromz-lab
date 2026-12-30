/* check.h — whether a model can be made as a command says, and how large it would be: by the NeuroMZ library, which
 * decides that for the neuromz program and for a server, too (check.c). */
#ifndef LAB_CHECK_H
#define LAB_CHECK_H

#include "command.h"
#include "status.h"

/* what the last check read of a text's characters: a long one is not read for each */
typedef struct lab_known_text {
    const char *path;           /* the file, whole, held (lab_hold); NULL is "" */
    const char *rules;          /* the options that say how it is read, all of them: the same (NULL is "") */
    long long size, changed;    /* what the file was then */
    int64_t vocabulary;         /* how many characters it has; 0: nothing is known */
    int has_newline, is_items;  /* a line break is one of them; and each line is a text of its own */
} lab_known_text;

typedef struct lab_checked {
    int is_valid;
    int part;        /* what in the command is wrong, a LAB_PART_..., */
    char *error;     /* and why, whole; NULL: nothing (to free: lab_checked_free) */
    int64_t outputs; /* when the outputs of a text model are not its vocabulary: how many it needs; else 0 */
    int is_taken;    /* a file of the model's name is there, on this computer */
    /* Of a valid one: */
    long long params;     /* -1: not known, */
    char uncounted[200];  /* and why */
    long long weights;    /* the bytes of its parameters; -1: not known */
    long long training;   /* the bytes that training takes besides, in batches of `batch`; -1: not known */
    int64_t batch;
    lab_fact *settings;   /* those stored with it, the defaults among them; to free */
    size_t setting_count;
} lab_checked;

/* Its texts and settings: free them. */
void lab_checked_free(lab_checked *c);

/* what it holds, let go (it is all 0 then) */
void lab_known_text_free(lab_known_text *k);

/* It takes milliseconds, or up to some seconds for a model of a hundred million parameters. *known may be all 0. */
void lab_check_run(const lab_wish *w, lab_known_text *known, lab_checked *out); /* (*out is made new) */

#endif /* LAB_CHECK_H */
