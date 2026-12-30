/* sourcelist.c — a list of data in a form. */
#include "sourcelist.h"

#include "backend/text.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NONE "" /* the dropdown's first option, which is chosen again after each choice */
#define DATASETS_WIDTH 220

static const nodis_theme *theme_of(const lab_sourcelist *l) { return nodis_window_theme(l->win); }

/* The buttons are there while there is room for one more. */
static void show_buttons(lab_sourcelist *l) {
    lab_enable(l->add_files, l->count < l->most);
    lab_enable(l->add_name, l->count < l->most);
    lab_enable(l->datasets.dropdown, l->count < l->most);
    lab_place(l->view, l->empty, l->rows, !l->count);
}

/* ---------------------------------------------------------------- a line */

static void on_change(nodis_event *ev, void *user) {
    lab_sourcerow *r = user;
    (void)ev;
    r->list->changed(r->list->user);
}

static void free_row(lab_sourcerow *r) {
    if (!nodis_node_parent(r->problem)) nodis_node_free(r->problem);
    nodis_node_free(r->view);
    free(r);
}

static void on_remove(nodis_event *ev, void *user) {
    lab_sourcerow *r = user;
    lab_sourcelist *l = r->list;
    size_t i = 0;
    (void)ev;
    while (l->all[i] != r) i++;
    memmove(l->all + i, l->all + i + 1, (--l->count - i) * sizeof *l->all);
    free_row(r);
    show_buttons(l);
    if (l->count) lab_focus(l->all[i < l->count ? i : l->count - 1]->input);
    else lab_focus(nodis_node_parent(l->add_files) ? l->add_files : l->add_name);
    l->changed(l->user);
}

static int make_room(lab_sourcelist *l) {
    size_t room = l->room ? 2 * l->room : 8;
    lab_sourcerow **all;
    if (l->count < l->room) return 1;
    all = realloc(l->all, room * sizeof *all);
    if (!all) return 0;
    l->all = all;
    l->room = room;
    return 1;
}

static lab_sourcerow *add_row(lab_sourcelist *l, const char *text) {
    const nodis_theme *t = theme_of(l);
    lab_sourcerow *r;
    nodis_node *line;
    if (l->count == l->most) return NULL;
    r = make_room(l) ? calloc(1, sizeof *r) : NULL;
    if (!r) {
        lab_check(NODIS_ERR_NOMEM);
        return NULL;
    }
    r->list = l;
    r->view = lab_node(l->rows, "source");
    lab_num(r->view, "gap", t->spacing[1]);
    line = lab_row(r->view, "line");
    lab_num(line, "gap", t->spacing[2]);
    r->input = lab_node(line, "input");
    lab_num(r->input, "grow", 1);
    lab_num(r->input, "min_width", 0);
    lab_str(r->input, "value", text);
    lab_str(r->input, "placeholder", l->hint);
    lab_check(nodis_node_add_handler(r->input, NODIS_EVENT_TYPE_CHANGE, on_change, r));
    r->remove = lab_quiet_button(line, "Remove");
    lab_on_click(r->remove, on_remove, r);
    r->problem = lab_wrap(lab_muted(r->view, "", t));
    lab_color(r->problem, "color", t->danger_text);
    lab_detach(r->problem);
    l->all[l->count++] = r;
    show_buttons(l);
    return r;
}

/* ------------------------------------------------------------- the buttons */

static void on_files(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_sourcelist *l = user;
    size_t i;
    (void)win;
    if (status != NODIS_OK && !l->count) add_row(l, "");
    if (status != NODIS_OK && l->count) lab_sourcelist_say(l, (int)l->count - 1, lab_no_file_dialog());
    for (i = 0; i < count; i++) add_row(l, paths[i]);
    if (count) l->changed(l->user);
}

static void on_add_files(nodis_event *ev, void *user) {
    lab_sourcelist *l = user;
    (void)ev;
    lab_check(nodis_window_open_file(l->win, NULL, 0, NULL, 1, on_files, l));
}

static void on_add_name(nodis_event *ev, void *user) {
    lab_sourcelist *l = user;
    lab_sourcerow *r = add_row(l, "");
    (void)ev;
    if (r) lab_focus(r->input);
}

static void on_dataset(nodis_event *ev, void *user) {
    lab_sourcelist *l = user;
    const char *name = "";
    char *text = NULL; /* (a copy, whole: round 5c had 200 bytes, and a dataset's name has up to 255) */
    nodis_node_get_string(ev->current, "value", &name);
    if (!lab_copy_text(&text, name) || !*text) {
        free(text);
        return;
    }
    lab_str(ev->current, "value", NONE);
    add_row(l, text);
    free(text);
    l->changed(l->user);
}

/* -------------------------------------------------------------- the list */

void lab_sourcelist_build(lab_sourcelist *l, nodis_node *parent, nodis_window *win, const char *nothing,
                          const char *hint, size_t most, void (*changed)(void *user), void *user) {
    const nodis_theme *t = nodis_window_theme(win);
    nodis_node *buttons, *datasets, *first;
    memset(l, 0, sizeof *l);
    l->win = win;
    l->most = most;
    l->nothing = nothing;
    l->hint = hint;
    l->changed = changed;
    l->user = user;
    l->view = lab_node(parent, "sources");
    lab_num(l->view, "gap", t->spacing[2]);
    l->empty = lab_paragraph(l->view, nothing, t->text_muted);
    l->rows = lab_node(l->view, "rows");
    lab_num(l->rows, "gap", t->spacing[2]);
    buttons = lab_row(l->view, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_check(nodis_node_set_bool(buttons, "flex_wrap", 1));
    l->add_files = lab_quiet_button(buttons, "Add files…");
    lab_on_click(l->add_files, on_add_files, l);
    l->add_name = lab_quiet_button(buttons, "Add by name");
    lab_str(l->add_name, "tooltip", "A path, a pattern as day*.csv, a folder, @LIST for a file with one in each line, "
                                    "or mnist");
    lab_on_click(l->add_name, on_add_name, l);
    datasets = l->datasets.dropdown = lab_node(buttons, "dropdown");
    lab_num(datasets, "width", DATASETS_WIDTH);
    first = lab_node(datasets, "option");
    lab_str(first, "value", NONE);
    lab_str(first, "text", "A dataset of the server");
    lab_str(datasets, "value", NONE);
    lab_check(nodis_node_add_handler(datasets, NODIS_EVENT_TYPE_CHANGE, on_dataset, l));
    lab_detach(datasets);
}

void lab_sourcelist_free(lab_sourcelist *l) {
    size_t i;
    for (i = 0; i < l->count; i++) {
        if (!nodis_node_parent(l->all[i]->problem)) nodis_node_free(l->all[i]->problem);
        free(l->all[i]);
    }
    if (!nodis_node_parent(l->datasets.dropdown)) nodis_node_free(l->datasets.dropdown);
    if (!nodis_node_parent(l->empty)) nodis_node_free(l->empty);
    if (!nodis_node_parent(l->add_files)) nodis_node_free(l->add_files);
    free(l->all);
    lab_chooser_free(&l->datasets);
}

void lab_sourcelist_read(const lab_sourcelist *l, lab_command *c) {
    size_t i;
    for (i = 0; i < l->count; i++) {
        const char *text = "";
        nodis_node_get_string(l->all[i]->input, "value", &text);
        lab_command_add(c, text, (int)i);
    }
}

void lab_sourcelist_add(lab_sourcelist *l, const char *text) { add_row(l, text); }

void lab_sourcelist_clear(lab_sourcelist *l) {
    while (l->count) free_row(l->all[--l->count]);
    show_buttons(l);
}

void lab_sourcelist_offer(lab_sourcelist *l, const lab_command *names) {
    lab_command copy = {0};
    lab_command_copy(&copy, names, NULL, NULL);
    lab_chooser_offer(&l->datasets, &copy);
    lab_place(nodis_node_parent(l->add_name), l->datasets.dropdown, NULL, names->count > 0);
}

void lab_sourcelist_allow_files(lab_sourcelist *l, int allowed) {
    lab_place(nodis_node_parent(l->add_name), l->add_files, l->add_name, allowed);
}

void lab_sourcelist_enable(lab_sourcelist *l, int enabled) {
    size_t i;
    for (i = 0; i < l->count; i++) {
        lab_enable(l->all[i]->input, enabled);
        lab_enable(l->all[i]->remove, enabled);
    }
    lab_enable(l->add_files, enabled && l->count < l->most);
    lab_enable(l->add_name, enabled && l->count < l->most);
}

void lab_sourcelist_say(lab_sourcelist *l, int i, const char *problem) {
    int is_none = i == LAB_SOURCES_NONE && *problem;
    size_t k;
    lab_str(l->empty, "text", is_none ? problem : l->nothing);
    lab_color(l->empty, "color", is_none ? theme_of(l)->danger_text : theme_of(l)->text_muted);
    for (k = 0; k < l->count; k++) {
        int is_it = (int)k == i && *problem;
        lab_str(l->all[k]->problem, "text", is_it ? problem : "");
        lab_place(l->all[k]->view, l->all[k]->problem, NULL, is_it);
    }
}
