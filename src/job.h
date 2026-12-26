/* job.h — all about one job, on the Jobs page (job.c). */
#ifndef LAB_JOB_H
#define LAB_JOB_H

#include "backend/status.h"
#include "card.h"
#include "changer.h"
#include "items.h"
#include "jobforms.h"
#include "table.h"

struct lab_app;

/* a card with a text that can be read, selected and copied */
typedef struct lab_text_card {
    lab_card card;
    nodis_node *text;
    char *shown; /* what it has now; NULL: nothing yet */
} lab_text_card;

typedef struct lab_job_view {
    struct lab_app *app;
    nodis_node *view;   /* in the page only while a job is open */
    nodis_node *way;    /* the way back: "Jobs › j1460", with this button */
    nodis_node *back;
    nodis_node *scroll, *content;
    lab_hero hero;
    nodis_node *monitor;                   /* its buttons: this one for a job of a plan, */
    nodis_node *actions[LAB_ITEM_ACTIONS]; /* and what can be done with it, by lab_item_actions */
    nodis_node *loading; /* until the server told, in place of this: */
    nodis_node *known;  /* all below the hero; in it, those that there are of: */
    nodis_node *news;   /* what it waits for, or why it failed */
    lab_card live;      /* while it works */
    lab_card epochs;    /* of a training job: a chart of their losses and a table */
    nodis_node *chart;
    int loss, val;      /* the lines in the chart */
    char drawn[32];     /* which job is in it, */
    size_t drawn_count; /* and how many of its epochs */
    lab_table epoch_rows;
    lab_text_card output; /* the first rows of a prediction */
    nodis_node *save, *output_about; /* saves all of them; how many there are */
    lab_card ranking;   /* of an importance job */
    lab_table ranks;
    nodis_node *notes;
    lab_text_card samples;
    lab_card details;

    char id[32];        /* the job; "": none is open */
    int is_refused;     /* the outcome says why the server does not show the job */
    lab_changer changer;
    lab_details list;   /* what that knows: the one job */
    nodis_node *aside;  /* it is not in the tree, and has these, for what can be done with the job: */
    lab_items items;
    lab_output_target saving;
} lab_job_view;

void lab_job_view_build(lab_job_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_job_view_free(lab_job_view *v);
/* Show another job, or ("") none; what is not known of it yet comes with a status. */
void lab_job_view_open(lab_job_view *v, const char *id);
void lab_job_view_show(lab_job_view *v, const lab_status *s);

#endif /* LAB_JOB_H */
