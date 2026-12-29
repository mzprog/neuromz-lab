/* asking.h — the command of a run, read (asking.c); for the backend. */
#ifndef LAB_ASKING_H
#define LAB_ASKING_H

#include "order.h"
#include "running.h"

#include <stdint.h>

#define LAB_MOST_STOPS 16
#define LAB_MOST_MODELS 6

/* All texts stay for as long as it does. */
typedef struct lab_ask {
    lab_command own;   /* the command, its texts without escapes */
    lab_training rest; /* what of it the data and the device are chosen with, and that read: */
    lab_order o;
    int data_part;     /* of the form, that the data comes from */

    const char *text; /* NULL: none was given */
    const char *text_file, *image, *out, *run, *rows;
    const char *end; /* NULL: the model's; "": none */
    const char *stops[LAB_MOST_STOPS];
    int stop_count;
    int64_t length, count, top_k, context, steps, batch, sample; /* 0: not given; */
    int has_top_k;
    double temperature, top_p, repetition_penalty, guidance; /* 0 as well, but: */
    int has_guidance;
    int new_only, no_cache, continuation, escape, detach, no_out_header;
    float *inputs; /* of LAB_WAY_NUMBERS, or a sample's */
    int64_t input_count;

    /* what the commands that look inside a model have besides: */
    char *const *targets;  /* the values of --target, */
    int target_count;
    const char *models[LAB_MOST_MODELS]; /* of compare, the first one is the run's */
    int model_parts[LAB_MOST_MODELS], model_count; /* of the form */
    const char *groups, *at;
    int64_t layer, head, unit, from, chars, repeats, drawn; /* 0: not given; `drawn`: importance's --sample */
    int64_t pos;                                            /* -1: not given */
    int full, explain, ascii, verbose, no_weights;
} lab_ask;

/* Read it. 0 = ok; -1 = *out says what is wrong with it. Free it in any case. */
int lab_ask_read(lab_ask *a, const lab_running *r, lab_startable *out);
void lab_ask_free(lab_ask *a);
/* Read rows of numbers, a sample in each line, into *x, to free, and their number into *rows. 0 = ok; -1 = why. */
int lab_read_rows(const char *path, int64_t inputs, float **x, int64_t *rows, char *why, size_t n);

#endif /* LAB_ASKING_H */
