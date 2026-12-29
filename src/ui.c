/* ui.c — helpers to build and change nodes. */
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static nodis_status failed = NODIS_OK;
static char *message; /* Nodis's words, whole (NULL: none, or no memory for them) */
static const char *doing = "Lab stopped working", *words = "";

void lab_check(nodis_status s) {
    if (s == NODIS_OK || failed != NODIS_OK) return;
    failed = s;
    {
        const char *said = nodis_last_error();
        size_t n = strlen(said) + 1;
        message = malloc(n); /* (once: it is kept until the end) */
        if (message) memcpy(message, said, n);
    }
    words = s == NODIS_ERR_NOMEM ? "Out of memory" : doing;
}

void lab_doing(const char *failure) { doing = failure; }
const char *lab_failed_words(void) { return words; }

nodis_status lab_failed(void) { return failed; }

const char *lab_no_file_dialog(void) {
#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    return "The file dialog could not open: on this system it needs a desktop portal or the program zenity";
#else
    return "The system's file dialog could not open";
#endif
}
const char *lab_no_window(void) {
#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    return "Lab's window could not open: it needs a desktop (Wayland or X11)";
#else
    return "Lab's window could not open";
#endif
}
const char *lab_failed_message(void) { return message ? message : ""; }

nodis_node *lab_node(nodis_node *parent, const char *tag) {
    nodis_node *n = NULL;
    nodis_status s = nodis_node_create(&n, tag);
    if (s == NODIS_OK && (s = nodis_node_append(parent, n)) != NODIS_OK) {
        nodis_node_free(n);
        n = NULL;
    }
    lab_check(s);
    return n;
}

nodis_node *lab_row(nodis_node *parent, const char *tag) {
    nodis_node *n = lab_node(parent, tag);
    lab_str(n, "direction", "row");
    lab_str(n, "align", "center");
    return n;
}

nodis_node *lab_label(nodis_node *parent, const char *text) {
    nodis_node *n = lab_node(parent, "label");
    lab_str(n, "text", text);
    return n;
}

nodis_node *lab_spacer(nodis_node *parent) {
    nodis_node *n = lab_node(parent, "spacer");
    lab_num(n, "grow", 1);
    return n;
}

nodis_node *lab_dot(nodis_node *parent, double size) {
    nodis_node *n = lab_node(parent, "dot");
    lab_num(n, "width", size);
    lab_num(n, "height", size);
    lab_num(n, "radius", size / 2);
    return n;
}

void lab_border(nodis_node *n, const char *side, const nodis_theme *t) {
    lab_num(n, side, LAB_LINE);
    lab_color(n, "border_color", t->border);
}

static nodis_node *add_button(nodis_node *parent, const char *text, const char *variant) {
    nodis_node *n = lab_node(parent, "button");
    lab_str(n, "text", text);
    lab_str(n, "variant", variant);
    return n;
}

nodis_node *lab_quiet_button(nodis_node *parent, const char *text) { return add_button(parent, text, "secondary"); }
nodis_node *lab_danger_button(nodis_node *parent, const char *text) { return add_button(parent, text, "danger"); }

nodis_node *lab_muted(nodis_node *parent, const char *text, const nodis_theme *t) {
    nodis_node *n = lab_label(parent, text);
    lab_num(n, "font_size", t->font_small);
    lab_color(n, "color", t->text_muted);
    return n;
}

nodis_node *lab_heading(nodis_node *parent, const char *text, double size) {
    nodis_node *n = lab_label(parent, text);
    lab_num(n, "font_size", size);
    lab_str(n, "font_weight", "semibold");
    return n;
}

nodis_node *lab_wrap(nodis_node *label) {
    lab_check(nodis_node_set_bool(label, "wrap", 1));
    return label;
}

nodis_node *lab_paragraph(nodis_node *parent, const char *text, nodis_color color) {
    nodis_node *n = lab_wrap(lab_label(parent, text));
    lab_color(n, "color", color);
    return n;
}

nodis_node *lab_dialog(const char *title, double width, const nodis_theme *t) {
    nodis_node *n = NULL;
    lab_check(nodis_node_create(&n, "panel"));
    lab_num(n, "width", width);
    lab_num(n, "gap", t->spacing[3]);
    lab_num(n, "shadow", 3);
    lab_heading(n, title, t->font_large);
    return n;
}

void lab_clear(nodis_node *n) {
    nodis_node *child;
    while ((child = nodis_node_first_child(n)) != NULL) nodis_node_free(child);
}

void lab_detach(nodis_node *n) {
    if (nodis_node_parent(n)) lab_check(nodis_node_detach(n));
}

void lab_attach(nodis_node *parent, nodis_node *n) {
    lab_detach(n);
    lab_check(nodis_node_append(parent, n));
}

void lab_place(nodis_node *parent, nodis_node *n, nodis_node *next, int shown) {
    if (shown == (nodis_node_parent(n) != NULL)) return;
    if (!shown) lab_check(nodis_node_detach(n));
    else if (next && nodis_node_parent(next) == parent) lab_check(nodis_node_insert_before(parent, n, next));
    else lab_check(nodis_node_append(parent, n));
}

void lab_scroll_to_top(nodis_node *n) {
    double offset = 0;
    if (nodis_node_get_number(n, "offset_y", &offset) == NODIS_OK && offset != 0) lab_num(n, "offset_y", 0);
    for (n = nodis_node_first_child(n); n; n = nodis_node_next_sibling(n)) lab_scroll_to_top(n);
}

void lab_enable(nodis_node *n, int enabled) {
    if (enabled) lab_check(nodis_node_clear_state(n, NODIS_STATE_DISABLED));
    else lab_check(nodis_node_set_state(n, NODIS_STATE_DISABLED));
}

void lab_focus(nodis_node *n) { lab_check(nodis_node_focus(n)); }

void lab_num(nodis_node *n, const char *key, double value) { lab_check(nodis_node_set_number(n, key, value)); }
void lab_str(nodis_node *n, const char *key, const char *value) { lab_check(nodis_node_set_string(n, key, value)); }
void lab_color(nodis_node *n, const char *key, nodis_color value) { lab_check(nodis_node_set_color(n, key, value)); }

void lab_on_click(nodis_node *n, nodis_handler_fn fn, void *user) {
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CLICK, fn, user));
}
