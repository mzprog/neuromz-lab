/* ui.h — helpers to build and change nodes (ui.c). A failure does not stop the building: the first one is kept,
 * and the program reports it. */
#ifndef LAB_UI_H
#define LAB_UI_H

#include <nodis/nodis.h>

#define LAB_LINE_WIDTH 1

/* Keep s, with Nodis's message, if it is the first failure. */
void lab_check(nodis_status s);
/* the first failure (NODIS_OK: none) and its message ("") */
nodis_status lab_failed(void);
const char *lab_failed_message(void);

/* A new node with this tag, the last child of parent (NULL on failure; the setters below take that too). */
nodis_node *lab_node(nodis_node *parent, const char *tag);
/* the same, a row (its children beside each other, centred across) */
nodis_node *lab_row(nodis_node *parent, const char *tag);
/* a label with this text */
nodis_node *lab_label(nodis_node *parent, const char *text);
/* an empty node that takes the space its siblings leave */
nodis_node *lab_spacer(nodis_node *parent);
/* a round dot, `size` logical pixels across */
nodis_node *lab_dot(nodis_node *parent, double size);

/* a line between two parts of a row ("width") or of a column ("height") */
nodis_node *lab_line(nodis_node *parent, const char *across, const nodis_theme *t);

/* a button that is not the main thing to do: the text on a quiet background */
nodis_node *lab_quiet_button(nodis_node *parent, const char *text, const nodis_theme *t);
/* A text in small lines of at most `columns` characters, cut between words where it can be: labels do not wrap. */
void lab_paragraph(nodis_node *parent, const char *text, int columns, nodis_color color);
/* free what is in n */
void lab_clear(nodis_node *n);
/* Put n in parent as its last child, or take it out of where it is; it may be there already. */
void lab_attach(nodis_node *parent, nodis_node *n);
void lab_detach(nodis_node *n);
void lab_enable(nodis_node *n, int enabled);

void lab_num(nodis_node *n, const char *key, double value);
void lab_str(nodis_node *n, const char *key, const char *value);
void lab_color(nodis_node *n, const char *key, nodis_color value);
/* call fn(ev, user) when n is clicked */
void lab_on_click(nodis_node *n, nodis_handler_fn fn, void *user);

#endif /* LAB_UI_H */
