/* statusbar.c — the bar at the bottom: a dot in the connection's colour, and its text. */
#include "statusbar.h"

#include "ui.h"

#define BAR_HEIGHT 32
#define DOT_SIZE 8

double lab_statusbar_height(void) { return BAR_HEIGHT + LAB_LINE; }

void lab_statusbar_build(lab_statusbar *b, nodis_node *parent, const nodis_theme *t) {
    b->bar = lab_node(parent, "statusbar");
    lab_str(b->bar, "direction", "row"); /* (what is in it is as high as the bar) */
    lab_num(b->bar, "height", lab_statusbar_height());
    lab_num(b->bar, "padding_top", LAB_LINE);
    lab_border(b->bar, "border_top", t);
    lab_color(b->bar, "background", t->surface);
    b->connection = lab_row(b->bar, "connection");
    lab_num(b->connection, "padding_left", t->spacing[4]);
    lab_num(b->connection, "padding_right", t->spacing[4]);
    lab_num(b->connection, "gap", t->spacing[2]);
    b->dot = lab_dot(b->connection, DOT_SIZE);
    b->text = lab_label(b->connection, "");
    lab_num(b->text, "font_size", t->font_small);
    lab_color(b->text, "color", t->text_muted);
}

void lab_statusbar_set_connection(lab_statusbar *b, const nodis_theme *t, lab_connection c, const char *text,
                                  const char *tooltip) {
    lab_color(b->dot, "background", lab_connection_color(t, c));
    lab_str(b->text, "text", text);
    lab_str(b->connection, "tooltip", tooltip);
}
