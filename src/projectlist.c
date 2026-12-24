/* projectlist.c — the user's projects, a row for each. A status comes while the user is about to click a row, or has
 * the focus on one: so the rows stay as long as they are about the same projects, and only the sizes change. */
#include "projectlist.h"

#include "app.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

/* what a row is about */
static const char *name_of(nodis_node *row) {
    const char *name = "";
    if (row) nodis_node_get_string(nodis_node_first_child(row), "text", &name);
    return name;
}

static int is_marked(nodis_node *row) { return nodis_node_child_count(row) == 3; }

static void on_project(nodis_event *ev, void *user) { lab_app_open_project(user, name_of(ev->current)); }

static int is_current(const lab_status *s, const lab_project *p) { return !strcmp(p->name, s->role_project); }

static void add_row(lab_project_list *l, const lab_project *p, int current) {
    const nodis_theme *t = nodis_window_theme(l->app->win);
    nodis_node *n = lab_row(l->box, "button");
    lab_num(n, "padding", t->spacing[1]);
    lab_num(n, "padding_left", t->spacing[2]);
    lab_num(n, "padding_right", t->spacing[2]);
    lab_num(n, "gap", t->spacing[2]);
    lab_color(n, "background", t->surface);
    lab_num(lab_paragraph(n, p->name, t->text), "grow", 1);
    if (current) lab_mark(n, "current", t);
    lab_muted(n, "", t);
    lab_on_click(n, on_project, l->app);
}

static int is_same(const lab_project_list *l, const lab_status *s) {
    nodis_node *row = nodis_node_first_child(l->box);
    size_t i;
    for (i = 0; i < s->project_count && row; i++, row = nodis_node_next_sibling(row))
        if (strcmp(name_of(row), s->projects[i].name) || is_marked(row) != is_current(s, &s->projects[i])) return 0;
    return i == s->project_count && !row;
}

void lab_project_list_build(lab_project_list *l, struct lab_app *app, nodis_node *parent) {
    l->app = app;
    l->box = lab_node(parent, "projects");
}

void lab_project_list_focus(lab_project_list *l, const char *name) {
    nodis_node *row = nodis_node_first_child(l->box);
    while (row && strcmp(name_of(row), name)) row = nodis_node_next_sibling(row);
    if (row) nodis_node_focus(row); /* (not while another page or a dialog is in front: that is no failure) */
}

void lab_project_list_show(lab_project_list *l, const lab_status *s) {
    nodis_node *focused = nodis_window_focused(l->app->win), *row;
    char name[sizeof s->projects->name] = "";
    size_t i;
    if (!is_same(l, s)) {
        if (focused && nodis_node_parent(focused) == l->box) snprintf(name, sizeof name, "%s", name_of(focused));
        lab_clear(l->box);
        for (i = 0; i < s->project_count; i++) add_row(l, &s->projects[i], is_current(s, &s->projects[i]));
        if (name[0]) lab_project_list_focus(l, name);
    }
    for (i = 0, row = nodis_node_first_child(l->box); row; i++, row = nodis_node_next_sibling(row)) {
        char size[48] = "";
        if (s->projects[i].usage >= 0) lab_format_bytes(s->projects[i].usage, size, sizeof size);
        lab_str(nodis_node_last_child(row), "text", size);
    }
}
