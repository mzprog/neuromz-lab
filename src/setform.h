/* setform.h — the button under a card's settings, and its dialog that changes one of them: which one, and its value
 * or that it is inherited (setform.c). */
#ifndef LAB_SETFORM_H
#define LAB_SETFORM_H

#include "backend/status.h"
#include "form.h"

#include <nodis/nodis.h>

struct lab_app;

/* what a setting is called in the dialog, and what may be typed for it */
typedef struct lab_set_choice {
    char key[32], label[40], hint[100];
    char value[1000]; /* the one that it has */
} lab_set_choice;

/* the i-th one into *out; 0: there are no more */
typedef int (*lab_set_choice_fn)(void *user, size_t i, lab_set_choice *out);
/* The user wants this ("inherit": the level above sets it): ask the server, and then call lab_setform_end. */
typedef void (*lab_set_fn)(void *user, const char *key, const char *value);

typedef struct lab_setform {
    struct lab_app *app;
    nodis_node *panel;            /* the card that it is at the end of, while it may be used */
    nodis_node *button;           /* "Change a limit…" */
    lab_set_choice_fn choice;
    lab_set_fn fn;
    void *user;
    const char *inherits;         /* what the checkbox says that inheriting is */
    lab_form_kind kind;           /* of its dialog, */
    char title[200 + LAB_NAME_SIZE];              /* with this title */
    lab_set_choice *all;          /* what there was to choose from when it was opened: every one, */
    const char **labels;          /* and their labels, NULL after the last */
    size_t count, room;
    char chosen[32];              /* the key whose value the dialog shows */
} lab_setform;

/* Make it; it is not in the tree yet. `inherits` says what the checkbox does: "The project sets none itself: the
 * server's value holds". */
void lab_setform_build(lab_setform *f, struct lab_app *app, nodis_node *panel, const char *button, lab_set_choice_fn choice,
                       lab_set_fn fn, void *user, const char *inherits, const nodis_theme *t);
/* Free it, and the button if it is not in the tree now: before the window. */
void lab_setform_free(lab_setform *f);
/* Be there or not. */
void lab_setform_show(lab_setform *f, int shown);
void lab_setform_enable(lab_setform *f, int enabled);
/* Open the dialog, with this title. */
void lab_setform_open(lab_setform *f, const char *title);
/* What lab_set_fn asked for has ended: error NULL, the dialog closes; else it says why. */
void lab_setform_end(lab_setform *f, const char *error);

/* The settings of a level, each with what sets it, as `settings show`: a source that starts with `own` ("project:") is
 * called `it`, and with "" none is said. */
void lab_setting_lines(nodis_node *lines, const lab_setting *all, size_t count, const char *own, const char *it,
                       const nodis_theme *t);
/* the i-th of them, for a lab_set_choice_fn */
int lab_setting_choice(const lab_setting *all, size_t count, size_t i, lab_set_choice *out);

#endif /* LAB_SETFORM_H */
