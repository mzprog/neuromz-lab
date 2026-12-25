/* card.c — the parts that the pages have in common. */
#include "card.h"

#include "ui.h"

#define PAGE_HEAD_HEIGHT 66 /* with a button in it: the line is at the same place without one */
#define CARD_MIN_WIDTH 320

nodis_node *lab_page_head(nodis_node *parent, const nodis_theme *t) {
    nodis_node *n = lab_row(parent, "head");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[4]);
    lab_num(n, "padding", t->spacing[5]);
    lab_num(n, "padding_top", t->spacing[4]);
    lab_num(n, "padding_bottom", t->spacing[4] + LAB_LINE);
    lab_num(n, "min_height", PAGE_HEAD_HEIGHT);
    lab_border(n, "border_bottom", t);
    return n;
}

nodis_node *lab_page_content(nodis_node *scroll, const nodis_theme *t) {
    nodis_node *n = lab_node(scroll, "content");
    lab_num(n, "padding", t->spacing[5]);
    lab_num(n, "padding_top", t->spacing[4]);
    lab_num(n, "gap", t->spacing[4]);
    return n;
}

nodis_node *lab_loading(const char *text, const nodis_theme *t) {
    nodis_node *n = NULL, *spinner;
    lab_check(nodis_node_create(&n, "loading"));
    lab_str(n, "align", "center");
    lab_num(n, "padding", t->spacing[6]);
    spinner = lab_node(n, "spinner");
    lab_str(spinner, "text", text);
    lab_color(spinner, "color", t->accent);
    return n;
}

nodis_node *lab_step(nodis_node *way, const char *text, const nodis_theme *t) {
    nodis_node *n = lab_quiet_button(way, text, t);
    lab_muted(way, "›", t);
    return n;
}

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

void lab_figure(nodis_node *parent, const char *name, const char *value, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "figure");
    lab_num(n, "gap", t->spacing[0]);
    lab_muted(n, name, t);
    lab_label(n, value);
}

nodis_node *lab_bar(nodis_node *parent, double value) {
    nodis_node *n = lab_node(parent, "progress");
    lab_num(n, "value", value > 1 ? 1 : value);
    return n;
}

nodis_node *lab_mark(nodis_node *parent, const char *text, const nodis_theme *t) {
    nodis_node *n = lab_muted(parent, text, t);
    lab_num(n, "padding_left", t->spacing[1]);
    lab_num(n, "padding_right", t->spacing[1]);
    lab_num(n, "radius", t->radius_small);
    lab_color(n, "background", t->surface_alt);
    return n;
}

void lab_hero_build(lab_hero *h, nodis_node *parent, double title_min_width, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "hero"), *top = lab_row(n, "top"), *line = lab_row(top, "line");
    lab_num(n, "gap", t->spacing[2]);
    lab_check(nodis_node_set_bool(top, "flex_wrap", 1));
    lab_num(top, "gap", t->spacing[3]);
    lab_num(line, "grow", 1);
    lab_num(line, "min_width", title_min_width);
    lab_check(nodis_node_set_bool(line, "flex_wrap", 1)); /* the marks go under a long name */
    lab_num(line, "gap", t->spacing[2]);
    h->title = lab_wrap(lab_heading(line, "", t->font_title));
    h->marks = lab_row(line, "marks");
    lab_num(h->marks, "gap", t->spacing[2]);
    h->buttons = lab_row(top, "buttons");
    lab_check(nodis_node_set_bool(h->buttons, "flex_wrap", 1));
    lab_num(h->buttons, "gap", t->spacing[2]);
    h->facts = lab_wrap(lab_muted(n, "", t));
}
