/* changefile.h — what is changed in a model's file on this computer, as the neuromz program does it without a server:
 * `models copy`, `models grow`, `reinit`, `set` and `save` (changefile.c). */
#ifndef LAB_CHANGEFILE_H
#define LAB_CHANGEFILE_H

#include "change.h"

#include <stddef.h>

/* one of LAB_CHANGE_COPY, GROW, REINIT and SET: the others need a server */
int lab_change_is_of_file(lab_change_kind kind);
/* Make it, in the model c->name of the folder c->project; a new file (c->other) is a path, which starts in that folder
 * if it is not a whole one. The file stays as it was until all of the new one is written. 0 = ok; -1 = err says why
 * not. */
int lab_change_file(const lab_change *c, char *err, size_t errn);

/* The value of `set length` and `set temperature`; 0: none. They return NULL, or what is wrong with it. */
const char *lab_read_length(const char *value, long long *out);
const char *lab_read_temperature(const char *value, double *out);

#endif /* LAB_CHANGEFILE_H */
