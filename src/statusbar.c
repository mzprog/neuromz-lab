/* statusbar.c — the bar at the bottom: a dot in the connection's colour, and its text; at the right, while something
 * goes on that the user asked for, a spinner and what it is. */
#include "statusbar.h"

#include "ui.h"

#define BAR_HEIGHT 32
#define DOT_SIZE 8
#define SPINNER_SIZE 14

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
    lab_spacer(b->bar); /* (what goes on is at the right) */
    b->work = lab_row(b->bar, "work");
    lab_num(b->work, "padding_left", t->spacing[4]);
    lab_num(b->work, "padding_right", t->spacing[4]);
    lab_num(b->work, "gap", t->spacing[2]);
    lab_num(lab_node(b->work, "spinner"), "size", SPINNER_SIZE);
    b->work_text = lab_label(b->work, "");
    lab_num(b->work_text, "font_size", t->font_small);
    lab_color(b->work_text, "color", t->text_muted);
    lab_detach(b->work);
}

void lab_statusbar_free(lab_statusbar *b) {
    if (!nodis_node_parent(b->work)) nodis_node_free(b->work);
}

void lab_statusbar_work(lab_statusbar *b, const char *text) {
    b->working++;
    lab_str(b->work_text, "text", text);
    if (!nodis_node_parent(b->work)) lab_attach(b->bar, b->work);
}

void lab_statusbar_work_ended(lab_statusbar *b) {
    if (b->working > 0) b->working--;
    if (!b->working && nodis_node_parent(b->work)) lab_detach(b->work);
}

void lab_statusbar_set_connection(lab_statusbar *b, const nodis_theme *t, lab_connection c, const char *text,
                                  const char *tooltip) {
    lab_color(b->dot, "background", lab_connection_color(t, c));
    lab_str(b->text, "text", text);
    lab_str(b->connection, "tooltip", tooltip);
}
