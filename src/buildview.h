/* buildview.h — (round 6b) a tab of a text model's page (buildview.c): a text built one unit at a time, as the neuromz
 * program's `generate TEXT --top N` builds it. The user gives a text to begin with and how many candidates a list has,
 * and starts: the text so far shows above the model's most likely next units, each with its probability, and a click
 * on one adds it and lists the next ones. End shows the whole text, to copy, and how many units were chosen. Here, and
 * on a server with the capability predict-ids for a user who may read in the project (as models.predict needs). */
#ifndef LAB_BUILDVIEW_H
#define LAB_BUILDVIEW_H

#include "backend/backend.h"
#include "backend/status.h"
#include "backend/text.h"
#include "changer.h"
#include "collections.h"
#include "table.h"

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_build_view {
    struct lab_app *app;
    lab_changer *changer;  /* the page's: it says what became of something */
    char model[LAB_NAME_SIZE]; /* whose it is; "": none */

    nodis_node *body;
    nodis_node *prime, *count, *start, *end, *summary;
    nodis_node *so_far_title, *so_far; /* the text so far, or once it has ended the whole text: a text view */
    nodis_node *copy;      /* (after the end) */
    lab_table nexts;       /* the candidates: a click on one adds it */

    lab_built_unit *next;  /* the list, its labels in `labels`, each ended by a NUL */
    size_t next_count;
    lab_text labels;
    lab_text text;         /* the text so far, its bytes */
    lab_text last;         /* the label of the last one chosen ("": none) */
    long long chosen;
    int tokens;            /* the model's units are tokens, not characters */
    int is_building;       /* a text is begun, and not ended */
    int is_waiting;        /* what was asked is on its way: a click waits for it */
    int is_ended;          /* End showed the whole text */
    long long mark;        /* what tells another model: here the file's time, on a server its version; as a status
                              told it last, */
    long long begun_mark;  /* and when the text began */
    int is_marked, is_begun_marked; /* (a status told it) */

    /* (round 6d) a collection of this model as the context (RAG): the program's `generate TEXT --context NAME --k N
     * --prompt-only` gives the text that the model reads, the nearest items in the model's layout before the text,
     * and the text is built after that. Here, and on a server with the capability collections for one who reads. */
    nodis_node *context_row, *context, *context_k, *line; /* (before the line of Start) */
    nodis_node *used;      /* the items that it used, above the text so far */
    lab_coll *colls;       /* the collections of the project, or of the folder, that are this model's */
    size_t coll_count, coll_total; /* (this model's first, then the others: all of them to free) */
    int is_listing, is_listed;
    unsigned long long listed_at; /* the check of the connection (lab_status's last_checked) that the list is of */
    long long top;         /* the candidates of the text that waits for its prompt, */
    char context_name[LAB_NAME_SIZE]; /* and the collection it is of */
} lab_build_view;

/* The tab is there: the view goes into it. */
void lab_build_build(lab_build_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tab,
                     const nodis_theme *t);
/* Free it, and what is not in the tree now: before the window (after the backend). */
void lab_build_free(lab_build_view *x);
/* Another model (or "": none): a text that was built goes. */
void lab_build_open(lab_build_view *x, const char *model);
/* What a status tells of the model: a change of it (another version, the file saved) while a text is built makes the
 * layer refuse the next choice, which the tab says. */
void lab_build_know(lab_build_view *x, const lab_model *m);
/* The tab in front: show it. */
void lab_build_show(lab_build_view *x);
/* (round 6b) a text model's, of the kind "text" (as `generate` has it): here, or on a server with predict-ids for a
 * user who may read in the project */
int lab_build_may(const lab_status *s, const lab_model *m);

#endif /* LAB_BUILDVIEW_H */
