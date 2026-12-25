/* models.h — the Models page: the models of the current project, or one of them that is open (models.c, and model.c for
 * that one). */
#ifndef LAB_MODELS_H
#define LAB_MODELS_H

#include "blank.h"
#include "model.h"
#include "rows.h"

typedef struct lab_models_page {
    struct lab_app *app;
    nodis_node *page;     /* under its title it has one of these, or none before the first status: */
    nodis_node *list_view;
    lab_model_view one;   /* its view */
    lab_blank message;  /* the same: why there are none */

    nodis_node *head, *new_model; /* the button is there when the user may make one */
    nodis_node *content, *count;  /* "3 models in music" */
    nodis_node *notice;  /* how the last change went; in the content only when it says something */
    nodis_node *panel;
    lab_rows rows;       /* the models, without their versions */
    char profile[64], project[65]; /* whose models it shows */
} lab_models_page;

/* Build it in its page, under the title and the button that are there. */
void lab_models_page_build(lab_models_page *p, struct lab_app *app, nodis_node *page, nodis_node *new_model,
                           const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_models_page_free(lab_models_page *p);
void lab_models_page_show(lab_models_page *p, const lab_status *s);
/* Show all about this model, or about a version of it. */
void lab_models_page_open(lab_models_page *p, const char *name);
/* Go back to the list, and say this there (""): nothing. */
void lab_models_page_close(lab_models_page *p, const char *notice);

#endif /* LAB_MODELS_H */
