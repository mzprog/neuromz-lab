/* entry.h — a field of the New model page: its name, under it where it is typed or chosen, and under that what is wrong
 * with it (entry.c). */
#ifndef LAB_ENTRY_H
#define LAB_ENTRY_H

#include "spec.h"

#include <nodis/nodis.h>

/* The user changed it. */
typedef void (*lab_entry_fn)(void *user);

typedef struct lab_entry {
    const lab_field *field;
    nodis_window *win;
    nodis_node *view;
    nodis_node *control;            /* an input, a dropdown or a checkbox */
    nodis_node *more_view, *more;   /* the further value of a choice; NULL: none has one */
    nodis_node *problem;
    lab_entry_fn changed;
    void *user;
} lab_entry;

/* the width of all; what is beside it wraps */
#define LAB_ENTRY_WIDTH 180

/* a row that such fields fill, and go on under it */
nodis_node *lab_entries(nodis_node *parent, const nodis_theme *t);
/* Make it in parent. (Its field is kept, not copied.) A path that is to be a folder has the hint LAB_ENTRY_FOLDER. */
#define LAB_ENTRY_FOLDER "A folder"
void lab_entry_build(lab_entry *e, nodis_node *parent, const lab_field *field, nodis_window *win, lab_entry_fn changed,
                     void *user);
/* Free what is not in the tree now: before the window, or before its parent is freed. */
void lab_entry_free(lab_entry *e);
/* what it has: a choice's value, "1" for a flag, "" for nothing */
const char *lab_entry_text(const lab_entry *e);
const char *lab_entry_more(const lab_entry *e);
void lab_entry_set(lab_entry *e, const char *text, const char *more);
/* what holds while it is empty; it shows in it */
void lab_entry_set_default(lab_entry *e, const char *text);
/* Say what is wrong; "": nothing. */
void lab_entry_say(lab_entry *e, const char *problem);

#endif /* LAB_ENTRY_H */
