/* run.h — the Run page: every way in which the neuromz program runs a trained model, `generate`, `chat`, `predict` and
 * `test`, and what it shows of the inside of a model, as a form with the same command under it; and what came of the
 * runs, under that (run.c). */
#ifndef LAB_RUN_H
#define LAB_RUN_H

#include "backend/running.h"
#include "backend/status.h"
#include "card.h"
#include "commandbox.h"
#include "entry.h"
#include "results.h"
#include "runform.h"
#include "sourcelist.h"
#include "subject.h"
#include "talkview.h"

struct lab_app;

#define LAB_RUN_GROUPS 6
#define LAB_RUN_SECTIONS 4

typedef struct lab_run_page {
    struct lab_app *app;
    lab_subject subject;  /* the model */
    nodis_node *scroll, *content;
    lab_card model;
    nodis_node *choice;   /* the ways that the program runs it, while the model is known: */
    nodis_node *ways;     /* one radio for each, */
    nodis_node *looks;    /* and for those that look inside it, */
    nodis_node *radios[LAB_WAY_COUNT];
    lab_way way;          /* and the one that is chosen */

    lab_card input;
    nodis_node *given_box, *given_title, *given, *given_problem; /* a text, or numbers */
    nodis_node *data_box;
    lab_sourcelist data;
    nodis_node *sections[LAB_RUN_SECTIONS]; /* they open; these are their panels: */
    nodis_node *panels[LAB_RUN_SECTIONS];
    nodis_node *headings[LAB_RUN_GROUPS], *groups[LAB_RUN_GROUPS]; /* the fields of each group of options */
    lab_entry options[LAB_RUN_COUNT];
    lab_talkview talk;    /* in place of the input, for a chat */
    unsigned long long talk_since; /* it began */
    lab_results results;

    lab_command_box command;
    nodis_node *busy, *outcome, *stop, *start;

    lab_runform form;
    int is_checked;
    lab_startable checked;
    uint64_t timer;       /* until the next check; 0: none waits */
    lab_outcome *running; /* NULL: nothing runs */
    int can_stop, is_stopping;
    int is_elsewhere;     /* the user went to another place of the page since the last start */
    int is_changed;       /* the form is another one since the last start */
    int is_told;          /* the outcome is about the last run, until the form changes */
} lab_run_page;

void lab_run_build(lab_run_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_run_free(lab_run_page *p);
void lab_run_show(lab_run_page *p, const lab_status *s);
/* The page comes to the front. */
void lab_run_open(lab_run_page *p);
/* The page is left: what it shows of the project is freed, and lab_run_open makes it again. */
void lab_run_leave(lab_run_page *p);
/* as lab_subject_choose */
void lab_run_choose(lab_run_page *p, const char *model);

#endif /* LAB_RUN_H */
