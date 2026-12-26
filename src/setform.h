/* setform.h — the row under a card's settings that changes one of them: which one, its value, and a button
 * (setform.c). */
#ifndef LAB_SETFORM_H
#define LAB_SETFORM_H

#include "backend/status.h"

#include <nodis/nodis.h>

/* what a setting is called in the row, and what may be typed for it */
typedef struct lab_set_choice {
    char key[32], label[40], hint[100];
    char value[1000]; /* the one that it has */
} lab_set_choice;

/* the i-th one into *out; 0: there are no more */
typedef int (*lab_set_choice_fn)(void *user, size_t i, lab_set_choice *out);
/* The user wants this. */
typedef void (*lab_set_fn)(void *user, const char *key, const char *value);

typedef struct lab_setform {
    nodis_node *panel;            /* the card that it is at the end of, while it may be used */
    nodis_node *view;
    nodis_node *key, *value, *hint, *set, *inherit;
    lab_set_choice_fn choice;
    lab_set_fn fn;
    void *user;
} lab_setform;

/* Make it; it is not in the tree yet. A button of it sets the value "inherit". */
void lab_setform_build(lab_setform *f, nodis_node *panel, lab_set_choice_fn choice, lab_set_fn fn, void *user,
                       const nodis_theme *t);
/* Free it if it is not in the tree now: before the window. */
void lab_setform_free(lab_setform *f);
/* Be there or not. What there is to choose from may be new. */
void lab_setform_show(lab_setform *f, int shown);
void lab_setform_enable(lab_setform *f, int enabled);
/* Something was set: show the value that the setting has now. */
void lab_setform_reset(lab_setform *f);

/* The settings of a level, each with what sets it, as `settings show`: a source that starts with `own` ("project:") is
 * called `it`, and with "" none is said. */
void lab_setting_lines(nodis_node *lines, const lab_setting *all, size_t count, const char *own, const char *it,
                       const nodis_theme *t);
/* the i-th of them, for a lab_set_choice_fn */
int lab_setting_choice(const lab_setting *all, size_t count, size_t i, lab_set_choice *out);

#endif /* LAB_SETFORM_H */
