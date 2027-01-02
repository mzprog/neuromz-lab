/* changes.h — a change, made by the neuromz program's command for it (change.h), through its command layer
 * (changes.c). */
#ifndef LAB_CHANGES_H
#define LAB_CHANGES_H

#include "change.h"
#include "layer.h"
#include "status.h"

/* what came of one */
typedef struct lab_changed {
    lab_pruned pruned;     /* LAB_CHANGE_PRUNE's, */
    char made[32];         /* the batch of LAB_CHANGE_CREATE_BATCH, */
    char secret[512];      /* the token of LAB_CHANGE_CREATE_TOKEN (the command layer's room for one:
                              nmzc_profile's token[512]), */
    lab_released released; /* and what LAB_CHANGE_RELEASE did; */
    lab_deletion deletion; /* what a delete listed or deleted (lab_change_deletes): held, to let go */
    char *error;           /* why it failed, whole, to free; NULL: it did not, or no memory to say it */
    int reached;           /* a server refused it (else none was reached, or it was not asked) */
} lab_changed;

/* one of LAB_CHANGE_COPY, GROW, REINIT and SET: on this computer they change a model's file */
int lab_change_is_of_file(lab_change_kind kind);
/* (round 6d) one of a collection's: here too, on its file */
int lab_change_is_of_collection(lab_change_kind kind);

/* Make it with this login, in the project in use (`project`, "": the profile's), or on this computer (is_local: c->name
 * is a model of the folder c->project, and a new file c->other starts there when its path is not whole). 0 = it is
 * made; -1 = out->error says why not. */
int lab_change_run(const lab_login *l, const char *project, int is_local, const lab_change *c, lab_changed *out);

#endif /* LAB_CHANGES_H */
