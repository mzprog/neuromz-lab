/* jobs.h — the Jobs page: the jobs of the current project, one job, or the plan of a model (jobs.c, job.c, plan.c). */
#ifndef LAB_JOBS_H
#define LAB_JOBS_H

#include "blank.h"
#include "changer.h"
#include "items.h"
#include "job.h"
#include "jobforms.h"
#include "plan.h"

typedef struct lab_jobs_page {
    struct lab_app *app;
    nodis_node *page;      /* it has either the head and under it the list or the message, or the view that is open */
    nodis_node *head;      /* the title, how the last change went, and this button while the user may delete jobs: */
    nodis_node *prune;
    nodis_node *list_view, *content;
    nodis_node *about;     /* "The jobs of the project music", or why there are none to see */
    nodis_node *loading;   /* until the server told, in place of these two: */
    nodis_node *known;     /* the table */
    lab_items items;
    lab_blank message;     /* why there is no list */
    lab_job_view one;      /* a job; under its page the monitor, when that was opened from there */
    lab_plan_view plan;
    lab_changer changer;   /* of the list */
    lab_details list;      /* what that knows: the jobs of the project */
    lab_prune pruning;     /* what the dialog asks for */
    char profile[64], project[65]; /* whose jobs it shows */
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
/* Go back to the list, to the job that was open, and say this there (""): nothing. */
void lab_jobs_page_close(lab_jobs_page *p, const char *notice);

#endif /* LAB_JOBS_H */
