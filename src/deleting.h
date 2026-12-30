/* deleting.h — a delete of models, saved versions or datasets, wherever it is asked for (deleting.c): first the
 * server's list of what it deletes and how much space that really frees (the neuromz program's command with
 * --dry-run), then Lab's own dialog with it, then the command with --yes (round 5e). */
#ifndef LAB_DELETING_H
#define LAB_DELETING_H

#include "backend/change.h"
#include "backend/status.h"
#include "changer.h"

/* It has ended: error NULL, it went well; d is what it deleted (and, after a failure, what it did before that). */
typedef void (*lab_deleted_fn)(void *user, const char *error, const lab_deletion *d);

typedef struct lab_deleting {
    lab_changer *changer;
    lab_change_kind kind;
    char *names;   /* one in each line (none for LAB_CHANGE_TRUNCATE), whole */
    char *project; /* where they are; "": the project in use */
    char *what;    /* what the question names: "the dataset a", "3 saved versions", "the datasets that trained m" */
    lab_deleted_fn done;
    void *user;
    /* (optional, set after lab_deleting_start) what the bar says while it deletes, whole (NULL: "Deleting…"), and what
     * the page does when the user has agreed, just before */
    char *working;
    void (*starts)(void *user);
} lab_deleting;

/* Ask the server for its list, show it, and delete when the user agrees; nothing else is changed meanwhile. */
void lab_deleting_start(lab_deleting *x, lab_changer *changer, lab_change_kind kind, const char *names,
                        const char *project, const char *what, lab_deleted_fn done, void *user);
void lab_deleting_free(lab_deleting *x);

/* What it freed, after what was deleted: ", 2.5 KiB freed"; "" when the server cannot tell. */
void lab_deleting_freed(const lab_deletion *d, char *out, size_t n);
/* `name` is among those it deleted */
int lab_deleting_took(const lab_deletion *d, const char *name);

#endif /* LAB_DELETING_H */
