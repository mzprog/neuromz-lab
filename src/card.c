/* card.c — the cards of a page, and the lines in them. */
#include "card.h"

#include "format.h"
#include "ui.h"

#include <stdio.h>

#define CARD_MIN_WIDTH 320

void lab_card_build(lab_card *c, const char *title, const nodis_theme *t) {
    lab_check(nodis_node_create(&c->panel, "panel"));
    lab_num(c->panel, "gap", t->spacing[3]);
    lab_num(c->panel, "grow", 1); /* in its row */
    lab_num(c->panel, "min_width", CARD_MIN_WIDTH);
    c->head = lab_row(c->panel, "head");
    c->title = lab_heading(c->head, title, t->font_normal);
    c->body = lab_node(c->panel, "body");
    lab_num(c->body, "gap", t->spacing[2]);
}

nodis_node *lab_cards(nodis_node *parent, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "cards");
    lab_str(n, "direction", "row");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[4]);
    return n;
}

void lab_line(nodis_node *parent, const char *name, const char *value, const nodis_theme *t) {
    nodis_node *n = lab_row(parent, "line");
    lab_num(n, "gap", t->spacing[2]);
    lab_str(n, "align", "start");
    lab_color(lab_label(n, name), "color", t->text_muted);
    n = lab_wrap(lab_label(n, value));
    lab_num(n, "grow", 1);
    lab_str(n, "text_align", "end");
}

nodis_node *lab_mark(nodis_node *parent, const char *text, const nodis_theme *t) {
    nodis_node *n = lab_muted(parent, text, t);
    lab_num(n, "padding_left", t->spacing[1]);
    lab_num(n, "padding_right", t->spacing[1]);
    lab_num(n, "radius", t->radius_small);
    lab_color(n, "background", t->surface_alt);
    return n;
}

void lab_describe_stored(const lab_stored *x, lab_row_text *out) {
    char when[32], expires[32], version[32] = "";
    snprintf(out->name, sizeof out->name, "%s", x->name);
    lab_format_bytes(x->size, out->value, sizeof out->value);
    lab_format_time(x->changed, when, sizeof when);
    lab_format_time(x->expires, expires, sizeof expires);
    if (x->version) snprintf(version, sizeof version, "v%lld · ", x->version);
    snprintf(out->more, sizeof out->more, "%s%s · %s · %s%s%s%s%s%s%s", version, x->kind, x->owner, when,
             x->made_by[0] ? " · made by " : "", x->made_by, x->path[0] ? " · the server's file " : "", x->path,
             x->expires ? " · deleted " : "", x->expires ? expires : "");
}
