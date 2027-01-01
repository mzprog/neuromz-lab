/* explore.h — (round 6c) what the network explorer asks of a model, and what comes of it (backend.h:
 * lab_backend_explore). The command layer's nmzc_explore_* read it, as the neuromz program's `show stages`, `show weights
 * --stage` and `show values` do: here a model's file slice by slice, on a server only the slices that are asked for
 * (capability explore). Numbers are 0-based here: stages, neurons, token positions. */
#ifndef LAB_EXPLORE_H
#define LAB_EXPLORE_H

#include <stddef.h>

/* what a stage's lines are (the layer's NMZC_LINKS_*) */
enum { LAB_LINKS_NONE = 0, LAB_LINKS_DENSE, LAB_LINKS_ONE_TO_ONE, LAB_LINKS_KERNEL, LAB_LINKS_TABLE };

/* a stage: a column of neurons, a layer or a part of one ("block 3 · ffn hidden"), as the layer tells it */
typedef struct lab_net_stage {
    char *name;         /* whole */
    char *activation;   /* of its A ("relu", ...); NULL: A = Z */
    int layer;          /* the net's layer it is of */
    int source;         /* the stage it reads; -1: the net's input (the tokens, the input values) */
    long long units;    /* its neurons */
    long long inputs;   /* its source's (a table's: the vocabulary's size) */
    int links;          /* LAB_LINKS_* */
    long long kernel;   /* numbers on each line: a kernel's kh x kw, else 1 (0: no weights) */
    int has_bias, has_values;
} lab_net_stage;

/* some of a stage's weights: its neurons [from, from + count), their source's [in_from, in_from + in_count) (of a
 * table the token ids; of a one-to-one stage the same neurons); in_count 0: its biases alone */
typedef struct lab_slice {
    int stage;
    long long from, count, in_from, in_count;
} lab_slice;

/* a stage's neurons whose Input, Z and A are asked for */
typedef struct lab_neurons {
    int stage;
    long long from, count;
} lab_neurons;

enum { LAB_EXPLORED_OPENED = 0, LAB_EXPLORED_WEIGHTS, LAB_EXPLORED_VALUES };

/* what came, on the window's loop; valid during the call */
typedef struct lab_explored {
    int what;           /* LAB_EXPLORED_* */
    long long tag;      /* the ask's (OPENED: 0) */
    const char *error;  /* NULL: it came; else why not, whole (the layer's words, a server's as it wrote them) */
    int epoch;          /* the opening it was read from: 1 the first, and one more each time the model is opened again
                           because it changed */
    /* OPENED: the stages (epoch > 1: of the model as it is now, which changed since the last) */
    const lab_net_stage *stages;
    int stage_count;
    /* WEIGHTS: what was asked; numbers: count x in_count x kernel weights (row-major: neuron, source neuron, kernel),
     * then count biases (zeros when the stage has none). VALUES: for each ask in turn, count Inputs, count Zs, count As */
    lab_slice slice;
    const lab_neurons *asked;
    int asked_count;
    float *numbers;     /* malloc'd: the one called takes them (sets it NULL), or they are freed after the call */
    size_t number_count;
    size_t weight_count; /* WEIGHTS: of them the weights, the biases after them (count x in_count x kernel; a
                            one-to-one stage's count x kernel; none for the biases alone, or a stage without weights) */
    /* VALUES: the text's tokens, as `tokenize` shows them, and the position that was read */
    const char *const *labels;
    size_t label_count;
    long long pos;
} lab_explored;

typedef void (*lab_explored_fn)(lab_explored *e, void *user);

#endif /* LAB_EXPLORE_H */
