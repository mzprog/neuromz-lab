/* changer.h — what a page needs to change things on the server: one change at a time (or several that belong together),
 * a question before it when it must be asked, and a line that says what became of it (changer.c). */
#ifndef LAB_CHANGER_H
#define LAB_CHANGER_H

#include "backend/backend.h"
#include "backend/status.h"

struct lab_app;

typedef struct lab_changer {
    struct lab_app *app;
    void *page;            /* whose it is; it gives these: */
    nodis_node *outcome;   /* the line, */
    nodis_node *busy;      /* and before it, while it waits, what says that something is going on */
    const char *about;     /* the name of what shows, "" for nothing: a change is spoken of where it was made */
    /* What is known of what shows, as of a project with the models, the datasets and the jobs that can be changed
     * there. NULL: nothing is now, and nothing can be changed. */
    const lab_details *(*known)(void *page);
    void (*allow)(void *page, int allowed); /* let its buttons work, or not */

    int waiting;           /* for the server's answer to a change */
    const char *changed;             /* what that is made in: `about` then; held (lab_hold), whole (a profile's name
                                      * has any length: round 5c, changed[256]) */
    void (*agreed)(void *user); /* what the open question is about; NULL: none is open */
    void *user;
} lab_changer;

/* Add the line to the top of the page, where it is at least so wide. (`app`, `page` and the rest are set before.) */
void lab_changer_build(lab_changer *c, nodis_node *head, double min_width, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_changer_free(lab_changer *c);
void lab_changer_say(lab_changer *c, const char *text, nodis_color color);
/* Call agreed(user) if the user clicks the button `yes` (no NULL: "Cancel" is on the other one); flags as those of
 * nodis_window_confirm. */
void lab_changer_ask(lab_changer *c, const char *title, const char *text, const char *yes, const char *no,
                     unsigned flags, void (*agreed)(void *user), void *user);
/* Ask the server for these changes; `what` says what is done ("Deleting…"), until lab_changer_end. Nothing else can be
 * changed then. */
void lab_changer_start(lab_changer *c, const char *what, const lab_change *all, size_t count, lab_done_fn fn,
                       void *user);
/* They have ended; error NULL: it went well, and then `what` says so. (A dialog that made a change by itself says so
 * here, too.) 0: the page shows something else now, and nothing is said of it there. */
int lab_changer_end(lab_changer *c, const char *error, const char *what);
/* Let the buttons work if something can be changed now. */
void lab_changer_allow(lab_changer *c);
/* With each status: what was asked for before the connection was made anew has no answer. */
void lab_changer_show(lab_changer *c, const lab_status *s);

#endif /* LAB_CHANGER_H */
