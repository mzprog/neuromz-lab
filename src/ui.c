/* ui.c — helpers to build and change nodes. */
#include "ui.h"

#include <SDL3/SDL_stdinc.h>

#include <stdio.h>

static nodis_status failed = NODIS_OK;
static char message[256];

void lab_check(nodis_status s) {
    if (s == NODIS_OK || failed != NODIS_OK) return;
    failed = s;
    snprintf(message, sizeof message, "%s", nodis_last_error());
}

nodis_status lab_failed(void) { return failed; }
const char *lab_failed_message(void) { return message; }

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

nodis_node *lab_line(nodis_node *parent, const char *across, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "line");
    lab_num(n, across, LAB_LINE_WIDTH);
    lab_color(n, "background", t->border);
    return n;
}

nodis_node *lab_quiet_button(nodis_node *parent, const char *text, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "button");
    lab_str(n, "text", text);
    lab_color(n, "background", t->surface_alt);
    lab_color(n, "color", t->text);
    return n;
}

/* the bytes of the first line of text */
static size_t line_length(const char *text, int columns) {
    const char *p = text, *space = NULL;
    int k;
    for (k = 0; *p && *p != '\n'; k++) {
        if (*p == ' ') space = p;
        if (k == columns) return (size_t)((space && space > text ? space : p) - text);
        SDL_StepUTF8(&p, NULL);
    }
    return (size_t)(p - text);
}

void lab_paragraph(nodis_node *parent, const char *text, int columns, nodis_color color) {
    char line[512];
    while (*text) {
        size_t n = line_length(text, columns);
        nodis_node *label;
        snprintf(line, sizeof line, "%.*s", (int)n, text);
        label = lab_label(parent, line);
        lab_color(label, "color", color);
        text += n;
        if (*text == ' ' || *text == '\n') text++;
    }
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

void lab_enable(nodis_node *n, int enabled) {
    if (enabled) lab_check(nodis_node_clear_state(n, NODIS_STATE_DISABLED));
    else lab_check(nodis_node_set_state(n, NODIS_STATE_DISABLED));
}

void lab_num(nodis_node *n, const char *key, double value) { lab_check(nodis_node_set_number(n, key, value)); }
void lab_str(nodis_node *n, const char *key, const char *value) { lab_check(nodis_node_set_string(n, key, value)); }
void lab_color(nodis_node *n, const char *key, nodis_color value) { lab_check(nodis_node_set_color(n, key, value)); }

void lab_on_click(nodis_node *n, nodis_handler_fn fn, void *user) {
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CLICK, fn, user));
}
