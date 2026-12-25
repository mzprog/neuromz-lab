/* card.h — the cards of a page, the lines in them, and the top of a page about one thing (card.c). */
#ifndef LAB_CARD_H
#define LAB_CARD_H

#include <nodis/nodis.h>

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
/* a word in a frame: "default", "current" */
nodis_node *lab_mark(nodis_node *parent, const char *text, const nodis_theme *t);

/* The top of a page about one thing: its name with marks beside it and at the right what can be done with it, and
 * under these a line of facts. The buttons go under the name when there is no room beside it. */
typedef struct lab_hero {
    nodis_node *title, *marks, *facts, *buttons;
} lab_hero;

void lab_hero_build(lab_hero *h, nodis_node *parent, double title_min_width, const nodis_theme *t);

#endif /* LAB_CARD_H */
