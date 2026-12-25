/* card.h — the cards of a page, and the lines in them (card.c). */
#ifndef LAB_CARD_H
#define LAB_CARD_H

#include "backend/status.h"
#include "rows.h"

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

/* a model or a dataset in a list, as the neuromz program lists it */
void lab_describe_stored(const lab_stored *x, lab_row_text *out);

#endif /* LAB_CARD_H */
