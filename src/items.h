/* items.h — a table of the models, the datasets, the jobs or the batches of a project, of the saved versions of a
 * model, or of the users of a server, their tokens or what one stores, wherever it shows (items.c), and what can be
 * done with one of them, or with several at once (itemactions.c). */
#ifndef LAB_ITEMS_H
#define LAB_ITEMS_H

#include "changer.h"
#include "deleting.h"
#include "modelforms.h"
#include "table.h"

typedef enum lab_item_kind {
    LAB_ITEMS_MODELS = 0, /* of a project that is open, as the next two */
    LAB_ITEMS_DATASETS,
    LAB_ITEMS_JOBS,
    LAB_ITEMS_CURRENT,    /* the models of the project in use */
    LAB_ITEMS_VERSIONS,   /* those of one of them, the newest first */
    LAB_ITEMS_QUEUE,      /* the jobs of the project in use */
    LAB_ITEMS_JOB,        /* one job, on its own page: that has its actions, and no table shows */
    LAB_ITEMS_BATCHES,    /* the batches of the queue of the project in use */
    LAB_ITEMS_USERS,      /* the users of the server, as the next two */
    LAB_ITEMS_TOKENS,
    LAB_ITEMS_KEPT,       /* what one of them stores */
    LAB_ITEMS_PROJECTS,   /* those that the user sees */
    LAB_ITEMS_COUNT
} lab_item_kind;

#define LAB_ITEM_ACTIONS 9 /* the most that a kind has */
#define LAB_ITEM_NAME (2 * LAB_NAME_SIZE) /* bytes: NAME@LABEL, each a name of the server, '@' and the end */

struct lab_items;

/* something that can be done with an item */
typedef struct lab_item_action {
    lab_change_kind change; /* LAB_CHANGE_COUNT: it is a download, and changes nothing */
    const char *text;     /* on its button: "Delete…" */
    int is_bulk;          /* also with several at once */
    int asks;             /* first, whether the user means it; with several it always does */
    const char *question; /* "Delete %s?", with "the model xor", or "3 models" */
    const char *yes;      /* the button that does it */
    const char *note;     /* under the question */
    const char *done;     /* what they are then: "deleted" */
    void (*open)(struct lab_items *x, size_t i); /* it opens a dialog for the i-th one, instead of all that */
} lab_item_action;

/* an item that something is done with */
typedef struct lab_item_task {
    char name[LAB_ITEM_NAME];
    char *more;     /* what the question says about it besides, whole; NULL: nothing (a batch's label has any length) */
    char *error;    /* why it was not done; NULL: it was, or is not yet */
} lab_item_task;

typedef struct lab_items {
    lab_changer *changer; /* its page's: it knows the items, too */
    lab_item_kind kind;
    lab_table table;
    nodis_node *bulk[LAB_ITEM_ACTIONS]; /* the buttons for those that are selected, there when the user may */
    nodis_node *busy;                  /* beside them, while what was done with those goes on: a spinner, and what */
    int with_selected;                 /* what is done now is done with those (and not from a row's menu) */
    nodis_node *menu;                  /* that of a row */
    char project[LAB_NAME_SIZE];       /* where the items are that the menu, a dialog or a change is about, */
    char name[LAB_ITEM_NAME];          /* and the one whose menu is open, or that is opened */
    const lab_item_action *doing;      /* what is asked about, or done, */
    lab_item_task *tasks;              /* with these */
    size_t task_count, ended, failed;
    lab_model_target model;            /* what a dialog about a model is about */
    lab_deleting deleting;             /* a delete of models, versions or datasets: what the server listed first */
    char freed[64];                    /* what that freed, after what is said of them: ", 2.5 KiB freed" */
    /* The one thing that its page is about is deleted, and `text` says so (NULL: the page is about a list). */
    void (*gone)(void *page, const char *text);
    void (*open_batch)(void *page, const char *id); /* the jobs of this batch shall show */
    void (*open_user)(void *page, const char *name); /* all about this user shall show, */
    void (*open_password)(void *page, const char *name); /* or the dialog for a new password of theirs */
} lab_items;

void lab_items_build(lab_items *x, lab_item_kind kind, lab_changer *changer, nodis_node *parent);
/* Free it, and what is not in the tree now: before the window. */
void lab_items_free(lab_items *x);
/* Show what the page knows. */
void lab_items_show(lab_items *x);
/* Something can be changed now, or not. */
void lab_items_enable(lab_items *x, int enabled);

/* ---- what itemactions.c does for the tables */

int lab_item_is_job(lab_item_kind kind);

/* what can be done with the items of a kind: a list that ends with one without a text */
const lab_item_action *lab_item_actions(lab_item_kind kind);
/* a button for it: one that deletes something is red */
nodis_node *lab_item_button(nodis_node *parent, const lab_item_action *a);
/* it deletes something: its button and its item in a row's menu are red */
int lab_item_deletes(const lab_item_action *a);
/* It can be done with this item, as it is now, and the user may. */
int lab_item_fits(const lab_items *x, const lab_item_action *a, size_t i);
/* Do it with the item that x->name says, or with all that are selected. It asks first, or opens a dialog, when it
 * needs to. */
void lab_item_do(lab_items *x, const lab_item_action *a, int with_selected);
/* Free what is known of the last change. */
void lab_item_forget(lab_items *x);

/* what the page knows; the tables ask only while that is something */
const lab_details *lab_items_known(const lab_items *x);
/* the i-th item's name, and whose it is */
const char *lab_item_name(const lab_details *d, lab_item_kind kind, size_t i);
const char *lab_item_owner(const lab_details *d, lab_item_kind kind, size_t i);
/* the user's role where the item is */
const char *lab_item_role(const lab_details *d, lab_item_kind kind, size_t i);
size_t lab_item_count(const lab_details *d, lab_item_kind kind);

#endif /* LAB_ITEMS_H */
