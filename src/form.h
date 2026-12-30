/* form.h — a dialog that asks for a few things and then does something with them (form.c). It says while they are typed
 * what is wrong, stays open until that is done, and says why it could not be done. One is open at a time. */
#ifndef LAB_FORM_H
#define LAB_FORM_H

#include "backend/status.h"
#include "sourcelist.h"

#include <nodis/nodis.h>

#include <stddef.h>

struct lab_app;
struct lab_form;

#define LAB_FORM_FIELDS 8

/* what a dialog is for */
typedef struct lab_form_kind {
    const char *title;
    const char *send, *sending; /* its button: "Create", and while that is done "Creating…" */
    /* 0 = what is typed is right; f->hint may say what it means. -1 = not: *why says it (whole, by lab_say; it is NULL
     * at first), or stays NULL or "" when that is no mistake yet. */
    int (*check)(struct lab_form *f, char **why);
    /* Do it, and then call lab_form_end. */
    void (*submit)(struct lab_form *f);
    /* Stop that; lab_form_end is not called then. NULL: it cannot be stopped. */
    void (*stop)(struct lab_form *f);
} lab_form_kind;

typedef struct lab_form {
    struct lab_app *app;
    const lab_form_kind *kind;
    void *user;         /* the opener's */
    nodis_node *dialog; /* NULL: none is open */
    nodis_node *fields[LAB_FORM_FIELDS]; /* the inputs, the choices and the checkboxes, in the order they were added */
    size_t count;
    nodis_node *browse[LAB_FORM_FIELDS];  /* the button beside the path of a file, for a field that has one, */
    nodis_node *folders[LAB_FORM_FIELDS]; /* and the one for a folder in its place */
    int reads[LAB_FORM_FIELDS];           /* that file is there: it is read */
    size_t browsed;               /* the field that a file is chosen for */
    lab_sourcelist sources;       /* files to choose, before the fields */
    int has_sources;
    nodis_node *bar;              /* how far it is, while files are sent */
    nodis_node *note;             /* what is wrong, or how far it is */
    char *hint;                    /* what else it says, while nothing is wrong: whole, to free (lab_say); NULL: nothing
                                    * (round 5c: char[1200]) */
    nodis_node *cancel, *send;
    const char *cancel_text;      /* "Cancel", unless lab_form_buttons said another */
    nodis_node *other;            /* a third button, before Cancel, if lab_form_buttons asked for one, */
    const char *other_text;
    void (*other_fn)(struct lab_form *f); /* that does this; the dialog closes after it */
    int is_right;   /* what is typed */
    int is_waiting; /* it is being done */
} lab_form;

/* Open one: begin it, add its fields, show it. The first field has the focus then. */
void lab_form_begin(lab_form *f, struct lab_app *app, const lab_form_kind *kind, void *user);
void lab_form_say(lab_form *f, const char *text);                              /* a paragraph */
void lab_form_input(lab_form *f, const char *hint, const char *value);         /* a line to type in */
/* the path of a file: */
#define LAB_FORM_SAVES 0 /* one to save to, */
#define LAB_FORM_READS 1 /* one to read, */
#define LAB_FORM_READS_ANY 2 /* or one to read or a folder */
void lab_form_file(lab_form *f, const char *hint, const char *value, int reads);
/* a list of files, before all fields: `nothing` holds while it is empty */
void lab_form_sources(lab_form *f, const char *nothing, const char *hint);
void lab_form_checkbox(lab_form *f, const char *text);
/* one of these, the first at first; a NULL ends them */
void lab_form_choice(lab_form *f, const char *const *choices);
/* Before lab_form_show: Cancel says `cancel`, and (other not NULL) a button before it does fn(f) and closes it. */
void lab_form_buttons(lab_form *f, const char *cancel, const char *other, void (*fn)(lab_form *f));
void lab_form_show(lab_form *f);

/* what is typed in the i-th field; whether it is checked */
const char *lab_form_value(const lab_form *f, size_t i);
int lab_form_is_checked(const lab_form *f, size_t i);

/* While it is being done: how far it is. */
void lab_form_progress(lab_form *f, const char *text);
/* the same for a download, of the lab_form `f`: a lab_progress_fn */
void lab_form_download(long long done, long long size, void *f);
/* the same for files that are sent, with a bar: a lab_sending_fn; `asking` is said when all are there */
void lab_form_sending(lab_form *f, const lab_sent *s, const char *asking);
/* for `check`: a file can be saved at the path in the first field; the field `replace` says whether it may be there */
int lab_form_check_path(const lab_form *f, size_t replace, char **why);
/* It is done: the dialog closes. Or (error not NULL) it could not be: the dialog says why. */
void lab_form_end(lab_form *f, const char *error);
/* Check it again, as after a change of a field: what it is about may be known better now. */
void lab_form_check(lab_form *f);
/* Free what is not in the tree now: before the window. */
void lab_form_free(lab_form *f);

#endif /* LAB_FORM_H */
