/* newproject.h — the dialog that creates a project (newproject.c). */
#ifndef LAB_NEWPROJECT_H
#define LAB_NEWPROJECT_H

struct lab_app;

/* Its fields are the name and, for a user who may choose it, the owner. */
void lab_new_project_open(struct lab_app *app);

#endif /* LAB_NEWPROJECT_H */
