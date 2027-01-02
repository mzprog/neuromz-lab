/* project.h — all about one project, on the Projects page (project.c). */
#ifndef LAB_PROJECT_H
#define LAB_PROJECT_H

#include "backend/status.h"
#include "card.h"
#include "changer.h"
#include "collections.h"
#include "deleting.h"
#include "fileforms.h"
#include "form.h"
#include "items.h"
#include "setform.h"

struct lab_app;

#define LAB_PROJECT_TABS 3

typedef struct lab_project_view {
    struct lab_app *app;
    nodis_node *view;      /* in the page only while a project is open */
    nodis_node *back;
    nodis_node *scroll, *content;
    lab_hero hero;         /* with these, while they may be used: */
    nodis_node *use, *use_default, *remove;
    nodis_node *describe;  /* (round 6a, project-info) its description, for its owner or an admin */
    nodis_node *about;     /* that description, and what it holds, models, datasets and the rest */
    nodis_node *loading;   /* until the server told, in place of this: */
    nodis_node *known;     /* all below the hero */
    nodis_node *members_title, *members;
    nodis_node *show_all;  /* there when there are many members */
    int shows_all;
    nodis_node *members_box, *give; /* this button, for its dialog, is there while the user may change them */
    lab_form_kind give_kind; /* of that dialog, */
    char give_title[120 + LAB_NAME_SIZE];    /* with this title */
    nodis_node *tabs, *tab[LAB_PROJECT_TABS];
    nodis_node *uploads, *upload; /* over the datasets, while the user may add one; */
    nodis_node *delete_some, *delete_all; /* and while they may delete (round 5e: datasets-delete-many) */
    lab_deleting deleting;        /* what the last of those is about */
    lab_fileform files;    /* what its dialog is about */
    lab_items items[LAB_PROJECT_TABS]; /* the models, the datasets and the jobs, by their kind */
    nodis_node *colls_tab; /* (round 6d) after them, while the server has collections and the user may read them */
    lab_colls colls;
    nodis_node *limits_section, *limits_lines;
    lab_setform limits;    /* under those lines, while the user may change them */
    char name[LAB_NAME_SIZE];         /* the project; "": none is open */
    lab_changer changer;
    char member[LAB_NAME_SIZE];       /* who the open question is about */
} lab_project_view;

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_project_view_free(lab_project_view *v);
/* Show another project, or ("") none; what is not known of it yet comes with a status. */
void lab_project_view_open(lab_project_view *v, const char *name);
void lab_project_view_show(lab_project_view *v, const lab_status *s);

#endif /* LAB_PROJECT_H */
