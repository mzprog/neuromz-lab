/* structure.h — what a model is, read from its file by the NeuroMZ library (structure.c). */
#ifndef LAB_STRUCTURE_H
#define LAB_STRUCTURE_H

#include "status.h"

/* Read a model's file, `size` bytes that may be without the weights, into the facts, the layers and the settings of m.
 * 0 = ok; -1 = err says why not. */
int lab_structure_read(const void *file, size_t size, lab_model *m, char *err, size_t errn);

#endif /* LAB_STRUCTURE_H */
