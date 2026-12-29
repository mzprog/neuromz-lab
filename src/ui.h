/* ui.h — helpers to build and change nodes (ui.c). A failure does not stop the building: the first one is kept,
 * and the program reports it. */
#ifndef LAB_UI_H
#define LAB_UI_H

#include <nodis/nodis.h>

/* Keep s, with Nodis's message, if it is the first failure. */
void lab_check(nodis_status s);
/* the first failure (NODIS_OK: none) and its message ("") */
nodis_status lab_failed(void);
const char *lab_failed_message(void);
/* What Lab does now, as the words that a failure in it is told in ("The window could not open"); the first failure
 * keeps the words of then. */
void lab_doing(const char *failure);
/* the first failure in Lab's own words: "Out of memory", or what was done then */
const char *lab_failed_words(void);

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

/* a line at one side of the node ("border_top", …). It takes no room: the node's padding there is LAB_LINE more. */
#define LAB_LINE 1
void lab_border(nodis_node *n, const char *side, const nodis_theme *t);

/* a button that is not the main thing to do; one that deletes something */
nodis_node *lab_quiet_button(nodis_node *parent, const char *text);
nodis_node *lab_danger_button(nodis_node *parent, const char *text);
/* a small label to read; a title */
nodis_node *lab_muted(nodis_node *parent, const char *text, const nodis_theme *t);
nodis_node *lab_heading(nodis_node *parent, const char *text, double size);
/* Let a label's text go on in new rows where its room ends; returns the label. */
nodis_node *lab_wrap(nodis_node *label);
/* a text that does so */
nodis_node *lab_paragraph(nodis_node *parent, const char *text, nodis_color color);
/* a panel with a title, to fill and to open as a modal */
nodis_node *lab_dialog(const char *title, double width, const nodis_theme *t);
/* free what is in n */
void lab_clear(nodis_node *n);
/* Put n in parent as its last child, or take it out of where it is; it may be there already. */
void lab_attach(nodis_node *parent, nodis_node *n);
void lab_detach(nodis_node *n);
/* n is in parent, before `next` (when that is there, else as its last child), or (shown 0) nowhere. Nothing happens to
 * it when that is so already: it keeps the focus, and a press on it. */
void lab_place(nodis_node *parent, nodis_node *n, nodis_node *next, int shown);
void lab_enable(nodis_node *n, int enabled);
/* What scrolls in n, and n itself, goes back to its start. */
void lab_scroll_to_top(nodis_node *n);
/* give it the focus, as a click on it does */
void lab_focus(nodis_node *n);

void lab_num(nodis_node *n, const char *key, double value);
void lab_str(nodis_node *n, const char *key, const char *value);
void lab_color(nodis_node *n, const char *key, nodis_color value);
/* What Lab says when the system's dialog for a file or a folder cannot open (its callback has a status that is not
 * NODIS_OK), and when the clipboard does not take a text: in its own words, not SDL's or Nodis's. */
const char *lab_no_file_dialog(void);
/* what is told when the window cannot open, as that */
const char *lab_no_window(void);
#define LAB_NO_CLIPBOARD "The text could not be put on the clipboard"

/* call fn(ev, user) when n is clicked */
void lab_on_click(nodis_node *n, nodis_handler_fn fn, void *user);

#endif /* LAB_UI_H */
