/* trainform.h — a training as the user writes it in the form, and the command `train` of the neuromz program that says
 * the same (trainform.c). The options are in a table, which the form is made of: every one that the command takes. */
#ifndef LAB_TRAINFORM_H
#define LAB_TRAINFORM_H

#include "backend/training.h"
#include "spec.h"

#define LAB_TRAIN_OWN 39      /* the options that only `train` has */
#define LAB_TRAIN_SETTINGS 24 /* and those that a model keeps, too: the last of lab_options */
#define LAB_TRAIN_COUNT (LAB_TRAIN_OWN + LAB_TRAIN_SETTINGS)

/* where an option holds, a bit for each: lab_field's kinds */
#define LAB_TRAIN_ON_SERVER 1u
#define LAB_TRAIN_HERE 2u

/* the groups, in the order of the form */
#define LAB_TRAIN_MODEL "Model"
#define LAB_TRAIN_DATA "Data"
#define LAB_TRAIN_COLUMNS "Columns"
#define LAB_TRAIN_WINDOWS "Windows of rows"
#define LAB_TRAIN_IMAGES "Images"
#define LAB_TRAIN_WHILE "While it trains"
#define LAB_TRAIN_PROGRAM "How it runs"

const lab_field *lab_train_field(size_t i);
int lab_train_fits(size_t i, int is_local);
/* the setting of a model that holds while this option is empty; NULL: it is none */
const char *lab_train_setting(size_t i);
/* the option of this key: "--as" */
size_t lab_train_find(const char *key);

typedef struct lab_trainform {
    lab_command data, validation; /* what is named for each; "": a row that is still empty */
    lab_option_value options[LAB_TRAIN_COUNT];
} lab_trainform;

/* Write what follows `train`; the parts say where each comes from (backend/training.h). */
void lab_trainform_command(const lab_trainform *f, int is_local, lab_command *c);
/* the options --tag of a field "a, b": one for each */
void lab_add_tags(lab_command *c, const char *text, int part);
/* "neuromz --profile lab -m mzb train day*.csv --epochs 3", to free; NULL: no memory. word: the program's command.
 * profile "": the default one. */
char *lab_command_line(const char *profile, const char *model, const char *word, const lab_command *c);

#endif /* LAB_TRAINFORM_H */
