/* form.h — a dialog that asks for a few things and then does something with them (form.c). It says while they are typed
 * what is wrong, stays open until that is done, and says why it could not be done. One is open at a time. */
#ifndef LAB_FORM_H
#define LAB_FORM_H

#include <nodis/nodis.h>

#include <stddef.h>

struct lab_app;
struct lab_form;

#define LAB_FORM_FIELDS 4

/* what a dialog is for */
typedef struct lab_form_kind {
    const char *title;
    const char *send, *sending; /* its button: "Create", and while that is done "Creating…" */
    /* 0 = what is typed is right. -1 = not: why says it, or stays "" when that is no mistake yet. */
    int (*check)(struct lab_form *f, char *why, size_t n);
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
    nodis_node *browse;           /* the button beside a file's path (the first field), if it has one */
    int reads;                    /* that file is there: it is read */
    nodis_node *note;             /* what is wrong, or how far it is */
    nodis_node *cancel, *send;
    int is_right;   /* what is typed */
    int is_waiting; /* it is being done */
} lab_form;

/* Open one: begin it, add its fields, show it. The first field has the focus then. */
void lab_form_begin(lab_form *f, struct lab_app *app, const lab_form_kind *kind, void *user);
void lab_form_say(lab_form *f, const char *text);                              /* a paragraph */
void lab_form_input(lab_form *f, const char *hint, const char *value);         /* a line to type in */
/* the path of a file, the first field: one to read, or else to save to */
void lab_form_file(lab_form *f, const char *hint, const char *value, int reads);
void lab_form_checkbox(lab_form *f, const char *text);
/* one of these, the first at first; a NULL ends them */
void lab_form_choice(lab_form *f, const char *const *choices);
void lab_form_show(lab_form *f);

/* what is typed in the i-th field; whether it is checked */
const char *lab_form_value(const lab_form *f, size_t i);
int lab_form_is_checked(const lab_form *f, size_t i);

/* While it is being done: how far it is. */
void lab_form_progress(lab_form *f, const char *text);
/* the same for a download, of the lab_form `f`: a lab_progress_fn */
void lab_form_download(long long done, long long size, void *f);
/* for `check`: a file can be saved at the path in the first field; the field `replace` says whether it may be there */
int lab_form_check_path(const lab_form *f, size_t replace, char *why, size_t n);
/* It is done: the dialog closes. Or (error not NULL) it could not be: the dialog says why. */
void lab_form_end(lab_form *f, const char *error);

#endif /* LAB_FORM_H */
