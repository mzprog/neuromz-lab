/* create.h — a new model, as the neuromz program's `new` makes it (create.c). */
#ifndef LAB_CREATE_H
#define LAB_CREATE_H

#include "command.h"
#include "config.h"
#include "layer.h"
#include "text.h"

/* Make the model with `new`: on this computer its file, or else on the server of c's profile, in the project in use
 * ("": the profile's); a text for its vocabulary that is a file here is uploaded before, if the server does not have
 * it (calls hear how far that is, and may stop it). *name gets its name: the server's one, when none was wished;
 * *explained the lines that say why the model is as it is, `new --explain`. 0 = ok; -1 = *err says why not (whole, to free), and *part
 * what in the wish is wrong. */
int lab_create_run(const lab_config *c, const char *project, const lab_wish *w, const lab_layer_calls *calls,
                   char name[LAB_NAME_SIZE], int *part, lab_text *explained, char **err);

#endif /* LAB_CREATE_H */
