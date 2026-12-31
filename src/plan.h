/* plan.h — the plan of a model, on the Jobs page: its stages, while they run and after (plan.c). */
#ifndef LAB_PLAN_H
#define LAB_PLAN_H

#include "backend/record.h"
#include "backend/status.h"
#include "card.h"
#include "table.h"

struct lab_app;

typedef struct lab_plan_view {
    struct lab_app *app;
    nodis_node *view;    /* in the page only while a plan is open */
    nodis_node *way;     /* the way back: "Jobs › j1460 › Plan of xor", with these two buttons */
    nodis_node *back, *to_job; /* (the second one when it was opened from a job) */
    nodis_node *outcome; /* why the server does not show it */
    nodis_node *scroll, *content;
    lab_hero hero;       /* with Copy all and Export in it, and what came of them before those: */
    nodis_node *note, *copy_all, *save;
    nodis_node *pause, *resume, *metrics; /* (round 6a) the plan waits after the stage that runs, or goes on; every
                                           * epoch of its stages into a file, CSV or JSON */
    nodis_node *copy;    /* in the live card: that stage */
    nodis_node *loading; /* until the server told, in place of this: */
    nodis_node *known;   /* all below the hero */
    lab_card told;       /* over that, while there is something to tell about how it was started */
    nodis_node *told_text;
    lab_card live;       /* in it while a stage works */
    lab_card losses;     /* in it once two stages have ended with a loss */
    nodis_node *chart;
    int loss, val;       /* its lines */
    lab_table stages;

    /* What was asked to be copied or exported: it goes on when the plan is left or another one opened, until it is
     * written (and a failure is told then, wherever the window is). */
    lab_export *export;     /* what the user chooses a file for */
    int is_exporting;       /* that, or it is written now */
    int is_copy;            /* for the clipboard */
    char *saved;            /* what is told when it is written, whole; NULL: nothing (or no memory) */
    char exported[LAB_NAME_SIZE];     /* the model whose plan that is */
    int is_holding;         /* (round 6a) a pause or a resume is asked for, */
    int is_measuring;       /* or the metrics are written */
    char *metrics_file;     /* there, whole (NULL: none) */

    lab_jobs_wanted wanted; /* what is open; without a model: nothing is */
    lab_plan *early;        /* the stages that the window knew of when it was opened, shown until the server tells */
} lab_plan_view;

void lab_plan_view_build(lab_plan_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_plan_view_free(lab_plan_view *v);
/* Show another plan, or (NULL) none. `job` is the one that it is opened from; "": from no job. */
void lab_plan_view_open(lab_plan_view *v, const lab_jobs_wanted *w, const char *job);
/* Tell how the open one was started, until another one is opened. */
void lab_plan_view_tell(lab_plan_view *v, const char *text);
void lab_plan_view_show(lab_plan_view *v, const lab_status *s);

#endif /* LAB_PLAN_H */
