/* results.h — what came of the runs of a model, the newest first: a card for each, which stays until the user removes
 * it, and which can be copied and saved as JSON (results.c). */
#ifndef LAB_RESULTS_H
#define LAB_RESULTS_H

#include "backend/record.h"
#include "backend/running.h"
#include "backend/text.h"
#include "card.h"

struct lab_app;
typedef struct lab_results lab_results;

typedef struct lab_outcome {
    lab_results *list;
    lab_card card;
    nodis_node *time;   /* at the right of its title */
    nodis_node *busy;   /* while it runs; then NULL */
    nodis_node *text;   /* what the model writes; NULL: nothing yet */
    lab_text written;
    lab_record *record; /* all of it, as JSON */
    char job[32];
    unsigned long long since;
    lab_written *images; /* that are still to load: the page has to show for it */
    nodis_node **places; /* one for each */
    size_t image_count;
} lab_outcome;

struct lab_results {
    struct lab_app *app;
    nodis_node *view, *head, *list; /* the view is not in the tree yet */
    nodis_node *copy, *save, *remove; /* the buttons for all */
    lab_outcome **all; /* the newest first */
    size_t count;
    lab_export *export; /* what the user chooses a place for */
    int is_exporting;   /* that, or it is written now */
    int is_copy;        /* for the clipboard */
    char *saved;        /* what is told when it is written, whole; NULL: nothing (or no memory) */
    /* what came of a copy or an export, set by the page */
    void (*told)(const char *text, int is_wrong, void *user);
    void *user;
};

void lab_results_build(lab_results *r, struct lab_app *app, const nodis_theme *t);
/* before the window */
void lab_results_free(lab_results *r);
/* A run begins: `title` is the model and what it does, `command` the program's, and the record is the list's from here
 * on. NULL: no memory. */
lab_outcome *lab_results_begin(lab_results *r, const char *title, const char *command, lab_record *record);
/* What it is at, and what was written since the last time. */
void lab_outcome_go_on(lab_outcome *o, const char *phase, const char *more);
/* It is over; error NULL: it went well. What is in the result is taken. */
void lab_outcome_end(lab_outcome *o, const char *error, lab_result *result);
/* The page shows now. */
void lab_results_open(lab_results *r);
/* a copy of a text in which every byte that is none of a character is replaced, to free; NULL: no memory */
char *lab_clean_text(const char *text);
/* A text that comes piece by piece shows in this textview, which gets as high as it needs, up to a limit: the piece,
 * which can also end within a character, was added to `all`. */
void lab_write_piece(nodis_node *view, const lab_text *all, const char *piece);
/* That was all of it. */
void lab_end_writing(nodis_node *view, const lab_text *all);

#endif /* LAB_RESULTS_H */
