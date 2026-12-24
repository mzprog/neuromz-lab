/* statusbar.h — the bar at the bottom: the connection (statusbar.c). */
#ifndef LAB_STATUSBAR_H
#define LAB_STATUSBAR_H

#include "connection.h"

typedef struct lab_statusbar {
    nodis_node *bar;
    nodis_node *connection; /* the dot and the text: what shows the tooltip */
    nodis_node *dot, *text;
} lab_statusbar;

void lab_statusbar_build(lab_statusbar *b, nodis_node *parent, const nodis_theme *t);
double lab_statusbar_height(void);
/* the dot's colour, the text beside it, and the tooltip over both */
void lab_statusbar_set_connection(lab_statusbar *b, const nodis_theme *t, lab_connection c, const char *text,
                                  const char *tooltip);

#endif /* LAB_STATUSBAR_H */
