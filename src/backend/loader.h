/* loader.h — data of this computer for the NeuroMZ library, as the neuromz program reads it for a model, and the device
 * that it computes on (loader.c). */
#ifndef LAB_LOADER_H
#define LAB_LOADER_H

#include "config.h"
#include "order.h"

/* how one source is read; all 0: as the training data of `train` */
typedef struct lab_loading {
    int validates;            /* "mnist" is its test set, and the windows are those of the validation */
    int learns;               /* the model may learn the names of its classes from it */
    int inputs_only;          /* it needs no targets */
    int wants_names;          /* those of the inputs, too */
    int limit;                /* so many samples at most; 0: all */
    unsigned long long seed;  /* of the noise */
} lab_loading;

/* Read a source that was checked (order.h) into *out, to free. 0 = ok; -1 = err says why not. */
int lab_load(nmz_net *net, const lab_order *o, const lab_traits *t, const char *spec, const lab_loading *how,
             nmz_dataset **out, char *err, size_t errn);
/* The device and how it computes, for this thread; NULL or "": as the profile says. 0 = ok; -1 = nmz_last_error() says
 * why not. */
int lab_choose_device(const lab_config *c, const char *device, const char *driver, const char *kernels);

#endif /* LAB_LOADER_H */
