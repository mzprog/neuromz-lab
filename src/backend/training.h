/* training.h — a training as the user asks for it, and whether it can be started: by the rules of the neuromz program's
 * `train` (order.c). What a run of a model reads its data by is the same (running.h). */
#ifndef LAB_TRAINING_H
#define LAB_TRAINING_H

#include "command.h"
#include "status.h"

/* The parts of the form, besides LAB_PART_OPTION and its number: the data are their numbers from 0 on. */
#define LAB_PART_VALIDATION 50000 /* and its number */
#define LAB_PART_MODEL (-5)
#define LAB_PART_DATA (-6)  /* all of the data */
#define LAB_PART_NOISE (-7) /* the noise, which is not given */
#define LAB_PART_MISSING (-9) /* another option that is not given: its name is in lab_startable */

/* what the data is for */
typedef enum lab_use {
    LAB_USE_TRAIN = 0,
    LAB_USE_TEST,   /* one source, */
    LAB_USE_PREDICT, /* and of this one only the inputs */
    LAB_USE_OTHER    /* one at most, for something else */
} lab_use;

/* `train ...` */
typedef struct lab_training {
    lab_use use;
    lab_command command; /* what follows it: the data, and the options, those of the whole program among them */
    const char *model;  /* NAME or NAME@LABEL; on this computer a file in this folder, its .nmz may be left out: held
                         * (lab_hold), whole, by each copy; NULL is "" (round 5d: char[LAB_NAME_SIZE], which cut a
                         * longer one, so that another model could be asked for) */
    const char *folder; /* held (lab_hold), whole, by each copy; NULL is "" */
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
    char *error;      /* and why, whole; NULL: nothing is wrong, or there was no memory to say it */
    char missing[24]; /* the option of LAB_PART_MISSING: "--out" */
    /* Of a valid one: */
    int files, datasets;  /* the data on this computer, the patterns and folders among them read; and those on the
                             server, */
    int validations;      /* and what it validates on */
    long long bytes;      /* of the files, those for the validation among them */
} lab_startable;

/* *out is made new: what it had is not freed. */
void lab_training_check(const lab_training *t, lab_startable *out);
/* Its error: free it; copy it (0 = ok; -1 = no memory, and *out is as it was; out is freed first). */
void lab_startable_free(lab_startable *s);
int lab_startable_copy(lab_startable *out, const lab_startable *in);

#endif /* LAB_TRAINING_H */
