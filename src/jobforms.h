/* jobforms.h — the dialogs about jobs: which finished ones are deleted, where the output of one is saved, and a new
 * batch (jobforms.c). */
#ifndef LAB_JOBFORMS_H
#define LAB_JOBFORMS_H

#include "changer.h"

/* which jobs `jobs prune` deletes: of the project in use, or of all that the user sees */
typedef struct lab_prune {
    lab_changer *changer;
    char state[16];                      /* "": any */
    char *model, *tag;                   /* whole, as they were typed; NULL or "": any (lab_prune_free frees them) */
    char age[32];                        /* as it was typed: "3d"; "": any */
    long long older_than;                /* the same in seconds */
    int is_everywhere;
} lab_prune;

/* Open the dialog, with this tag ("") and in all projects or not at first. What it asks for is looked for on the server
 * first, and then the user is asked: so many. */
void lab_prune_open(lab_prune *x, lab_changer *changer, const char *tag, int is_everywhere);
void lab_prune_free(lab_prune *x);

/* a batch that is made; the owner of the changer shows it when it is */
typedef struct lab_new_batch {
    lab_changer *changer;
    void (*made)(void *page);
} lab_new_batch;

void lab_new_batch_open(lab_new_batch *x, lab_changer *changer);

/* the prediction whose output is saved; it must stay for as long as the dialog is open */
typedef struct lab_output_target {
    lab_changer *changer;
    char id[32];
    const char *path; /* held (lab_hold), whole: the last one */
} lab_output_target;

void lab_output_open(lab_output_target *x, lab_changer *changer, const char *id);

#endif /* LAB_JOBFORMS_H */
