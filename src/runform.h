/* runform.h — a run of a model as the user writes it in the form, and the command of the neuromz program that says the
 * same: `generate`, `chat`, `predict` or `test`, or one that looks inside the model (runform.c). The options are in a
 * table, which the form is made of: every one that these commands take. */
#ifndef LAB_RUNFORM_H
#define LAB_RUNFORM_H

#include "backend/running.h"
#include "spec.h"

#define LAB_RUN_COUNT 68

/* the groups, in the order of the form */
#define LAB_RUN_INPUT "Input"
#define LAB_RUN_WRITES "How it writes"
#define LAB_RUN_RESULTS "Results"
#define LAB_RUN_COLUMNS "Columns"
#define LAB_RUN_WINDOWS "Windows of rows"
#define LAB_RUN_PROGRAM "How it runs"

/* two of the fields are no options: what is written into them is several arguments */
#define LAB_RUN_MODELS "models"
#define LAB_RUN_TRAINING "training"

const lab_field *lab_run_field(size_t i);
/* the option of this key: "--length" */
size_t lab_run_find(const char *key);
/* The program takes it for such a model, run this way. */
int lab_run_fits(size_t i, lab_way way, int is_local, const lab_traits *t);
/* It names data: the names that a model shall not write again, what is predicted or tested, or a text or a row that
 * goes through the model; not the given one. */
int lab_run_takes_data(lab_way way, const lab_traits *t);
/* What holds while it is empty, as the program does it: the model's own setting, or a number of the program. Whole, to
 * free; NULL: no memory. */
char *lab_run_default(size_t i, lab_way way, const lab_traits *t, const lab_model *m);
/* "Write text": what the user does */
const char *lab_way_name(lab_way way);

typedef struct lab_runform {
    char *given;      /* the text that the model goes on with or draws, or the numbers; NULL: nothing */
    char *data;       /* the data's name; NULL: none */
    lab_command said; /* the lines of a chat, as the user wrote them */
    lab_option_value options[LAB_RUN_COUNT];
} lab_runform;

void lab_runform_free(lab_runform *f);
/* Write what follows the command's name; the parts say where each comes from (backend/running.h). */
void lab_runform_command(const lab_runform *f, lab_way way, int is_local, const lab_traits *t, lab_command *c);

#endif /* LAB_RUNFORM_H */
