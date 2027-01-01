/* netview.h — (round 6c) the Network tab of a model's page (netview.c): the network explorer. The user walks through
 * the whole network, whatever its size: its stages (a layer, or a part of one) as columns of neurons, drawn as circles,
 * with their weights as the lines between them, several stages at once. A bar at the top names every stage; a click on
 * one shows a spinner until what is to show there has come, and then goes there. A click on a neuron shows its bias (and
 * its Input, Z and A for a sentence that was run through the network); a click on a line shows its weight. Only what is
 * near the view is read (here from the model's file, slice by slice; on a server only the slices asked for), and what the
 * view has left is freed: the explorer holds at most the numbers that Lab's setting explore_memory_kb lets it hold. A
 * sentence and a token position light the neurons up by their A. It only shows: nothing of the model changes.
 *
 * Here and on a server with the capability explore, for a user who may read in the project (models.stages,
 * models.stage_weights and models.stage_values are read requests); not on an older server. The neuromz program shows the
 * same with `show stages`, `show weights --stage` and `show values`. */
#ifndef LAB_NETVIEW_H
#define LAB_NETVIEW_H

#include "backend/backend.h"
#include "backend/status.h"
#include "changer.h"

#include <nodis/nodis.h>

struct lab_app;

/* numbers that the explorer holds, or waits for */
typedef struct lab_net_held {
    struct lab_net_held *next;
    int is_values;        /* the Input, Z and A of slice's neurons (in_* 0), else their weights and biases */
    lab_slice slice;
    float *numbers;       /* NULL while they are on their way, or when they could not be read */
    size_t count;         /* how many it holds, or will: what it counts for against the setting */
    size_t weights;       /* (weights) of them the weights; the biases follow */
    long long kernel;     /* (weights) numbers on each line */
    long long tag;        /* its ask's, while it is on its way; 0: it came */
    unsigned long long used; /* the last view that wanted it */
    int failed;           /* it could not be read: it is not asked again for this view */
} lab_net_held;

/* what is drawn: a neuron of a column (0: the net's input, s + 1: stage s), and a line */
typedef struct lab_net_dot {
    int column;
    long long unit;
} lab_net_dot;
typedef struct lab_net_line {
    int from, to;         /* graph nodes */
    int stage;            /* the stage the line goes into */
    long long unit, input; /* its neuron, and its source's */
} lab_net_line;

typedef struct lab_net_view {
    struct lab_app *app;
    lab_changer *changer;  /* the page's: it says what became of something */
    nodis_node *page;      /* the page's scroll: the graph is as high as it lets it be */
    char model[LAB_NAME_SIZE]; /* whose it is; "": none */
    int is_local;
    int reads_text;        /* a sentence can go through it */

    nodis_node *body, *sentence_row, *sentence, *run, *pick;
    nodis_node *bar, *bar_row, *loader, *heads, *heads_row, *graph, *info, *facts;
    nodis_node **stage_buttons, **head_labels; /* for each column */

    /* the model, as the explorer read it */
    lab_net_stage *stages;
    int stage_count;
    int epoch;             /* its opening (0: not open yet) */
    int is_open, is_opening;
    long long mark;        /* what tells another model: here the file's time, on a server its version, as a status told
                              it last (is_marked: it did) */
    int is_marked;
    long long input_count; /* the net's input: the neurons of column 0 */

    /* the view, in logical pixels: its size, and where it is */
    double width, height;
    double page_height;    /* the page's, as it showed last */
    double vx;             /* from the input column's left: the view's left edge */
    double *offset;        /* for each column, the neuron at the top of the view (a fraction: partly there) */
    int jump_to;           /* the column that the layer bar goes to, once what shows there has come; -1: none */
    double jump_vx;
    unsigned long long jump_began; /* lab_clock, when it was clicked */
    double jump_ms;        /* the last one: from the click to the graph drawn there */
    int loads;             /* how many it made: the first view, and each jump */

    /* what is drawn, by graph node and by link */
    lab_net_dot *dots;
    size_t dot_count, dot_room;
    lab_net_line *lines;
    size_t line_count, line_room;
    int first_column, last_column; /* shown (last < first: none) */
    lab_net_dot chosen;    /* the neuron chosen (column -1: none), */
    int has_chosen_line;   /* or the line: */
    lab_net_line chosen_line;

    /* the memory: what is held, against the setting */
    lab_net_held *held;
    size_t held_numbers;   /* held and on their way */
    size_t most_numbers;   /* the setting, in numbers */
    size_t peak_numbers;   /* the most it held since it was opened */
    unsigned long long views;
    long long next_tag;
    int is_short;          /* what is in view did not all fit in the setting */
    char *read_error;      /* why something could not be read, whole; NULL: nothing */

    /* the sentence that went through it */
    char *text;            /* its bytes, as the program reads a typed one; NULL: none */
    size_t text_n;
    long long pos;         /* the token asked for; -1: the last */
    long long read_pos;    /* the one read (-1: none yet) */
    char **labels;         /* its tokens, as `tokenize` shows them */
    size_t label_count;
    long long values_tag;  /* the pass on its way; 0: none */
    unsigned values_gen;   /* another text or position: the values held before are not of it */
    int lit;               /* the neurons light up by their A */

    /* the mouse */
    float press_x, press_y; /* window pixels */
    int pressed_dot;       /* the graph node pressed; -1: the background */
    int is_dragging;
} lab_net_view;

/* The tab is there: the view goes into it; page is the page's scroll. */
void lab_net_build(lab_net_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tab, nodis_node *page,
                   const nodis_theme *t);
/* Free it, and what is not in the tree now: before the window, after the backend (which ends the explorer). */
void lab_net_free(lab_net_view *x);
/* Another model (or "": none): what was read of the one before goes. */
void lab_net_open(lab_net_view *x, const char *model, int is_local);
/* What a status tells of the model: a change of it (another version, the file saved) has it read again. */
void lab_net_know(lab_net_view *x, const lab_model *m);
/* The tab in front: show it (the first time, the model is read). */
void lab_net_show(lab_net_view *x);
/* here, or on a server with explore for a user who may read in the project */
int lab_net_may(const lab_status *s, const lab_model *m);
/* the numbers it holds, and may hold */
size_t lab_net_held_numbers(const lab_net_view *x);

#endif /* LAB_NETVIEW_H */
