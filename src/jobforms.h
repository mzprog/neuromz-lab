/* jobforms.h — the dialogs about jobs: which finished ones are deleted, and where the output of one is saved
 * (jobforms.c). */
#ifndef LAB_JOBFORMS_H
#define LAB_JOBFORMS_H

#include "changer.h"

/* which jobs of the project in use `jobs prune` deletes */
typedef struct lab_prune {
    lab_changer *changer;
    char state[16], model[130], tag[64]; /* "": any */
    char age[32];                        /* as it was typed: "3d"; "": any */
    long long older_than;                /* the same in seconds */
} lab_prune;

/* Open the dialog. What it asks for is looked for on the server first, and then the user is asked: so many. */
void lab_prune_open(lab_prune *x, lab_changer *changer);

/* the prediction whose output is saved; it must stay for as long as the dialog is open */
typedef struct lab_output_target {
    lab_changer *changer;
    char id[32], path[1024];
} lab_output_target;

void lab_output_open(lab_output_target *x, lab_changer *changer, const char *id);

#endif /* LAB_JOBFORMS_H */
