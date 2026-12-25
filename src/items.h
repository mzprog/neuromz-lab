/* items.h — what is in a project: its models, datasets and jobs, each in a table in a tab of its own (items.c), and
 * what can be done with one of them, or with several at once (itemactions.c). */
#ifndef LAB_ITEMS_H
#define LAB_ITEMS_H

#include "backend/change.h"
#include "backend/status.h"
#include "modelforms.h"
#include "table.h"

struct lab_project_view;

typedef enum lab_item_kind {
    LAB_ITEMS_MODELS = 0,
    LAB_ITEMS_DATASETS,
    LAB_ITEMS_JOBS,
    LAB_ITEMS_COUNT
} lab_item_kind;

#define LAB_ITEM_ACTIONS 7 /* the most that a kind has */
#define LAB_ITEM_NAME 130  /* bytes */

/* something that can be done with an item */
typedef struct lab_item_action {
    lab_change_kind change;
    const char *text;     /* on its button: "Delete…" */
    int is_bulk;          /* also with several at once */
    int asks;             /* first, whether the user means it; with several it always does */
    const char *question; /* "Delete %s?", with "the model xor", or "3 models" */
    const char *yes;      /* the button that does it */
    const char *note;     /* under the question */
    const char *done;     /* what they are then: "deleted" */
} lab_item_action;

/* an item that something is done with */
typedef struct lab_item_task {
    char name[LAB_ITEM_NAME];
    char more[200]; /* what the question says about it besides */
    char *error;    /* why it was not done; NULL: it was, or is not yet */
} lab_item_task;

typedef struct lab_item_tab {
    struct lab_items *items;
    lab_item_kind kind;
    nodis_node *tab;
    lab_table table;
    nodis_node *bulk[LAB_ITEM_ACTIONS]; /* the buttons for those that are selected, there when the user may */
} lab_item_tab;

typedef struct lab_items {
    struct lab_project_view *project;
    nodis_node *view; /* the "tabs" */
    lab_item_tab tabs[LAB_ITEMS_COUNT];
    nodis_node *menu;                  /* that of a row */
    lab_item_kind kind;                /* of what the menu, the question or the change is about: */
    char name[LAB_ITEM_NAME];          /* the item whose menu is open, or that is opened */
    const lab_item_action *doing;      /* what is asked about, or done, */
    lab_item_task *tasks;              /* with these */
    size_t task_count, ended, failed;
    lab_model_target model;            /* what a dialog about a model is about */
} lab_items;

void lab_items_build(lab_items *x, struct lab_project_view *project, nodis_node *parent, const nodis_theme *t);
/* Free it, and what is not in the tree now: before the window. */
void lab_items_free(lab_items *x);
/* They are those of another project now. */
void lab_items_reset(lab_items *x);
/* Show what is known of the project; NULL: nothing is now. */
void lab_items_show(lab_items *x, const lab_details *d);
/* Something can be changed now, or not. */
void lab_items_enable(lab_items *x, int enabled);

/* ---- what itemactions.c does for the tables */

/* what can be done with the items of a kind: a list that ends with one without a text */
const lab_item_action *lab_item_actions(lab_item_kind kind);
/* It can be done with this item, as it is now, and the user may. */
int lab_item_fits(const lab_items *x, lab_item_kind kind, const lab_item_action *a, size_t i);
/* Do it with the item that x->name says, or with all that are selected. It asks first, or opens a dialog, when it
 * needs to. */
void lab_item_do(lab_items *x, lab_item_kind kind, const lab_item_action *a, int with_selected);
/* Free what is known of the last change. */
void lab_item_forget(lab_items *x);

/* the i-th item's name, and whose it is */
const char *lab_item_name(const lab_details *d, lab_item_kind kind, size_t i);
const char *lab_item_owner(const lab_details *d, lab_item_kind kind, size_t i);
size_t lab_item_count(const lab_details *d, lab_item_kind kind);

#endif /* LAB_ITEMS_H */
