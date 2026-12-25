/* model.h — all about one model, or one saved version of it (NAME@LABEL), on the Models page (model.c). */
#ifndef LAB_MODEL_H
#define LAB_MODEL_H

#include "backend/change.h"
#include "backend/status.h"
#include "card.h"
#include "modelforms.h"
#include "rows.h"
#include "setform.h"

struct lab_app;

typedef enum lab_model_card {
    LAB_MODEL_ABOUT = 0,
    LAB_MODEL_VERSIONS, /* (not for a version) */
    LAB_MODEL_LAYERS,
    LAB_MODEL_SETTINGS,
    LAB_MODEL_JOBS,
    LAB_MODEL_CARD_COUNT
} lab_model_card;

typedef struct lab_model_view {
    struct lab_app *app;
    nodis_node *view; /* in the page only while a model is open */
    nodis_node *back;
    nodis_node *title, *marks, *outcome;
    nodis_node *buttons, *actions[LAB_MODEL_ACTION_COUNT];
    nodis_node *rows; /* with the cards, once the server told */
    lab_card cards[LAB_MODEL_CARD_COUNT];
    lab_rows layers, versions, jobs; /* in their cards */
    nodis_node *no_versions, *no_jobs;
    lab_setform settings; /* under them, while the user may change them */
    char name[130];       /* the model; "": none is open */
    char other[130];      /* the setting that is changed */
    lab_model_target target; /* what an open dialog is about */
    int is_asking;        /* the outcome says that the server is asked about the model */
    int waiting;          /* for the server's answer to a change */
    lab_change_kind doing;  /* that change */
    lab_model_action asked; /* what the open question is about; LAB_MODEL_ACTION_COUNT: none is open */
} lab_model_view;

void lab_model_view_build(lab_model_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_model_view_free(lab_model_view *v);
/* Show another model, or ("") none; what is not known of it yet comes with a status. */
void lab_model_view_open(lab_model_view *v, const char *name);
void lab_model_view_show(lab_model_view *v, const lab_status *s);

#endif /* LAB_MODEL_H */
