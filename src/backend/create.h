/* create.h — a new model, as the neuromz program's `new` makes it (create.c). */
#ifndef LAB_CREATE_H
#define LAB_CREATE_H

#include "command.h"
#include "config.h"
#include "text.h"
#include "upload.h"

/* Make the model: on this computer its file, or else on the server that c describes, over a connection of its own; a
 * text for its vocabulary that is a file here is uploaded before, if the server does not have it. *name gets its name:
 * the server's one, when none was wished; *explained the lines that say why the model is as it is, `new --explain`.
 * 0 = ok; -1 = err says why not, and *part what in the wish is wrong. */
int lab_create_run(const lab_config *c, const lab_wish *w, lab_sent_fn fn, void *user, char name[130], int *part,
                   lab_text *explained, char *err, size_t errn);

/* a name that nobody has taken, as the neuromz program gives one */
void lab_name_new_model(char *out, size_t n);

#endif /* LAB_CREATE_H */
