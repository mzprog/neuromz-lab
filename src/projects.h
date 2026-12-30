/* projects.h — the Projects page: the list, or one of them that is open (projects.c, and project.c for that one). */
#ifndef LAB_PROJECTS_H
#define LAB_PROJECTS_H

#include "blank.h"
#include "changer.h"
#include "items.h"
#include "project.h"

typedef struct lab_projects {
    struct lab_app *app;
    nodis_node *page;     /* it has either the head and under it the list or the message, or the open project's view */
    nodis_node *head;
    nodis_node *list_view;
    lab_project_view one; /* its view */
    lab_blank message;    /* why there is no list */

    nodis_node *content, *buttons;
    nodis_node *use_default, *new_project; /* there when it is not in use; when the user may create one */
    nodis_node *missing; /* in the content only when it says something: the current project does not exist */
    lab_items items;     /* the table, as `project list` */
    lab_changer changer; /* of the list: how the last change went shows in the head */
    lab_details known;   /* what that knows: the status's projects */
    const char *profile; /* the one that the page is about: held (lab_hold; round 5c: profile[64]) */
} lab_projects;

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
