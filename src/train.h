/* train.h — the Train page: a form for all that `train` of the neuromz program takes, the same command under it, and a
 * button that starts it: on a server, once the files are sent, or on this computer (train.c). */
#ifndef LAB_TRAIN_H
#define LAB_TRAIN_H

#include "backend/status.h"
#include "backend/training.h"
#include "card.h"
#include "commandbox.h"
#include "entry.h"
#include "fileforms.h"
#include "sourcelist.h"
#include "subject.h"
#include "trainform.h"

struct lab_app;

#define LAB_TRAIN_SECTIONS 5

typedef struct lab_train {
    struct lab_app *app;
    lab_subject subject; /* the model */
    nodis_node *scroll, *content;

    lab_card here;       /* the training on this computer, from its start on: */
    nodis_node *live;    /* how far it is, */
    nodis_node *log, *result, *stop;
    char *logged;        /* what that has, whole (round 5c: the size of a pointer, so it drew all of it each time) */

    lab_sourcelist data, validation;
    nodis_node *pack;      /* makes a .nmzd of a CSV, for the data */
    lab_fileform files;    /* what its dialog is about */
    nodis_node *sections[LAB_TRAIN_SECTIONS]; /* they open */
    lab_entry options[LAB_TRAIN_COUNT];

    lab_command_box command;
    nodis_node *bar;     /* of the files that are sent */
    nodis_node *busy, *outcome, *cancel;
    nodis_node *start;   /* while the user may train */

    lab_trainform form;

    long long epochs;        /* that the model keeps */

    int is_checked;
    lab_startable checked;
    uint64_t timer;          /* until the next check; 0: none waits */
    int is_sending, is_asked; /* the files; the server was asked for the training */
    int counts;          /* (round 6a) the options are arranged for a server with count-options */
    int is_training;         /* on this computer */
    int is_changed;          /* the form is another one since then */
    int is_told;             /* the outcome is about the last start, until the form changes */
} lab_train;

void lab_train_build(lab_train *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_train_free(lab_train *p);
void lab_train_show(lab_train *p, const lab_status *s);
/* The page comes to the front. */
void lab_train_open(lab_train *p);
/* The page is left: what it shows of the project is freed, and lab_train_open makes it again. */
void lab_train_leave(lab_train *p);
/* It is about this model now (NAME, NAME@LABEL, or the path of a file); "": the page is opened from the side menu, and
 * the model stays. */
void lab_train_choose(lab_train *p, const char *model);

#endif /* LAB_TRAIN_H */
