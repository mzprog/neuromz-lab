/* models.h — the Models page: the models of the current project, or one of them that is open (models.c, and model.c for
 * that one). */
#ifndef LAB_MODELS_H
#define LAB_MODELS_H

#include "blank.h"
#include "changer.h"
#include "fileforms.h"
#include "items.h"
#include "model.h"

typedef struct lab_models_page {
    struct lab_app *app;
    nodis_node *page;      /* it has either the head and under it the list or the message, or the open model's view */
    nodis_node *head;      /* the title, how the last change went, and these buttons while the user may make a model: */
    nodis_node *new_model, *import, *upload; /* (the last on a server, */
    nodis_node *open;                        /* and this one on this computer) */
    lab_fileform files;    /* what a dialog about files is about */
    nodis_node *list_view, *content;
    nodis_node *about;     /* "The models of the project music", or why there are none to see */
    nodis_node *loading;   /* until the server told, in place of these two: */
    nodis_node *known;     /* the table */
    lab_items items;
    lab_blank message;     /* why there is no list */
    lab_model_view one;    /* on this computer, too: a model that was made here, */
    const char *folder;    /* whose file is in this folder: held (lab_hold), whole (round 5c: folder[1024]) */
    lab_changer changer;   /* of the list */
    lab_details list;      /* what that knows: the models of the project */
    const char *profile; /* whose models it shows: held (lab_hold; round 5c: profile[64]) */
    char project[LAB_NAME_SIZE];
} lab_models_page;

void lab_models_page_build(lab_models_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_models_page_free(lab_models_page *p);
void lab_models_page_show(lab_models_page *p, const lab_status *s);
/* Show all about this model, or about a version of it. */
void lab_models_page_open(lab_models_page *p, const char *name);
/* Go back to the list, if a model is open, and show all of it from its first page on. (The focus stays where it is.) */
void lab_models_page_leave(lab_models_page *p);
/* Go back to the list, to the model that was open, and say this there (""): nothing. */
void lab_models_page_close(lab_models_page *p, const char *notice);

#endif /* LAB_MODELS_H */
