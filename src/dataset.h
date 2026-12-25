/* dataset.h — a dataset: a small view with all that the server tells about it, and the dialog that makes another one
 * from it (dataset.c). */
#ifndef LAB_DATASET_H
#define LAB_DATASET_H

#include "backend/status.h"

struct lab_app;
struct lab_project_view;

void lab_dataset_open(struct lab_app *app, const lab_stored *x);
/* Ask for a name and a file with columns, and make the new dataset from this one of the open project. */
void lab_dataset_derive(struct lab_project_view *v, const char *name);

#endif /* LAB_DATASET_H */
