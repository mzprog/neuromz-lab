/* training.h — a training as the user asks for it, and whether it can be started: by the rules of the neuromz program's
 * `train` (order.c). */
#ifndef LAB_TRAINING_H
#define LAB_TRAINING_H

#include "command.h"
#include "status.h"

/* The parts of the form, besides LAB_PART_OPTION and its number: the data are their numbers from 0 on. */
#define LAB_PART_VALIDATION 50000 /* and its number */
#define LAB_PART_MODEL (-5)
#define LAB_PART_DATA (-6)  /* all of the data */
#define LAB_PART_NOISE (-7) /* the noise, which is not given */

/* `train ...` */
typedef struct lab_training {
    lab_command command; /* what follows it: the data, and the options, those of the whole program among them */
    char model[130];     /* NAME or NAME@LABEL; on this computer a file in this folder, its .nmz may be left out */
    char folder[1024];
    int is_local;
    lab_traits traits;    /* the model's, */
    int knows_model;      /* if they are known; else it cannot be started */
    lab_command datasets; /* the names of those on the server, */
    int knows_datasets;   /* if they are known */
} lab_training;

/* It is empty then. */
void lab_training_free(lab_training *t);
/* a copy; NULL: no memory */
lab_training *lab_training_copy(const lab_training *t);

typedef struct lab_startable {
    int is_valid;
    int part;         /* what is wrong, a LAB_PART_..., */
    char error[1200]; /* and why */
    /* Of a valid one: */
    int files, datasets;  /* the data on this computer, the patterns and folders among them read; and those on the
                             server, */
    int validations;      /* and what it validates on */
    long long bytes;      /* of the files, those for the validation among them */
} lab_startable;

void lab_training_check(const lab_training *t, lab_startable *out);

#endif /* LAB_TRAINING_H */
