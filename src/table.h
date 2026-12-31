/* table.h — a table of things, a row for each: sorted by a click on a column's title, filtered by what is typed in its
 * search field and by a choice beside it, and in pages of LAB_TABLE_PAGE rows (table.c).
 *
 * The rows are those of Nodis's "table": a click selects one, with Ctrl and Shift several, within the page. Its name,
 * a double click or Enter opens it. It has a checkbox and a menu when something can be done with it, and may have
 * others under it, which it shows or hides.
 *
 * The things stay the owner's: the table asks for what it shows. What is selected, open or current is remembered by
 * its name, so it stays that when a status brings others. */
#ifndef LAB_TABLE_H
#define LAB_TABLE_H

#include "backend/status.h"
#include "names.h"

#include <nodis/nodis.h>

#include <stddef.h>

#define LAB_TABLE_PAGE 50
#define LAB_TABLE_MOST 100 /* the most rows that a page can have */
#define LAB_TABLE_NAME (2 * LAB_NAME_SIZE) /* bytes of a name: what a row is about is a name of the server, NAME@LABEL
                                            * (each a name), USER/NAME, a batch's or a job's id, or a number */
#define LAB_TABLE_COLUMNS 13

/* the parts of a row beside its columns */
enum { LAB_TABLE_CHECKBOX = -1, LAB_TABLE_MENU = -2 };

#define LAB_TABLE_EXTRA (-1)

typedef struct lab_table_column {
    const char *title;
    double width;      /* the least one, for a column that grows */
    int grows;         /* it shares the width that the others leave */
    int is_right;      /* its text ends at the right: a size */
    double from;       /* it shows only in a table that is at least so wide; LAB_TABLE_EXTRA: whenever the owner wants
                        * it (lab_table_hide), and then the others have less room by its width */
    int what;          /* the owner's word for it: that is what `cell` and `number` are asked for */
} lab_table_column;

/* What the table is about. The functions are asked about the i-th thing, 0 <= i < the count of lab_table_show. */
typedef struct lab_table_kind {
    const char *one, *many; /* "model", "models" */
    lab_table_column columns[LAB_TABLE_COLUMNS]; /* the first is what opens it */
    size_t column_count;
    size_t sort;        /* the column that it is sorted by at first (column_count: none, it is as its owner has it), */
    int is_descending;  /* and how */
    const char *button; /* the text of the button at the end of a row; NULL: it has the icon of a menu */
    int group;          /* the column with the button that shows what is under a thing; -1: nothing is ever */

    const char *(*name)(void *user, size_t i); /* no other thing has it */
    /* It is under the first one before it that is under none; NULL: none is. */
    int (*is_under)(void *user, size_t i);
    void (*cell)(void *user, size_t i, int what, char *out, size_t n); /* (out is "") */
    /* 1 = the column is sorted by this number, and not by its text */
    int (*number)(void *user, size_t i, int what, long long *out);
    int (*may_select)(void *user, size_t i);                  /* NULL: nothing can be selected */
    int (*has_menu)(void *user, size_t i);                    /* it has the button at the end; NULL: none has */
    void (*open)(void *user, size_t i);                       /* its name was clicked; NULL: nothing opens */
    /* The button was clicked: its menu shall open there. (With a text for the button, Enter does the same as it, if
     * nothing opens: there is no button then.) */
    void (*menu)(void *user, size_t i, nodis_node *button);
    void (*selected)(void *user);                             /* others are selected now; NULL as may_select */

    /* what is chosen beside the search, ended by a NULL, the first of them for all things; NULL: there is no choice */
    const char *const *choices;
    int (*passes)(void *user, size_t i, size_t choice); /* it is there with this one (never asked about the first) */
    size_t page;                                        /* the rows of a page; 0: LAB_TABLE_PAGE */
    /* The column begins with this state of a job, in its colour; NULL: it has none. (NULL for all: none has.) */
    const char *(*state)(void *user, size_t i, int what);
} lab_table_kind;

typedef struct lab_table {
    nodis_window *win;
    const lab_table_kind *kind;
    void *user;
    nodis_node *view;
    nodis_node *search, *choice; /* (this one only when the kind has choices) */
    nodis_node *total;           /* "12 of 1,000 models" */
    nodis_node *tools;           /* what can be done with those that are selected; in the view only while some are, */
    nodis_node *selected_count, *select_all, *clear; /* with these before what the owner put there */
    nodis_node *table;           /* Nodis's */
    nodis_node *all_cell, *all;  /* in its header, the checkbox for the page, while something on it can be selected */
    nodis_node *none;            /* in place of the table: that there is nothing */
    nodis_node *pager, *previous, *page_text, *next; /* there when there is more than one page */

    lab_names selected, opened; /* (the owner may change these before lab_table_show) */
    size_t sort;
    int is_descending;
    size_t page;
    size_t count;       /* the things there are; 0 also while nothing is known of them */
    size_t *order;      /* those that are in the table, on all its pages, as it shows them */
    size_t shown;       /* how many that are */
    size_t selectable;  /* and how many of them can be selected */
    double widths[LAB_TABLE_COLUMNS]; /* of the columns, as they were laid out last */
    int is_hidden[LAB_TABLE_COLUMNS]; /* the owner wants it not to show now */
    double width;                     /* of the table */
    int parts[LAB_TABLE_COLUMNS + 2]; /* what the columns of Nodis's table are: these, the checkbox and the menu */
    int part_count;

    char names[LAB_TABLE_MOST][LAB_TABLE_NAME]; /* what the rows of the page are about */
    size_t named;
    char pressed[LAB_TABLE_NAME]; /* what the mouse was pressed on; "": a key does what is done */
    int adds;                     /* what the user selects now is selected with the rest, on all pages */
} lab_table;

void lab_table_build(lab_table *t, nodis_window *win, nodis_node *parent, const lab_table_kind *kind, void *user);
/* Free it, and what is not in the tree now: before the window. */
void lab_table_free(lab_table *t);
/* It is about others now: nothing is selected, searched for or open; it is sorted as the user sorted it. */
void lab_table_reset(lab_table *t);
/* There are `count` things now: show them. */
void lab_table_show(lab_table *t, size_t count);
/* Sorted by this column (its `sort`, as a table of the same kind has it; column_count: none) from its first page on. */
void lab_table_sort_by(lab_table *t, size_t sort, int is_descending);
/* Show all of it from its first page on: nothing is searched for, and nothing chosen. It stays sorted as it is. */
void lab_table_show_all(lab_table *t);
/* Show the page with this one, make it the current row, and give the table the focus. (It may be gone: then nothing
 * happens.) */
void lab_table_focus(lab_table *t, const char *name);
/* The column (by its `what`) says nothing now, and does not show, however wide the table is. */
void lab_table_hide(lab_table *t, int what, int is_hidden);
/* The i-th column shows in a table that is so wide. */
int lab_table_fits(const lab_table *t, size_t i, double width);
/* The title of the tab that has a table: "Jobs (12)". */
void lab_table_title(nodis_node *tab, const char *name, size_t count);
/* (round 6a) It shows so many rows at once: the others of its page scroll in it, under its header, and the bar above
 * it, with the search and the tools, stays in sight with them. (Before, it is as high as its page.) */
void lab_table_rows_seen(lab_table *t, size_t rows);
/* Nothing is known of them now: the rows stay as they are, and do nothing. */
void lab_table_hold(lab_table *t);

/* its row, if it is on the page and was laid out: it has a cell for each of `parts` */
nodis_node *lab_table_row(const lab_table *t, const char *name);
/* which one has this name; `count`: none */
size_t lab_table_find(const lab_table *t, const char *name);

#endif /* LAB_TABLE_H */
