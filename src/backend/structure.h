/* structure.h — what a model is, read from its file by the NeuroMZ library (structure.c). */
#ifndef LAB_STRUCTURE_H
#define LAB_STRUCTURE_H

#include "status.h"

/* Read a model's file, `size` bytes that may be without the weights, into the facts, the layers and the settings of m.
 * 0 = ok; -1 = err says why not. */
int lab_structure_read(const void *file, size_t size, lab_model *m, char **err);

/* The same of a file on the disk. (*err: the text, whole, to free; without memory for it, NULL.) */
int lab_structure_read_file(const char *path, lab_model *m, char **err);
/* What a model read for a dialog (with its structure) becomes with `add` Transformer blocks more, as the library grows
 * it: its parameters and the bytes of their values. 0 = ok; -1 = err says why not (as the library says it). */
int lab_structure_grown(const lab_model *m, long long add, long long *params, long long *bytes, char *err,
                        size_t errn);
struct nmz_net;
/* Only the settings of a model that is made here (a nmz_net). 0 = ok; -1 = there is no memory. */
int lab_structure_settings(const struct nmz_net *net, lab_fact **settings, size_t *count);

#endif /* LAB_STRUCTURE_H */
