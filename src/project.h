/* project.h — all about one project, on the Projects page (project.c). */
#ifndef LAB_PROJECT_H
#define LAB_PROJECT_H

#include "backend/status.h"
#include "card.h"
#include "rows.h"
#include "setform.h"

struct lab_app;

typedef enum lab_project_card {
    LAB_PROJECT_ABOUT = 0,
    LAB_PROJECT_MEMBERS,
    LAB_PROJECT_MODELS,
    LAB_PROJECT_DATASETS,
    LAB_PROJECT_JOBS,
    LAB_PROJECT_SETTINGS,
    LAB_PROJECT_CARD_COUNT
} lab_project_card;

typedef struct lab_project_view {
    struct lab_app *app;
    nodis_node *view; /* in the page only while a project is open */
    nodis_node *back, *buttons;
    nodis_node *use, *remove; /* there when it is not the current one; when the user may delete it */
    nodis_node *title, *marks, *outcome;
    nodis_node *rows; /* with the cards, once the server told */
    lab_card cards[LAB_PROJECT_CARD_COUNT];
    lab_rows models, datasets;      /* in their cards */
    nodis_node *none[2];            /* in the same: that there are none */
    nodis_node *form, *user, *role, *give; /* under the members, while the user may change them */
    lab_setform limits;             /* the same, under the limits */
    char name[65];    /* the project; "": none is open */
    int waiting;      /* for the server's answer to a change */
    char member[65];  /* who the open question is about */
    void (*agreed)(struct lab_project_view *v); /* what it is about; NULL: none is open */
} lab_project_view;

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_project_view_free(lab_project_view *v);
/* Show another project, or ("") none; what is not known of it yet comes with a status. */
void lab_project_view_open(lab_project_view *v, const char *name);
void lab_project_view_show(lab_project_view *v, const lab_status *s);

#endif /* LAB_PROJECT_H */
