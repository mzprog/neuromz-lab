/* jobcells.h — what the tables say about a job, wherever it shows, and how far one is that works (jobcells.c). */
#ifndef LAB_JOBCELLS_H
#define LAB_JOBCELLS_H

#include "backend/status.h"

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
    LAB_JOB_CREATED
} lab_job_column;

/* what the column says of this job; the number that it is sorted by, if it has one (else 0) */
void lab_job_cell(const lab_job *j, int column, char *out, size_t n);
int lab_job_number(const lab_job *j, int column, long long *out);

/* The figures of a job that works, as the program's `jobs wait`: what it is at, a bar, its losses, the time left. */
void lab_live_show(nodis_node *body, const lab_live *j, const nodis_theme *t);

#endif /* LAB_JOBCELLS_H */
