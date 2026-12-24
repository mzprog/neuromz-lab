/* newproject.h — the dialog that creates a project (newproject.c). */
#ifndef LAB_NEWPROJECT_H
#define LAB_NEWPROJECT_H

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_new_project {
    struct lab_app *app;
    nodis_node *dialog; /* NULL: it is not open */
    nodis_node *name, *error, *cancel, *create;
    int valid;   /* the name that is typed */
    int waiting; /* for the server's answer: until then it stays open */
} lab_new_project;

void lab_new_project_open(lab_new_project *p, struct lab_app *app);

#endif /* LAB_NEWPROJECT_H */
