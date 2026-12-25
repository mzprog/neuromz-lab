/* card.h — the parts of a page: its top, which stays while the rest scrolls, the cards, the lines and figures in them,
 * and the top of a page about one thing (card.c). */
#ifndef LAB_CARD_H
#define LAB_CARD_H

#include <nodis/nodis.h>

/* The part of a page that stays: a row for its title or the way back, how the last change went, and buttons. A line
 * under it parts it from what scrolls. (What has no room beside the others goes under them.) */
nodis_node *lab_page_head(nodis_node *parent, const nodis_theme *t);
/* the content of what scrolls under it */
nodis_node *lab_page_content(nodis_node *scroll, const nodis_theme *t);
/* What is in the place of something that the server is asked for, with a few words about that. It is not in the tree
 * yet. */
nodis_node *lab_loading(const char *text, const nodis_theme *t);
/* add a step to the way back, "Models ›": returns its button */
nodis_node *lab_step(nodis_node *way, const char *text, const nodis_theme *t);

/* a panel with a title */
typedef struct lab_card {
    nodis_node *panel, *head, *title, *body;
} lab_card;

/* Make one; it is not in the tree yet. In a row with others it takes its part of the width. */
void lab_card_build(lab_card *c, const char *title, const nodis_theme *t);
/* the row in which cards lie, as many beside each other as fit */
nodis_node *lab_cards(nodis_node *parent, const nodis_theme *t);

/* a name at the left, a value at the right */
void lab_line(nodis_node *parent, const char *name, const char *value, const nodis_theme *t);
/* a small name over a value */
void lab_figure(nodis_node *parent, const char *name, const char *value, const nodis_theme *t);
/* a bar that is full at 1 */
nodis_node *lab_bar(nodis_node *parent, double value);
/* a word in a frame: "default", "current" */
nodis_node *lab_mark(nodis_node *parent, const char *text, const nodis_theme *t);

/* The top of a page about one thing: its name with marks beside it and at the right what can be done with it, and
 * under these a line of facts. The buttons go under the name when there is no room beside it. */
typedef struct lab_hero {
    nodis_node *title, *marks, *facts, *buttons;
} lab_hero;

void lab_hero_build(lab_hero *h, nodis_node *parent, double title_min_width, const nodis_theme *t);

#endif /* LAB_CARD_H */
