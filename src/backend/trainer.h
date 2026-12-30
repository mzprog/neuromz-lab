/* trainer.h — a training on this computer, as the neuromz program's `train` does it (trainer.c). */
#ifndef LAB_TRAINER_H
#define LAB_TRAINER_H

#include "config.h"
#include "training.h"

/* Do it, and save the model: into the file of -o, or its own. It has the NeuroMZ library until it ends, but lets others
 * use it between two batches. *run says how far it is, and fn is told now and then; when that returns 1, it ends after
 * the batch, and the model is saved as it is then. 0 = ok, and run->outcome says how it ended; -1 = *err says why not (whole, to free),
 * and *part what in the training it is about. */
typedef int (*lab_trainer_fn)(const lab_local_run *run, void *user);
int lab_trainer_run(const lab_config *c, const lab_training *t, lab_trainer_fn fn, void *user, lab_local_run *run,
                    int *part, char **err);
/* A run's texts: free them; copy them (0 = ok; -1 = no memory, and *out is as it was). out is freed first. */
void lab_local_run_free(lab_local_run *run);
int lab_local_run_copy(lab_local_run *out, const lab_local_run *in);
/* The file of a model in this folder: its .nmz may be left out. Whole, to free; NULL: there is no memory for it. */
char *lab_trainer_find(const char *folder, const char *model);

#endif /* LAB_TRAINER_H */
