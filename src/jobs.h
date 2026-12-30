/* jobs.h — the Jobs page: the jobs of the current project or of all, and its batches; one job; or the plan of a model
 * (jobs.c, job.c, plan.c). */
#ifndef LAB_JOBS_H
#define LAB_JOBS_H

#include "blank.h"
#include "changer.h"
#include "chooser.h"
#include "items.h"
#include "job.h"
#include "jobforms.h"
#include "plan.h"

typedef struct lab_jobs_page {
    struct lab_app *app;
    nodis_node *page;      /* it has either the head and under it the list or the message, or the view that is open */
    nodis_node *head;      /* the title, how the last change went, and these buttons for who may: */
    nodis_node *new_batch, *prune;
    nodis_node *list_view, *content;
    nodis_node *about;     /* "The jobs of the project music", or why there are none to see */
    nodis_node *loading;   /* until the server told, in place of these two: */
    nodis_node *known;     /* a tab for each table */
    nodis_node *tab[2];
    nodis_node *scope;     /* over the jobs: those of the project or of all, */
    lab_chooser tags, batches; /* and only those with this tag, or of this batch; there while there are any */
    nodis_node *filters;
    lab_items items, batch_items;
    lab_blank message;     /* why there is no list */
    lab_job_view one;      /* a job; under its page the monitor, when that was opened from there */
    lab_plan_view plan;
    lab_changer changer;   /* of the list */
    lab_details list;      /* what that knows: the jobs that show, and the batches of the project */
    int is_everywhere;     /* those of all projects are wanted */
    lab_job *picked;       /* those with the tag and of the batch; not used while neither is chosen */
    size_t picked_count;
    int is_picking;
    lab_prune pruning;     /* what the dialogs ask for */
    lab_new_batch making;
    const char *profile; /* whose jobs it shows: held (lab_hold; round 5c: profile[64]) */
    char project[LAB_NAME_SIZE];
    int is_built;          /* all the above is made: while the page is in front, or a change it began goes on */
    int is_freed;          /* it was, and is made again: its tables' sort stays */
} lab_jobs_page;

void lab_jobs_page_build(lab_jobs_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_jobs_page_free(lab_jobs_page *p);
void lab_jobs_page_show(lab_jobs_page *p, const lab_status *s);
/* what the backend shall read for what shows */
void lab_jobs_page_wants(const lab_jobs_page *p, lab_jobs_wanted *out);
/* Show all about this job, of any project. */
void lab_jobs_page_open(lab_jobs_page *p, const char *id);
/* Watch the plan of a model. */
void lab_jobs_page_open_plan(lab_jobs_page *p, const lab_jobs_wanted *w);
/* Leave the plan, for the job that it was opened from, or for the list. */
void lab_jobs_page_close_plan(lab_jobs_page *p);
/* Go back to the list, if something is open, and show all of it from its first page on. (The focus stays.) */
void lab_jobs_page_leave(lab_jobs_page *p);
/* Another page is in front now: all that this one made is freed (once no change it began goes on). */
void lab_jobs_page_left(lab_jobs_page *p);
/* It is in front: it is built again, if it was freed, with what is known. */
void lab_jobs_page_enter(lab_jobs_page *p);
/* Go back to the list, to the job that was open, and say this there (""): nothing. */
void lab_jobs_page_close(lab_jobs_page *p, const char *notice);

#endif /* LAB_JOBS_H */
