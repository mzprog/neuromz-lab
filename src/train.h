/* train.h — the Train page: a form for all that `train` of the neuromz program takes, the same command under it, and a
 * button that starts it: on a server, once the files are sent, or on this computer (train.c). */
#ifndef LAB_TRAIN_H
#define LAB_TRAIN_H

#include "backend/status.h"
#include "backend/training.h"
#include "card.h"
#include "chooser.h"
#include "entry.h"
#include "sourcelist.h"
#include "trainform.h"

struct lab_app;

#define LAB_TRAIN_SECTIONS 5

typedef struct lab_train {
    struct lab_app *app;
    nodis_node *way;     /* the way back: "Models › xor › Train", with these two buttons */
    nodis_node *back, *to_model; /* (the second one when it was opened from a model) */
    nodis_node *scroll, *content;

    lab_card here;       /* the training on this computer, from its start on: */
    nodis_node *live;    /* how far it is, */
    nodis_node *log, *result, *stop;

    lab_entry model, version, file; /* the last one on this computer, in place of the other two */
    lab_chooser models, versions;
    lab_sourcelist data, validation;
    nodis_node *sections[LAB_TRAIN_SECTIONS]; /* they open */
    lab_entry options[LAB_TRAIN_COUNT];

    nodis_node *command_title, *command;
    nodis_node *bar;     /* of the files that are sent */
    nodis_node *busy, *outcome, *cancel;
    nodis_node *start;   /* while the user may train */

    char from[1024];     /* the model whose page it was opened from; "": from none */
    char chosen[130];    /* NAME or NAME@LABEL; "": the loaded one */
    char current[1024];  /* that one, or the path of the file: what is known is about it */
    lab_trainform form;

    char profile[64], project[65];
    int is_local;
    lab_command datasets;    /* those of the project, */
    int knows_datasets;      /* if they are known */
    lab_traits traits;       /* the model's, */
    int knows_model;         /* if they are known, */
    char refusal[1200];      /* or why the server does not tell them */
    long long epochs;        /* that the model keeps */

    int is_checked;
    lab_startable checked;
    uint64_t timer;          /* until the next check; 0: none waits */
    int is_sending, is_asked; /* the files; the server was asked for the training */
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
/* It is about this model now (NAME, NAME@LABEL, or the path of a file), whose page it was opened from; "": it was
 * opened from none, and the model stays. */
void lab_train_choose(lab_train *p, const char *model);
/* the model that it needs to know, and the folder of its file */
void lab_train_wants(const lab_train *p, char *model, size_t n, char *folder, size_t folder_n);

#endif /* LAB_TRAIN_H */
