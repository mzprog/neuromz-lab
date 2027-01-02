/* model.h — all about one model, or one saved version of it (NAME@LABEL), on the Models page (model.c). */
#ifndef LAB_MODEL_H
#define LAB_MODEL_H

#include "backend/status.h"
#include "card.h"
#include "changer.h"
#include "collections.h"
#include "deleting.h"
#include "form.h"
#include "items.h"
#include "modelforms.h"
#include "table.h"
#include "buildview.h"
#include "netview.h"
#include "vocabview.h"

struct lab_app;

typedef enum lab_model_tab {
    LAB_MODEL_LAYERS = 0,
    LAB_MODEL_VERSIONS, /* (not for a version) */
    LAB_MODEL_JOBS,
    LAB_MODEL_SETTINGS,
    LAB_MODEL_TOKENIZE, /* (round 6a) a text model's: how it cuts a text, */
    LAB_MODEL_PREDICT,  /* what it takes to come next after one, */
    LAB_MODEL_BUILD,    /* (round 6b) a text built one unit at a time (buildview.c), */
    LAB_MODEL_VOCABULARY, /* and a BPE model's tokens (vocabview.c) */
    LAB_MODEL_NETWORK,  /* (round 6c) the network explorer (netview.c): after Settings, before a text model's tabs */
    LAB_MODEL_COLLECTIONS, /* (round 6d) a text model's file here: the collections in its folder (collections.c), the
                              last tab; on a server they are the project's */
    LAB_MODEL_TAB_COUNT
} lab_model_tab;

typedef struct lab_model_view {
    struct lab_app *app;
    nodis_node *view;   /* in the page only while a model is open */
    nodis_node *way;    /* the way back: "Models › xor › @best", with these two buttons */
    nodis_node *back, *to_model; /* (the second one for a version only) */
    nodis_node *scroll, *content;
    lab_hero hero;
    nodis_node *actions[LAB_MODEL_ACTION_COUNT]; /* its buttons */
    nodis_node *monitor; /* before them, while there is a plan, or a job that has not ended */
    nodis_node *loading; /* until the server told, in place of this: */
    nodis_node *known;  /* all below the hero; at its top, while only the list of models has told of the model: */
    nodis_node *filling;
    nodis_node *tabs, *tab[LAB_MODEL_TAB_COUNT];
    lab_table layers, jobs, settings; /* in their tabs, */
    lab_items versions;               /* as these */
    lab_vocab_view units;             /* (round 6a) */
    lab_build_view build;             /* (round 6b) */
    lab_net_view net;                 /* (round 6c) */
    lab_colls colls;                  /* (round 6d) */
    nodis_node *details, *lines;      /* what else is known, closed at first */
    nodis_node *choices, *reasons;    /* of a model that was made just now, why it is as it is; else not there */

    char name[LAB_NAME_SIZE];     /* the model; "": none is open */
    int is_refused;     /* the outcome says why the server does not show the model */
    lab_changer changer;
    lab_details list;   /* what that knows: the versions */
    lab_change_kind doing;   /* the last change */
    lab_model_target target; /* what an open dialog is about */
    lab_deleting deleting;   /* a delete: what the server listed first */
    lab_form_kind edit;      /* the dialog that changes a setting, */
    char edit_title[48], edited[LAB_NAME_SIZE], setting[24]; /* its title, and of which model it changes which */
    char number[24];    /* a layer's: its name in the table */
} lab_model_view;

void lab_model_view_build(lab_model_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_model_view_free(lab_model_view *v);
/* Show another model, or ("") none; what is not known of it yet comes with a status. */
void lab_model_view_open(lab_model_view *v, const char *name);
/* The open model was made just now: the lines say why it is as it is, until another one is open. */
void lab_model_view_explain(lab_model_view *v, const char *lines);
void lab_model_view_show(lab_model_view *v, const lab_status *s);

#endif /* LAB_MODEL_H */
