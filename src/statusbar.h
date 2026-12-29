/* statusbar.h — the bar at the bottom: the connection, and what the user asked for that goes on now (statusbar.c). */
#ifndef LAB_STATUSBAR_H
#define LAB_STATUSBAR_H

#include "connection.h"

typedef struct lab_statusbar {
    nodis_node *bar;
    nodis_node *connection; /* the dot and the text: what shows the tooltip */
    nodis_node *dot, *text;
    nodis_node *work;       /* at the right, while something goes on: */
    nodis_node *work_text;  /* what it is, beside a spinner */
    int working;            /* so many things go on */
} lab_statusbar;

void lab_statusbar_build(lab_statusbar *b, nodis_node *parent, const nodis_theme *t);
double lab_statusbar_height(void);
/* the dot's colour, the text beside it, and the tooltip over both */
void lab_statusbar_set_connection(lab_statusbar *b, const nodis_theme *t, lab_connection c, const char *text,
                                  const char *tooltip);
/* Something that the user asked for goes on now, from the moment it was asked for: `text` says what ("Working on 2
 * saved versions…"), until lab_statusbar_work_ended. The bar shows the newest of those that go on. */
void lab_statusbar_work(lab_statusbar *b, const char *text);
void lab_statusbar_work_ended(lab_statusbar *b);
/* Free what is not in the tree now: before the window. */
void lab_statusbar_free(lab_statusbar *b);

#endif /* LAB_STATUSBAR_H */
