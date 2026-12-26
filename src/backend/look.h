/* look.h — what the neuromz program shows of the inside of a model, line by line as it says it: a sample's pass
 * (look.c), the model's parts (shows.c), what its layers do with a text (texts.c), and which inputs matter
 * (importance.c). What a server's model computes, the server does (lookthere.c); the lines are written here. */
#ifndef LAB_LOOK_H
#define LAB_LOOK_H

#include "there.h"

#include <neuromz.h>

typedef struct lab_look {
    lab_run *x;
    nmz_net *net;         /* of a server's model only what it is: without its weights */
    lab_calling *far;     /* the server; NULL: this computer */
    nmz_explain_opts eo;  /* how a table is written */
    unsigned long long since;
} lab_look;

/* Each does one of them: 0 = ok; -1 = the run's error says why not. */
int lab_look_here(lab_run *x, nmz_net *net);
int lab_look_there(lab_calling *far);

/* ---- for the files that do it */

int lab_look_pass(lab_look *k); /* trace, step and gradcheck */
int lab_look_importance(lab_look *k);
int lab_look_row(lab_look *k);
int lab_look_describe(lab_look *k); /* what `show` says before the weights (describe.c) */
int lab_look_weights(lab_look *k);
int lab_look_filters(lab_look *k);
int lab_look_vocab(lab_look *k);
int lab_look_params(lab_look *k);
int lab_look_gates(lab_look *k);
int lab_look_attention(lab_look *k);
int lab_look_compare(lab_look *k);

/* The library, or the memory, failed. They return -1. */
int lab_look_failed(lab_look *k, int part);
int lab_look_no_memory(lab_look *k);
/* a line of the library's views */
void lab_look_line(const char *line, void *look);
/* so many of a character */
void lab_look_bar(lab_look *k, const char *sign, int count);
/* one of the two ways to write a symbol */
const char *lab_look_sign(const lab_look *k, const char *utf8, const char *ascii);
/* so many characters of the text show */
int lab_look_width(const char *text);
/* the time since it began, "0.2s" */
void lab_look_time(const lab_look *k, char *out, size_t n);
/* the text in the model's units, to free, and how many; NULL: the run's error says why not. `name` is the model's. */
int *lab_look_encode(lab_look *k, const nmz_net *net, const char *text, size_t length, int *count, const char *name);
/* the recurrent layer, or the one with attention, of this number from 1 on; -1: there are fewer */
int lab_look_recurrent(nmz_net *net, int number);
int lab_look_attending(nmz_net *net, int number);

/* a sample's pass, as it is computed */
typedef struct lab_sample {
    nmz_tensor x, t;
    int *ids, *next;     /* a text's units, and each one's next; NULL: it is no text */
    int steps;
    float *image;        /* before the text; */
    int pixels, patches; /* so many values, and positions */
    nmz_train_opts train;
    nmz_explain_seq seq; /* what the view of a text follows */
} lab_sample;

/* Write a whole pass to the file, and say its size. */
int lab_look_save_trace(lab_look *k, const lab_sample *s, const nmz_trace_recorder *rec, const char *what);
/* Say that the file of --out has this. */
void lab_look_say_file(lab_look *k, const char *what, const char *path);
/* Make the file of --out, with its folders; its path into `path`. NULL: the run's error says why not. */
FILE *lab_look_create(lab_look *k, char *path, size_t n);
/* 0 = all of it is written */
int lab_look_finish(lab_look *k, FILE *f, const char *path);

/* ---- the server's part: 0 = ok; -1 = its error, or the run's (lookthere.c) */

int lab_far_open(lab_calling *far, const char *name, nmz_net **net);
/* all the models of the project, to free (also after a failure) */
int lab_far_models(lab_look *k, lab_stored **all, size_t *count);
/* The view of a pass, its lines written into the run's text; and what it says of the model. */
int lab_far_view(lab_look *k, const lab_sample *s, int is_step, double *loss, long *step, lab_text *lines);
/* A pass whose values come here. of a step also the loss after it. */
int lab_far_pass(lab_look *k, int is_step, nmz_trace_recorder *rec, double *loss, double *after, long *step);
int lab_far_gradcheck(lab_look *k, nmz_gradcheck_result *r);
int lab_far_predict(lab_look *k, const float *x, int inputs, float *y, int outputs);
/* The values of these layers (NULL: all), of each row so many columns (0: all), into the net. */
int lab_far_values(lab_look *k, const int *layers, int count, int columns);
/* text NULL: the training data. *units: so many were read; `dataset`: from this one. */
int lab_far_gates(lab_look *k, const char *text, nmz_gate_stats *out, int *units, char *dataset, size_t n);
int lab_far_attention(lab_look *k, const char *text, nmz_attn_stats *out, int **ids, int *units, char *dataset,
                      size_t n);
int lab_far_survival(lab_look *k, const char *model, const int *ids, int steps, nmz_survival *out, double *loss);
/* The ranking of a job; *is_there 0: it is not waited for. */
int lab_far_importance(lab_look *k, const char *groups, nmz_importance *out, int *is_there);
void lab_importance_clear(nmz_importance *imp); /* of one that a server sent */

#endif /* LAB_LOOK_H */
