/* create.h — a new model, as the neuromz program's `new` makes it (create.c). */
#ifndef LAB_CREATE_H
#define LAB_CREATE_H

#include "command.h"
#include "config.h"

/* How far the text of a vocabulary is on its way to the server, in bytes of this many (0: nothing is sent now); not 0:
 * it shall stop. */
typedef int (*lab_create_fn)(long long done, long long size, void *user);

/* Make the model: on this computer its file, or else on the server that c describes, over a connection of its own; a
 * text for its vocabulary that is a file here is uploaded before, if the server does not have it. *name gets its name:
 * the server's one, when none was wished. 0 = ok; -1 = err says why not, and *part what in the wish is wrong. */
int lab_create_run(const lab_config *c, const lab_wish *w, lab_create_fn fn, void *user, char name[130], int *part,
                   char *err, size_t errn);

#endif /* LAB_CREATE_H */
