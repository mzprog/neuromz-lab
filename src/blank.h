/* blank.h — what a page shows instead of a server's things: that there is no connection, or that this computer has
 * none of them (blank.c). */
#ifndef LAB_BLANK_H
#define LAB_BLANK_H

#include "backend/status.h"

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_blank {
    struct lab_app *app;
    nodis_node *view;
    nodis_node *title, *text;
    nodis_node *waits;     /* in place of the text while it connects */
    nodis_node *buttons, *switch_profile, *retry; /* `retry` is there when the connection is lost */
    const char *local_title, *local_text;
} lab_blank;

/* It is not in the tree yet. For this computer it says the first two; while it connects, `coming`. */
void lab_blank_build(lab_blank *m, struct lab_app *app, const nodis_theme *t, const char *local_title,
                       const char *local_text, const char *coming);
/* Free it if it is not in the tree now: before the window. */
void lab_blank_free(lab_blank *m);
/* there is a server, and it is connected: nothing to say */
int lab_blank_is_needed(const lab_status *s);
void lab_blank_show(lab_blank *m, const lab_status *s);

#endif /* LAB_BLANK_H */
