/* model.h — all about one model, or one saved version of it (NAME@LABEL), on the Models page (model.c, and
 * modelforms.c for its dialogs). */
#ifndef LAB_MODEL_H
#define LAB_MODEL_H

#include "backend/change.h"
#include "backend/status.h"
#include "card.h"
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

/* what can be done with it: a button each, there when the user may */
typedef enum lab_model_action {
    LAB_MODEL_LOAD = 0,
    LAB_MODEL_UNLOAD,
    LAB_MODEL_COPY,
    LAB_MODEL_GROW,
    LAB_MODEL_RENAME,
    LAB_MODEL_REINIT,
    LAB_MODEL_DOWNLOAD,
    LAB_MODEL_DELETE_LATEST,
    LAB_MODEL_DELETE,
    LAB_MODEL_ACTION_COUNT
} lab_model_action;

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
    char other[130];      /* the name that a change gives */
    char path[1024];      /* the file of a download */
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

/* ---- for its dialogs */

/* what is known of the open model; NULL: nothing yet, or the server does not show it */
const lab_model *lab_model_view_known(const lab_model_view *v);
/* the user may do this with it, as the server decides it */
int lab_model_view_may(const lab_model_view *v, lab_model_action a);
/* ... may change the model itself, not only make another one of it */
int lab_model_view_may_change(const lab_model_view *v);
/* Say that a change has been made. */
void lab_model_view_say(lab_model_view *v, const char *text);

/* Open the dialog of an action that asks for something: copy, grow, rename, reinit, download (modelforms.c). */
void lab_model_form_open(lab_model_view *v, lab_model_action a);

#endif /* LAB_MODEL_H */
