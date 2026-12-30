/* running.h — a run of a model as the user asks for it, whether it can be done, by the rules of the neuromz program's
 * `generate`, `chat`, `predict` and `test`, and of the commands that look inside a model (asking.c), and what comes of
 * it (result.c). */
#ifndef LAB_RUNNING_H
#define LAB_RUNNING_H

#include "training.h"

/* the ways that the program has to run a model, and to look inside it */
typedef enum lab_way {
    LAB_WAY_WRITE = 0, /* generate: a text model goes on with a text */
    LAB_WAY_CHAT,
    LAB_WAY_DRAW,      /* generate: images from a text */
    LAB_WAY_IMAGE,     /* generate: an image from an image */
    LAB_WAY_NUMBERS,   /* predict X1 ... Xn */
    LAB_WAY_ROWS,      /* predict --rows */
    LAB_WAY_SAMPLE,    /* predict --sample */
    LAB_WAY_FILE,      /* predict --data */
    LAB_WAY_TEST,
    LAB_WAY_IMPORTANCE, /* show importance */
    LAB_WAY_TRACE,
    LAB_WAY_STEP,
    LAB_WAY_GRADCHECK,
    LAB_WAY_COMPARE,
    LAB_WAY_ROW,       /* show sample N */
    LAB_WAY_WEIGHTS,   /* and the other views of `show` */
    LAB_WAY_FILTERS,
    LAB_WAY_VOCAB,
    LAB_WAY_PARAMS,
    LAB_WAY_GATES,
    LAB_WAY_ATTENTION,
    LAB_WAY_COUNT
} lab_way;

/* the command: "generate" */
const char *lab_way_command(lab_way way);
/* what it is called in the JSON of a run: the command, too, but "show sample" with its view */
const char *lab_way_mode(lab_way way);
/* It looks inside the model: its text is a table, whose lines are not broken. */
int lab_way_looks(lab_way way);
/* It takes one sample: numbers, a text, or a row of data. */
int lab_way_takes_sample(lab_way way);
/* The program runs such a model this way. */
int lab_way_fits(lab_way way, const lab_traits *t);

/* The user can stop it before its end, as in the program: a text that is written; and a job of the server goes on then,
 * but is not waited for. */
int lab_way_can_stop(lab_way way, int is_local, int writes_file);

/* The part of the form that is no option, but stands alone in the command: the text, the numbers, or the data. */
#define LAB_PART_GIVEN 90000

typedef struct lab_running {
    lab_way way;
    lab_training base; /* the model, what is known of it and of the data on the server; and what follows the command's
                          name: its texts have their escapes, \n and \\ */
    int may_upload;    /* the user's role lets files be sent to the server, and models be changed there */
} lab_running;

/* It is empty then. */
void lab_running_free(lab_running *r);
/* a copy; NULL: no memory */
lab_running *lab_running_copy(const lab_running *r);
/* Whether it can be done; `part` is LAB_PART_GIVEN, LAB_PART_OPTION and a number, or LAB_PART_MODEL. */
void lab_running_check(const lab_running *r, lab_startable *out);

/* "accuracy", "96.4%": whole; never NULL (a class name's value is "") */
typedef struct lab_number {
    char *name, *value;
} lab_number;

typedef struct lab_written {
    char *path;  /* whole */
    void *bytes; /* of an image: what was written there, */
    size_t size; /* so many */
} lab_written;

/* What came of a run. What it has none of is NULL and 0. */
typedef struct lab_result {
    char *text;  /* what the model wrote, or the numbers, as the program prints them */
    char *notes; /* what there is to say about it, a line for each */
    lab_written *files; /* that were written */
    size_t file_count;
    int are_images;
    lab_number *numbers; /* a test's figures, or the outputs for one sample */
    size_t number_count;
    int classes;            /* of the next two */
    long long *confusion;   /* how often a class (the rows) was taken for a class (the columns) */
    lab_number *class_names; /* (without values; NULL: they have only numbers, from 1 on) */
    char job[32];           /* the server's that did it, or still does */
    int is_stopped;         /* by the user, before its end */
    unsigned long long seed; /* the one that was given, or that took its place */
    char *given;            /* the text that a file gave to the model */
    char *output;           /* what the model wrote, or the outputs, as a value in JSON (record.c) */
    char *table;            /* the predictions with the names of their columns, when they are not the text */
} lab_result;

void lab_result_free(lab_result *r); /* (NULL is allowed) */
void lab_result_clear(lab_result *r); /* it is empty then */

/* ---- a chat */

/* what happens in it, in this order: a line of the user, the pieces of the answer, its end */
typedef enum lab_talk {
    LAB_TALK_OPEN = 0, /* it can begin; the text is about how the model answers */
    LAB_TALK_LINE,     /* a line of the user: it is answered now */
    LAB_TALK_PIECE,
    LAB_TALK_DONE,
    LAB_TALK_NOTE,     /* something about the chat: a new conversation, old lines that are dropped */
    LAB_TALK_REFUSED   /* the line got no answer: why */
} lab_talk;

#endif /* LAB_RUNNING_H */
