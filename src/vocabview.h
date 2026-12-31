/* vocabview.h — (round 6a) a text model's units, in two tabs of its page (vocabview.c): how its tokenizer cuts a
 * text (`tokenize TEXT`), and the whole vocabulary of a BPE model (`show vocab --full`): how it was learned, its
 * special, required and merged tokens, and a removal of some of them before the model trains (`vocab remove`: what
 * would go first, then a question, then the removal). On a server the capabilities tokenize and vocab-review; the
 * removal for a user who may train in the project. A third tab tells the units most likely to come next after a text
 * (`predict TEXT --top N`), with their probabilities. */
#ifndef LAB_VOCABVIEW_H
#define LAB_VOCABVIEW_H

#include "backend/status.h"
#include "changer.h"
#include "table.h"

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_unit {
    long long id;     /* -1: not in the vocabulary */
    char *text;       /* as the program shows it: ␣ for a space, \xNN a byte; whole */
    char *bytes;      /* in hexadecimal */
    char *what;       /* "special", "required", "byte", "= L + R": what it is built on; "" */
} lab_unit;

typedef struct lab_units {
    lab_unit *all;
    size_t count;
} lab_units;

typedef struct lab_next {
    long long id;     /* -1: none was told */
    char *text;       /* as the program shows it */
    double p;         /* its probability, 0 to 1 */
} lab_next;

typedef struct lab_vocab_view {
    struct lab_app *app;
    lab_changer *changer;  /* the page's: it says what became of something */
    char model[LAB_NAME_SIZE]; /* whose they are; "": none */
    int is_version;        /* (a version stays as it is) */

    /* its tab of a text cut into units */
    nodis_node *text, *cut, *summary;
    lab_table units;
    lab_units found;
    int is_cutting;

    /* (round 6a) its tab of the most likely next units: `predict TEXT --top N` */
    nodis_node *guess_text, *count_row, *count, *guess, *guess_summary;
    lab_table nexts;
    lab_next *next;
    size_t next_count;
    int is_guessing;
    int has_tokens;        /* (its units are tokens, not characters) */

    /* its tab of the vocabulary */
    nodis_node *facts, *refusal, *again;
    lab_table vocabulary;
    nodis_node *remove;    /* among the table's tools while some are selected */
    lab_units all;
    int is_read, is_reading, is_removing;
    int has_failed;        /* the last reading: it is read again when the user asks */
    int is_editable;
    char *why_not;         /* the program's or the server's words, whole; NULL: none */
    char *after_read;      /* what a removal came to: said again once the vocabulary is read anew */
    char **going;          /* the tokens the user asked to remove, as they were shown */
    size_t going_count;
} lab_vocab_view;

/* The tabs are there: the view goes into them. */
void lab_vocab_build(lab_vocab_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tokenize_tab,
                     nodis_node *predict_tab, nodis_node *vocabulary_tab, const nodis_theme *t);
/* Free it, and what is not in the tree now: before the window. */
void lab_vocab_free(lab_vocab_view *x);
/* Another model (or "": none); is_version: NAME@LABEL. What is shown of the one before goes. */
void lab_vocab_open(lab_vocab_view *x, const char *model, int is_version);
/* The tab in front: show it. The vocabulary is read when it is first shown, and after a removal. */
void lab_vocab_show_units(lab_vocab_view *x);
/* (the count of the most likely: on this computer, and on a server with count-options; another one gives its 10) */
void lab_vocab_show_predict(lab_vocab_view *x, const lab_model *m);
void lab_vocab_show_vocabulary(lab_vocab_view *x);
/* Where they can be: a model with units (a text model), on this computer or on a server with the capability. */
int lab_vocab_may_tokenize(const lab_status *s, const lab_model *m);
int lab_vocab_may_review(const lab_status *s, const lab_model *m);
/* A text model's next units: here, or for a user who may read in the project (as models.predict needs). */
int lab_vocab_may_predict(const lab_status *s, const lab_model *m);

#endif /* LAB_VOCABVIEW_H */
