/* projects.h — the Projects page: the list, or one of them that is open (projects.c, and project.c for that one). */
#ifndef LAB_PROJECTS_H
#define LAB_PROJECTS_H

#include "blank.h"
#include "project.h"
#include "projectlist.h"

typedef struct lab_projects {
    struct lab_app *app;
    nodis_node *page;     /* it has one of these, or none before the first status: */
    nodis_node *list_view;
    lab_project_view one; /* its view */
    lab_blank message;  /* the same: why there are none */

    nodis_node *content, *buttons;
    nodis_node *use_default, *new_project; /* there when it is not in use; when the user may create one */
    nodis_node *notice;  /* how the last change went; in the content only when it says something, */
    nodis_node *missing; /* and so is this: the current project does not exist */
    nodis_node *panel;
    lab_project_list list;
    char profile[64]; /* the one that the page is about */
} lab_projects;

/* Build it in its page, which shows what it had until the first status. */
void lab_projects_build(lab_projects *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_projects_free(lab_projects *p);
void lab_projects_show(lab_projects *p, const lab_status *s);
/* Show all about this project. (lab_app_open_project goes to the page, too.) */
void lab_projects_open(lab_projects *p, const char *name);
/* Go back to the list, if a project is open. (The focus stays where it is.) */
void lab_projects_leave(lab_projects *p);
/* Go back to the list, and say this there (""): nothing. */
void lab_projects_close(lab_projects *p, const char *notice);

#endif /* LAB_PROJECTS_H */
