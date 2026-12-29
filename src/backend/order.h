/* order.h — a training's command, read (order.c); for the backend. */
#ifndef LAB_ORDER_H
#define LAB_ORDER_H

#include "sources.h"
#include "training.h"

#include <neuromz.h>

#define LAB_MOST_VALIDATIONS 16
#define LAB_MOST_TAGS 4

/* All texts are the command's, and stay for as long as that does. */
typedef struct lab_order {
    lab_sources data, validation; /* every file, with the part of the form that it comes from */
    lab_command options;          /* the options of training, as they were typed: a server reads them itself */
    nmz_train_opts train;         /* and what they change here */
    unsigned mask;

    const char *inputs, *targets;
    int resize;
    double noise;        /* 0: none */
    int windowed;
    nmz_window_opts window;
    const char *val_rows;
    int header;          /* -1: as the file says */
    int64_t limit;       /* 0: none */

    int shuffle_files;
    int64_t shuffle_files_from; /* 0: not given */
    int has_seed;
    unsigned long long seed;
    const char *normalize_from, *normalize_groups;
    int normalize_part; /* of the form */
    const char *sample;
    int64_t sample_length;                   /* 0: not given */
    long checkpoint_epochs, checkpoint_minutes; /* -1: not given */
    const char *device;

    int stages, no_split, no_compress;
    const char *as, *label, *keep_alive, *gpu_driver, *cpu_kernels, *batch, *output;
    const char *tags[LAB_MOST_TAGS];
    int tag_count;
} lab_order;

/* Read it. `train` begins with the settings of the model, if they are at hand (else NULL). 0 = ok; -1 = *out says what
 * is wrong with it. Free it in any case. */
int lab_order_read(lab_order *o, const lab_training *t, const nmz_train_opts *train, lab_startable *out);
void lab_order_free(lab_order *o);

#endif /* LAB_ORDER_H */
