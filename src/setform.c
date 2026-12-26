/* setform.c — the row under a card's settings that changes one of them, and the lines over it. */
#include "setform.h"

#include "card.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define KEY_WIDTH 190
#define VALUE_MIN_WIDTH 90

static const char *text_of(const nodis_node *n) {
    const char *text = "";
    nodis_node_get_string(n, "value", &text);
    return text;
}

/* the one that is chosen; 0: none is */
static int find_chosen(const lab_setform *f, lab_set_choice *x) {
    size_t i;
    for (i = 0; f->choice(f->user, i, x); i++)
        if (!strcmp(x->key, text_of(f->key))) return 1;
    return 0;
}

void lab_setform_reset(lab_setform *f) {
    lab_set_choice x;
    if (!find_chosen(f, &x)) return;
    lab_str(f->value, "value", x.value);
    lab_str(f->hint, "text", x.hint);
}

static void on_choose(nodis_event *ev, void *user) {
    (void)ev;
    lab_setform_reset(user);
}

static void on_set(nodis_event *ev, void *user) {
    lab_setform *f = user;
    unsigned state = nodis_node_state(f->set);
    (void)ev;
    if (!(state & NODIS_STATE_DISABLED)) f->fn(f->user, text_of(f->key), text_of(f->value)); /* (Enter) */
}

static void on_inherit(nodis_event *ev, void *user) {
    lab_setform *f = user;
    (void)ev;
    f->fn(f->user, text_of(f->key), "inherit");
}

void lab_setform_build(lab_setform *f, nodis_node *panel, lab_set_choice_fn choice, lab_set_fn fn, void *user,
                       const nodis_theme *t) {
    nodis_node *row;
    f->panel = panel;
    f->choice = choice;
    f->fn = fn;
    f->user = user;
    lab_check(nodis_node_create(&f->view, "setform"));
    lab_num(f->view, "gap", t->spacing[2]);
    row = lab_row(f->view, "form");
    lab_check(nodis_node_set_bool(row, "flex_wrap", 1));
    lab_num(row, "gap", t->spacing[2]);
    f->key = lab_node(row, "dropdown");
    lab_num(f->key, "width", KEY_WIDTH);
    lab_check(nodis_node_add_handler(f->key, NODIS_EVENT_TYPE_CHANGE, on_choose, f));
    f->value = lab_node(row, "input");
    lab_num(f->value, "grow", 1);
    lab_num(f->value, "min_width", VALUE_MIN_WIDTH);
    lab_check(nodis_node_add_handler(f->value, NODIS_EVENT_TYPE_SUBMIT, on_set, f));
    f->set = lab_quiet_button(row, "Set");
    lab_on_click(f->set, on_set, f);
    f->inherit = lab_quiet_button(row, "Inherit");
    lab_str(f->inherit, "tooltip", "The project sets none itself: the server's value holds");
    lab_on_click(f->inherit, on_inherit, f);
    f->hint = lab_wrap(lab_muted(f->view, "", t));
}

void lab_setform_free(lab_setform *f) {
    if (!nodis_node_parent(f->view)) nodis_node_free(f->view);
}

/* the options are the choices there are */
static int is_same(const lab_setform *f) {
    nodis_node *n = nodis_node_first_child(f->key);
    lab_set_choice x;
    size_t i;
    for (i = 0; f->choice(f->user, i, &x); i++, n = nodis_node_next_sibling(n))
        if (!n || strcmp(text_of(n), x.key)) return 0;
    return !n;
}

static void write_choices(lab_setform *f) {
    lab_set_choice x;
    size_t i;
    lab_clear(f->key);
    for (i = 0; f->choice(f->user, i, &x); i++) {
        nodis_node *n = lab_node(f->key, "option");
        lab_str(n, "value", x.key);
        lab_str(n, "text", x.label);
    }
    if (!find_chosen(f, &x) && f->choice(f->user, 0, &x)) lab_str(f->key, "value", x.key);
    lab_setform_reset(f);
}

void lab_setform_show(lab_setform *f, int shown) {
    if (shown && !is_same(f)) write_choices(f);
    lab_place(f->panel, f->view, NULL, shown);
}

void lab_setform_enable(lab_setform *f, int enabled) {
    lab_enable(f->set, enabled);
    lab_enable(f->inherit, enabled);
}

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
