/* rows.h — a list that may be long (rows.c). A status comes every few seconds, also while the user is about to click a
 * row or has the focus on one: so a row stays for as long as the thing that it is about is in the list, and only what
 * is new about it is written. What a list needs at once is written in portions, a pass of the window each: the window
 * goes on meanwhile. */
#ifndef LAB_ROWS_H
#define LAB_ROWS_H

#include <nodis/nodis.h>

#include <stddef.h>

/* what a row says; "" is not there */
typedef struct lab_row_text {
    char name[256];             /* what it is about: no other in the list has it */
    char mark[32], value[64];   /* a word in a frame, and at the right */
    char more[800];             /* under them, small */
} lab_row_text;

/* The i-th thing that there is now, into *out, which is all ""; 0: it has no row. It is asked for on the window's
 * loop, in lab_rows_show and later, until lab_rows_hold. */
typedef int (*lab_row_fn)(void *user, size_t i, lab_row_text *out);

typedef struct lab_rows {
    nodis_window *win;
    nodis_node *box; /* the rows: buttons, when they can be clicked */
    lab_row_fn text;
    nodis_handler_fn on_click;
    void *user;
    size_t count, next; /* the things there are, and the first that was not looked at yet */
    nodis_node *at;     /* its row, if it has one; NULL: none does from there on */
    int posted;         /* it goes on in the next pass */
} lab_rows;

/* on_click NULL: they cannot be clicked. lab_row_name(ev->current) is what was clicked. */
void lab_rows_build(lab_rows *r, nodis_window *win, nodis_node *parent, lab_row_fn text, nodis_handler_fn on_click,
                    void *user);
/* There are `count` things now: show them. */
void lab_rows_show(lab_rows *r, size_t count);
/* Nothing is known of them now: the rows stay as they are, and `text` is not called. */
void lab_rows_hold(lab_rows *r);
/* None, at once: they are about something else. */
void lab_rows_clear(lab_rows *r);
/* every one shows what there is */
int lab_rows_done(const lab_rows *r);

const char *lab_row_name(nodis_node *row);
void lab_row_set_name(nodis_node *row, const char *name);
/* the row about this; NULL: there is none (yet) */
nodis_node *lab_rows_find(const lab_rows *r, const char *name);
/* Give it the focus, if there is one and it is in front. */
void lab_rows_focus(const lab_rows *r, const char *name);

/* ---- for what has rows of another kind */

/* the one with this name, from this row on; NULL: there is none */
nodis_node *lab_row_find(nodis_node *row, const char *name);
/* Free those from `row` to before `end` (NULL: to the last). */
void lab_rows_remove(nodis_node *row, const nodis_node *end);

#endif /* LAB_ROWS_H */
