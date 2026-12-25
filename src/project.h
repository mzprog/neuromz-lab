/* project.h — all about one project, on the Projects page (project.c). */
#ifndef LAB_PROJECT_H
#define LAB_PROJECT_H

#include "backend/backend.h"
#include "backend/status.h"
#include "items.h"
#include "setform.h"

struct lab_app;

typedef struct lab_project_view {
    struct lab_app *app;
    nodis_node *view;      /* in the page only while a project is open */
    nodis_node *back, *outcome;
    nodis_node *scroll, *content;
    nodis_node *title, *marks, *facts;
    nodis_node *buttons;   /* these are there while they may be used: */
    nodis_node *use, *use_default, *remove;
    nodis_node *known;     /* all below the hero, once the server told */
    nodis_node *members_title, *members;
    nodis_node *show_all;  /* there when there are many members */
    int shows_all;
    nodis_node *members_box, *form, *user, *role, *give; /* the form is there while the user may change them */
    lab_items items;       /* the models, the datasets and the jobs */
    nodis_node *limits_section, *limits_lines;
    lab_setform limits;    /* under those lines, while the user may change them */
    char name[65];         /* the project; "": none is open */
    int waiting;           /* for the server's answer to a change */
    char changed[65];      /* the project that this is made in */
    char member[65];       /* who the open question is about */
    void (*agreed)(struct lab_project_view *v); /* what it is about; NULL: none is open */
} lab_project_view;

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_project_view_free(lab_project_view *v);
/* Show another project, or ("") none; what is not known of it yet comes with a status. */
void lab_project_view_open(lab_project_view *v, const char *name);
void lab_project_view_show(lab_project_view *v, const lab_status *s);

/* ---- for what is in it (items.c) */

/* what is known of the open project; NULL: nothing yet, or the server does not show it */
const lab_details *lab_project_view_known(const lab_project_view *v);
/* Call agreed(v) if the user clicks the button `yes` (no NULL: "Cancel" is on the other one). */
void lab_project_view_ask(lab_project_view *v, const char *title, const char *text, const char *yes, const char *no,
                          void (*agreed)(lab_project_view *v));
/* Ask the server for these changes; `what` says so, until lab_project_view_end. Nothing else can be changed then. */
void lab_project_view_change(lab_project_view *v, const char *what, const lab_change *all, size_t count,
                             lab_done_fn fn, void *user);
/* They have ended; error NULL: it went well, and then `what` says so. 0: another project is open now, and nothing is
 * said of it there. */
int lab_project_view_end(lab_project_view *v, const char *error, const char *what);

#endif /* LAB_PROJECT_H */
