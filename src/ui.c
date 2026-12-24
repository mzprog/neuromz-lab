/* ui.c — helpers to build and change nodes. */
#include "ui.h"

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

void lab_num(nodis_node *n, const char *key, double value) { lab_check(nodis_node_set_number(n, key, value)); }
void lab_str(nodis_node *n, const char *key, const char *value) { lab_check(nodis_node_set_string(n, key, value)); }
void lab_color(nodis_node *n, const char *key, nodis_color value) { lab_check(nodis_node_set_color(n, key, value)); }

void lab_on_click(nodis_node *n, nodis_handler_fn fn, void *user) {
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CLICK, fn, user));
}
