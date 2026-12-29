/* submit.h — a training that a server does, as the neuromz program's `train` asks for it (submit.c). */
#ifndef LAB_SUBMIT_H
#define LAB_SUBMIT_H

#include "config.h"
#include "training.h"
#include "layer.h"

/* Send the files that the server does not have, and ask it for the training: `train ... --detach` of the neuromz
 * program, in c's project. calls hear how far the files are, and may stop them. 0 = ok; -1 = *err says why not (whole, to free), and
 * *part what in the training it is about. */
int lab_submit_run(const lab_config *c, const lab_training *t, const lab_layer_calls *calls, lab_started *out,
                   int *part, char **err);

#endif /* LAB_SUBMIT_H */
