/* entry.c — a field of the New model page. */
#include "entry.h"

#include "ui.h"

#include <stdio.h>
#include <string.h>

#define NOTHING "default" /* the value in a dropdown of its first option: that nothing is chosen */
#define INPUT_HEIGHT 32   /* a checkbox is as high as the fields beside it */
#define LINES 3           /* of a field for several texts */

nodis_node *lab_entries(nodis_node *parent, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "entries");
    lab_str(n, "direction", "row");
    lab_str(n, "align", "start");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[3]);
    return n;
}

static const lab_choice *chosen(const lab_entry *e) {
    const lab_choice *c = e->field->choices;
    const char *text = lab_entry_text(e);
    while (c && c->value && strcmp(c->value, text)) c++;
    return c && c->value ? c : NULL;
}

/* The further value shows while the choice has one. */
static void show_more(lab_entry *e) {
    const lab_choice *c = chosen(e);
    if (!e->more_view) return;
    if (c && c->more) lab_str(nodis_node_first_child(e->more_view), "text", c->more);
    lab_place(e->view, e->more_view, e->problem, c && c->more);
}

static void on_change(nodis_event *ev, void *user) {
    lab_entry *e = user;
    if (ev->current == e->control) show_more(e);
    e->changed(e->user);
}

static void on_path(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_entry *e = user;
    (void)win;
    if (status != NODIS_OK) lab_entry_say(e, lab_no_file_dialog());
    if (!count) return;
    lab_str(e->control, "value", paths[0]);
    e->changed(e->user);
}

static void on_browse(nodis_event *ev, void *user) {
    lab_entry *e = user;
    (void)ev;
    if (e->field->hint && !strcmp(e->field->hint, LAB_ENTRY_FOLDER))
        lab_check(nodis_window_open_folder(e->win, lab_entry_text(e), on_path, e));
    else if (e->field->type == LAB_FIELD_SAVE)
        lab_check(nodis_window_save_file(e->win, NULL, 0, *lab_entry_text(e) ? lab_entry_text(e) : NULL, on_path, e));
    else lab_check(nodis_window_open_file(e->win, NULL, 0, NULL, 0, on_path, e));
}

static void add_option(nodis_node *dropdown, const char *value, const char *text) {
    nodis_node *n = lab_node(dropdown, "option");
    lab_str(n, "value", value);
    lab_str(n, "text", text);
}

static nodis_node *build_control(lab_entry *e, nodis_node *parent, const char *tag) {
    nodis_node *n = lab_node(parent, tag);
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, e));
    return n;
}

static void build_choice(lab_entry *e, const nodis_theme *t) {
    const lab_choice *c;
    e->control = build_control(e, e->view, "dropdown");
    if (e->field->hint) add_option(e->control, NOTHING, e->field->hint);
    for (c = e->field->choices; c->value; c++) {
        add_option(e->control, c->value, c->text);
        if (!c->more || e->more_view) continue;
        lab_check(nodis_node_create(&e->more_view, "more"));
        lab_num(e->more_view, "gap", t->spacing[1]);
        lab_muted(e->more_view, "", t);
        e->more = build_control(e, e->more_view, "input");
    }
}

static void build_path(lab_entry *e, const nodis_theme *t) {
    nodis_node *row = lab_row(e->view, "path"), *button;
    lab_num(row, "gap", t->spacing[1]);
    e->control = build_control(e, row, "input");
    lab_num(e->control, "grow", 1);
    lab_num(e->control, "min_width", 0);
    button = lab_quiet_button(row, "Browse…");
    lab_on_click(button, on_browse, e);
}

static int is_wide(const lab_field *f) {
    return f->type == LAB_FIELD_FILE || f->type == LAB_FIELD_SAVE || f->type == LAB_FIELD_LINES;
}

void lab_entry_build(lab_entry *e, nodis_node *parent, const lab_field *field, nodis_window *win, lab_entry_fn changed,
                     void *user) {
    const nodis_theme *t = nodis_window_theme(win);
    memset(e, 0, sizeof *e);
    e->field = field;
    e->win = win;
    e->changed = changed;
    e->user = user;
    e->view = lab_node(parent, "entry");
    lab_num(e->view, "gap", t->spacing[1]);
    lab_num(e->view, "width", is_wide(field) ? 2 * LAB_ENTRY_WIDTH + (double)t->spacing[3] : LAB_ENTRY_WIDTH);
    lab_muted(e->view, field->type == LAB_FIELD_FLAG ? " " : field->label, t);
    if (field->type == LAB_FIELD_FLAG) {
        e->control = build_control(e, e->view, "checkbox");
        lab_str(e->control, "text", field->label);
        lab_num(e->control, "min_height", INPUT_HEIGHT);
    } else if (field->type == LAB_FIELD_CHOICE) build_choice(e, t);
    else if (field->type == LAB_FIELD_FILE || field->type == LAB_FIELD_SAVE) build_path(e, t);
    else if (field->type == LAB_FIELD_LINES) {
        e->control = build_control(e, e->view, "textarea");
        lab_check(nodis_node_set_int(e->control, "rows", LINES));
    } else e->control = build_control(e, e->view, "input");
    e->problem = lab_wrap(lab_muted(e->view, "", t));
    lab_color(e->problem, "color", t->danger_text);
    lab_detach(e->problem);
    lab_entry_set(e, "", "");
    lab_entry_set_default(e, field->hint ? field->hint : "");
}

void lab_entry_free(lab_entry *e) {
    if (e->problem && !nodis_node_parent(e->problem)) nodis_node_free(e->problem);
    if (e->more_view && !nodis_node_parent(e->more_view)) nodis_node_free(e->more_view);
    e->problem = e->more_view = NULL;
}

const char *lab_entry_text(const lab_entry *e) {
    const char *text = "";
    int checked = 0;
    if (e->field->type == LAB_FIELD_FLAG) {
        nodis_node_get_bool(e->control, "checked", &checked);
        return checked ? "1" : "";
    }
    nodis_node_get_string(e->control, "value", &text);
    return e->field->type == LAB_FIELD_CHOICE && !strcmp(text, NOTHING) ? "" : text;
}

const char *lab_entry_more(const lab_entry *e) {
    const lab_choice *c = chosen(e);
    const char *text = "";
    if (c && c->more) nodis_node_get_string(e->more, "value", &text);
    return text;
}

void lab_entry_set(lab_entry *e, const char *text, const char *more) {
    if (e->field->type == LAB_FIELD_FLAG) lab_check(nodis_node_set_bool(e->control, "checked", *text != '\0'));
    else if (e->field->type == LAB_FIELD_CHOICE) lab_str(e->control, "value", *text ? text : NOTHING);
    else lab_str(e->control, "value", text);
    if (e->more) lab_str(e->more, "value", more);
    show_more(e);
}

void lab_entry_set_default(lab_entry *e, const char *text) {
    if (e->field->type == LAB_FIELD_CHOICE) {
        if (e->field->hint) lab_str(nodis_node_first_child(e->control), "text", text);
    } else if (e->field->type != LAB_FIELD_FLAG) lab_str(e->control, "placeholder", text);
}

void lab_entry_say(lab_entry *e, const char *problem) {
    lab_str(e->problem, "text", problem);
    lab_place(e->view, e->problem, NULL, *problem != '\0');
}
