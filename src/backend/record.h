/* record.h — all that is known of a run, as JSON: what it was given, its options and what came of it (record.c). It
 * does not change any more once the run is over, so any thread can write it then. */
#ifndef LAB_RECORD_H
#define LAB_RECORD_H

#include "running.h"

typedef struct lab_record lab_record;

/* A run begins with the program's command `line`. NULL: no memory. */
lab_record *lab_record_new(const lab_running *r, const char *line);
/* The same record once more; each one is freed. */
lab_record *lab_record_share(lab_record *k);
void lab_record_free(lab_record *k); /* (NULL is allowed) */
/* of a chat: what the user said, and all that was said, as lists in JSON */
void lab_record_hear(lab_record *k, const char *said, const char *messages);
/* The run is over; error NULL: it went well. It takes what is in *r, which is empty then. */
void lab_record_end(lab_record *k, const char *error, lab_result *r);
int lab_record_has_images(const lab_record *k);

/* what is to be written: the records in this order, their images into the folder ("": there are none) */
typedef struct lab_export {
    lab_record **all;
    size_t count;
    char *text;      /* written as it is, in place of the records, if not NULL (malloc'd; freed with it) */
    char *folder;    /* for the images, whole (malloc'd; freed with it); NULL: none */
    char *file;      /* for the text, whole (the same); NULL: it goes into no file */
} lab_export;

/* Do it. 0 = ok: *text is to free; -1 = *err says why not (whole, to free). */
int lab_export_run(const lab_export *x, char **text, char **err);
/* frees *x, too, and its records */
void lab_export_free(lab_export *x);

#endif /* LAB_RECORD_H */
