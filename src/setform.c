/* setform.c — the dialog that changes one of a card's settings, and the lines of the card. */
#include "setform.h"

#include "app.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIELD_KEY = 0, FIELD_VALUE, FIELD_INHERIT };

static void on_open(nodis_event *ev, void *user) {
    lab_setform *f = user;
    (void)ev;
    lab_setform_open(f, f->title);
}

void lab_setform_build(lab_setform *f, struct lab_app *app, nodis_node *panel, const char *button, lab_set_choice_fn choice,
                       lab_set_fn fn, void *user, const char *inherits, const nodis_theme *t) {
    (void)t;
    f->app = app;
    f->panel = panel;
    f->choice = choice;
    f->fn = fn;
    f->user = user;
    f->inherits = inherits;
    f->button = lab_quiet_button(panel, button);
    lab_on_click(f->button, on_open, f);
    lab_detach(f->button);
}

void lab_setform_free(lab_setform *f) {
    if (!nodis_node_parent(f->button)) nodis_node_free(f->button);
    free(f->all);
    free(f->labels);
    f->all = NULL;
    f->labels = NULL;
    f->count = f->room = 0;
}

/* room for one more choice, and the NULL after the labels; 0: there is no memory */
static int has_room(lab_setform *f) {
    lab_set_choice *all;
    const char **labels;
    size_t room = f->room ? f->room * 2 : 16;
    if (f->count + 1 < f->room) return 1;
    all = realloc(f->all, room * sizeof *all);
    if (all) f->all = all;
    labels = all ? realloc(f->labels, room * sizeof *labels) : NULL;
    if (labels) f->labels = labels;
    if (!all || !labels) return 0;
    f->room = room;
    return 1;
}

void lab_setform_show(lab_setform *f, int shown) { lab_place(f->panel, f->button, NULL, shown); }

void lab_setform_enable(lab_setform *f, int enabled) { lab_enable(f->button, enabled); }

/* the one that is chosen in the dialog */
static const lab_set_choice *chosen(const lab_setform *f, const lab_form *form) {
    const char *label = lab_form_value(form, FIELD_KEY);
    size_t i;
    for (i = 0; i < f->count; i++)
        if (!strcmp(f->all[i].label, label)) return &f->all[i];
    return NULL;
}

/* Another one is chosen: its value shows. (Inherited, what is typed is not sent.) */
static int check(lab_form *form, char *why, size_t n) {
    lab_setform *f = form->user;
    const lab_set_choice *x = chosen(f, form);
    int inherits = lab_form_is_checked(form, FIELD_INHERIT);
    (void)why, (void)n;
    if (!x) return -1;
    if (strcmp(f->chosen, x->key)) {
        snprintf(f->chosen, sizeof f->chosen, "%s", x->key);
        lab_str(form->fields[FIELD_VALUE], "value", x->value);
    }
    snprintf(form->hint, sizeof form->hint, "%s", x->hint);
    return inherits || *lab_form_value(form, FIELD_VALUE) ? 0 : -1; /* (an empty value is no mistake yet) */
}

static void submit(lab_form *form) {
    lab_setform *f = form->user;
    const lab_set_choice *x = chosen(f, form);
    f->fn(f->user, x->key, lab_form_is_checked(form, FIELD_INHERIT) ? "inherit" : lab_form_value(form, FIELD_VALUE));
}

void lab_setform_open(lab_setform *f, const char *title) {
    static const lab_form_kind kind = {NULL, "Set", "Setting…", check, submit, NULL};
    lab_form *form = &f->app->form;
    if (title != f->title) snprintf(f->title, sizeof f->title, "%s", title);
    for (f->count = 0; has_room(f) && f->choice(f->user, f->count, &f->all[f->count]); f->count++)
        f->labels[f->count] = f->all[f->count].label;
    if (f->labels) f->labels[f->count] = NULL; /* (has_room keeps room for it) */
    if (!f->count) return;
    f->kind = kind;
    f->kind.title = f->title;
    snprintf(f->chosen, sizeof f->chosen, "%s", f->all[0].key);
    lab_form_begin(form, f->app, &f->kind, f);
    lab_form_choice(form, f->labels);
    lab_form_input(form, "Value", f->all[0].value);
    lab_form_checkbox(form, f->inherits);
    lab_form_show(form);
}

void lab_setform_end(lab_setform *f, const char *error) { lab_form_end(&f->app->form, error); }

/* --------------------------------------------------- the settings themselves */

void lab_setting_lines(nodis_node *lines, const lab_setting *all, size_t count, const char *own, const char *it,
                       const nodis_theme *t) {
    size_t i;
    for (i = 0; i < count; i++) {
        const lab_setting *x = &all[i];
        const char *who = strchr(x->source, ':');
        char value[80], text[200];
        const char *label = lab_format_setting(x->name, x->value, value, sizeof value);
        snprintf(text, sizeof text, "%s · %s", value,
                 !who ? "the server" : !strncmp(x->source, own, strlen(own)) ? it : who + 1);
        lab_line(lines, label, *own ? text : value, t);
    }
}

int lab_setting_choice(const lab_setting *all, size_t count, size_t i, lab_set_choice *out) {
    char value[80];
    if (i >= count) return 0;
    snprintf(out->key, sizeof out->key, "%s", all[i].name);
    snprintf(out->label, sizeof out->label, "%s", lab_format_setting(out->key, "", value, sizeof value));
    snprintf(out->hint, sizeof out->hint, "%s", lab_setting_hint(out->key));
    snprintf(out->value, sizeof out->value, "%s", all[i].value);
    return 1;
}
