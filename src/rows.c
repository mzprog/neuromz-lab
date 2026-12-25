/* rows.c — a list that may be long: its rows stay, and are written in portions. A row is
 *
 *   ┌───────────────────────────────┐
 *   │ line: name        mark  value │
 *   │ more                          │
 *   └───────────────────────────────┘
 *
 * with the parts that it has, and its name in the prop NAME_KEY, too. */
#include "rows.h"

#include "card.h"
#include "ui.h"

#include <string.h>

#define NAME_KEY "about"
#define PORTION 25 /* rows that are new, or say something new, in a pass: a few milliseconds to measure and to draw */

const char *lab_row_name(nodis_node *row) {
    const char *name = "";
    nodis_node_get_string(row, NAME_KEY, &name);
    return name;
}

void lab_row_set_name(nodis_node *row, const char *name) { lab_str(row, NAME_KEY, name); }

nodis_node *lab_row_find(nodis_node *row, const char *name) {
    while (row && strcmp(lab_row_name(row), name)) row = nodis_node_next_sibling(row);
    return row;
}

nodis_node *lab_rows_find(const lab_rows *r, const char *name) {
    return lab_row_find(nodis_node_first_child(r->box), name);
}

void lab_rows_focus(const lab_rows *r, const char *name) {
    nodis_node *row = lab_rows_find(r, name);
    if (row) nodis_node_focus(row); /* (not while another page or a dialog is in front: that is no failure) */
}

/* 1 = it said something else. */
static int write_text(nodis_node *label, const char *text) {
    const char *was = "";
    nodis_node_get_string(label, "text", &was);
    if (!strcmp(was, text)) return 0;
    lab_str(label, "text", text);
    return 1;
}

/* the word before the value; "": none */
static int write_mark(nodis_node *line, nodis_node *value, const char *text, const nodis_theme *t) {
    int is_there = nodis_node_child_count(line) == 3;
    if (is_there && text[0]) return write_text(nodis_node_next_sibling(nodis_node_first_child(line)), text);
    if (is_there) nodis_node_free(nodis_node_next_sibling(nodis_node_first_child(line)));
    if (is_there || !text[0]) return is_there;
    lab_mark(line, text, t);
    lab_attach(line, value); /* the last one again */
    return 1;
}

/* Make the row say this; 1 = something in it is new. */
static int write_row(nodis_node *row, const lab_row_text *x, const nodis_theme *t) {
    nodis_node *line = nodis_node_first_child(row), *value = nodis_node_last_child(line);
    int changed = write_text(value, x->value) | write_mark(line, value, x->mark, t);
    if (x->more[0] && nodis_node_child_count(row) == 1) lab_wrap(lab_muted(row, "", t));
    return nodis_node_child_count(row) == 1 ? changed : changed | write_text(nodis_node_last_child(row), x->more);
}

/* a new row before `next` (NULL: at the end) */
static nodis_node *add_row(lab_rows *r, nodis_node *next, const lab_row_text *x) {
    const nodis_theme *t = nodis_window_theme(r->win);
    nodis_node *row = NULL, *line;
    lab_check(nodis_node_create(&row, r->on_click ? "button" : "entry"));
    lab_str(row, "direction", "column");
    lab_str(row, "align", "stretch");
    lab_row_set_name(row, x->name);
    if (r->on_click) {
        lab_num(row, "padding", t->spacing[1]);
        lab_num(row, "padding_left", t->spacing[2]);
        lab_num(row, "padding_right", t->spacing[2]);
        lab_color(row, "background", t->surface);
        lab_on_click(row, r->on_click, r->user);
    }
    line = lab_row(row, "line");
    lab_num(line, "gap", t->spacing[2]);
    lab_num(lab_paragraph(line, x->name, t->text), "grow", 1);
    lab_muted(line, "", t);
    write_row(row, x, t);
    lab_check(next ? nodis_node_insert_before(r->box, row, next) : nodis_node_append(r->box, row));
    return row;
}

void lab_rows_remove(nodis_node *row, const nodis_node *end) {
    while (row && row != end) {
        nodis_node *next = nodis_node_next_sibling(row);
        nodis_node_free(row);
        row = next;
    }
}

static void go_on(void *user);

/* Write the next portion. The rows before r->at show what there is; those from it on are of before. */
static void write_some(lab_rows *r) {
    const nodis_theme *t = nodis_window_theme(r->win);
    int changed = 0;
    for (; r->next < r->count && changed < PORTION; r->next++) {
        lab_row_text x;
        nodis_node *row;
        memset(&x, 0, sizeof x);
        if (!r->text(r->user, r->next, &x)) continue;
        row = lab_row_find(r->at, x.name);
        if (row) {
            lab_rows_remove(r->at, row);
            changed += write_row(row, &x, t);
            r->at = nodis_node_next_sibling(row);
        } else {
            add_row(r, r->at, &x);
            changed++;
        }
    }
    if (r->next == r->count) {
        lab_rows_remove(r->at, NULL);
        r->at = NULL;
    } else if (!r->posted) {
        r->posted = 1;
        lab_check(nodis_window_post(r->win, go_on, r));
    }
}

static void go_on(void *user) {
    lab_rows *r = user;
    r->posted = 0;
    write_some(r);
}

void lab_rows_build(lab_rows *r, nodis_window *win, nodis_node *parent, lab_row_fn text, nodis_handler_fn on_click,
                    void *user) {
    r->win = win;
    r->text = text;
    r->on_click = on_click;
    r->user = user;
    r->box = lab_node(parent, "rows");
    if (!on_click) lab_num(r->box, "gap", nodis_window_theme(win)->spacing[2]);
}

void lab_rows_show(lab_rows *r, size_t count) {
    r->count = count;
    r->next = 0;
    r->at = nodis_node_first_child(r->box);
    write_some(r);
}

void lab_rows_hold(lab_rows *r) {
    r->count = r->next = 0;
    r->at = NULL;
}

void lab_rows_clear(lab_rows *r) {
    lab_rows_hold(r);
    lab_clear(r->box);
}

int lab_rows_done(const lab_rows *r) { return r->next == r->count; }
