/* chooser.h — a dropdown whose names come from the server: they are put in it anew only when they are others, so that
 * an open one stays as it is (chooser.c). */
#ifndef LAB_CHOOSER_H
#define LAB_CHOOSER_H

#include "backend/command.h"

#include <nodis/nodis.h>

typedef struct lab_chooser {
    nodis_node *dropdown; /* its first option is there already, and stays */
    lab_command names;    /* those that follow it */
} lab_chooser;

/* It takes the names, which are empty then. */
void lab_chooser_offer(lab_chooser *c, lab_command *names);
void lab_chooser_free(lab_chooser *c);

#endif /* LAB_CHOOSER_H */
