/* submit.h — a training that a server does, as the neuromz program's `train` asks for it (submit.c). */
#ifndef LAB_SUBMIT_H
#define LAB_SUBMIT_H

#include "config.h"
#include "training.h"
#include "upload.h"

/* Send the files that the server does not have, and ask it for the training, over a connection of its own. epochs: the
 * model's own ones, for the text about the plan; 0: not known. 0 = ok; -1 = err says why not, and *part what in the
 * training it is about. */
int lab_submit_run(const lab_config *c, const lab_training *t, long long epochs, lab_sent_fn fn, void *user,
                   lab_started *out, int *part, char *err, size_t errn);

#endif /* LAB_SUBMIT_H */
