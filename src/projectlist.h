/* projectlist.h — the user's projects, a row for each, that opens it on the Projects page (projectlist.c). It is on
 * Home and on the Projects page. */
#ifndef LAB_PROJECTLIST_H
#define LAB_PROJECTLIST_H

#include "backend/status.h"

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_project_list {
    struct lab_app *app;
    nodis_node *box; /* the rows: buttons with the name, "current" at the one in use, and what is stored */
} lab_project_list;

void lab_project_list_build(lab_project_list *l, struct lab_app *app, nodis_node *parent);
void lab_project_list_show(lab_project_list *l, const lab_status *s);
/* Give the row of this project the focus, if there is one and it is in front. */
void lab_project_list_focus(lab_project_list *l, const char *name);

#endif /* LAB_PROJECTLIST_H */
