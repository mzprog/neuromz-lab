/* asking.h — the command of a run, read (asking.c); for the backend. */
#ifndef LAB_ASKING_H
#define LAB_ASKING_H

#include "order.h"
#include "running.h"

#define LAB_MOST_STOPS 16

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
    int length, count, top_k, context, steps, batch, sample; /* 0: not given; */
    int has_top_k;
    double temperature, top_p, repetition_penalty, guidance; /* 0 as well, but: */
    int has_guidance;
    int new_only, no_cache, continuation, escape, detach, no_out_header;
    float *inputs; /* of LAB_WAY_NUMBERS */
    int input_count;
} lab_ask;

/* Read it. 0 = ok; -1 = *out says what is wrong with it. Free it in any case. */
int lab_ask_read(lab_ask *a, const lab_running *r, lab_startable *out);
void lab_ask_free(lab_ask *a);
/* Read rows of numbers, a sample in each line, into *x, to free, and their number into *rows. 0 = ok; -1 = why. */
int lab_read_rows(const char *path, int inputs, float **x, int *rows, char *why, size_t n);

#endif /* LAB_ASKING_H */
