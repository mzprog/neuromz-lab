/* jobcells.h — what is said about a job, wherever it shows: the cells of a table, how its state looks, and how far one
 * is that works (jobcells.c). */
#ifndef LAB_JOBCELLS_H
#define LAB_JOBCELLS_H

#include "backend/status.h"
#include "card.h"

#include <nodis/nodis.h>

/* the columns that a table of jobs can have */
typedef enum lab_job_column {
    LAB_JOB_ID = 0,
    LAB_JOB_MODEL,
    LAB_JOB_TYPE,
    LAB_JOB_STATE,
    LAB_JOB_STAGE,    /* "2/5" */
    LAB_JOB_DATASET,
    LAB_JOB_PROGRESS, /* "45%, 3m 20s left", as `jobs list` */
    LAB_JOB_HOW_FAR,  /* the same where a duration stands beside it: a job that is done is only "done" */
    LAB_JOB_STARTED,
    LAB_JOB_DURATION,
    LAB_JOB_OWNER,
    LAB_JOB_PLACE,    /* in the queue */
    LAB_JOB_VERSION,  /* that it saved */
    LAB_JOB_CREATED,
    LAB_JOB_PROJECT,
    LAB_JOB_TAGS
} lab_job_column;

/* what the column says of this job; the number that it is sorted by, if it has one (else 0) */
void lab_job_cell(const lab_job *j, int column, char *out, size_t n);
int lab_job_number(const lab_job *j, int column, long long *out);

/* "40 of 66 finished, 3 held": the jobs of a batch, as `batch list` */
void lab_batch_jobs(const lab_batch *b, char *out, size_t n);

/* ---- how a state looks, wherever a job shows: its word has a colour, and that of a job that runs a small dot */

#define LAB_STATE_DOT 14 /* the width of the dot, with the room after it */

/* the state in one word: that of the server, or "paused" */
const char *lab_job_state(const lab_job *j);
int lab_state_runs(const char *state);
nodis_color lab_state_color(const char *state, const nodis_theme *t);
nodis_node *lab_state_dot(nodis_node *parent, const nodis_theme *t);
/* a state beside the name of what a page is about */
void lab_state_mark(nodis_node *parent, const char *state, const nodis_theme *t);
/* a card about a job that runs: its title says so, as a state does */
void lab_live_build(lab_card *c, const nodis_theme *t);

/* The figures of a job that works, as the program's `jobs wait`: what it is at, a bar, its losses, the time left. */
/* (round 6a) the tooltip of the loss while a validation pass runs */
#define LAB_VALIDATING "Validation is running: this is the loss of the last training batches, until the epoch ends"
void lab_live_show(nodis_node *body, const lab_live *j, const nodis_theme *t);

#endif /* LAB_JOBCELLS_H */
