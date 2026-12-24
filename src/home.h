/* home.h — the Home page: the server, the user and what is there, or why there is no connection (home.c). */
#ifndef LAB_HOME_H
#define LAB_HOME_H

#include "backend/status.h"
#include "newproject.h"

#include <nodis/nodis.h>

struct lab_app;

/* a panel with a title; what is under it is made anew from each status */
typedef struct lab_card {
    nodis_node *panel, *head, *body;
} lab_card;

typedef enum lab_card_id {
    LAB_CARD_SERVER = 0,
    LAB_CARD_YOU,
    LAB_CARD_LIMITS,
    LAB_CARD_DEVICES, /* the only one for this computer */
    LAB_CARD_PROJECTS,
    LAB_CARD_COUNT
} lab_card_id;

typedef struct lab_home {
    nodis_node *page;
    nodis_node *views[LAB_CONNECTION_COUNT]; /* a view for each state; the page has one of them, or none yet */
    const nodis_theme *theme;

    /* connected */
    nodis_node *content, *header, *title, *subtitle, *refresh;
    lab_card running; /* in the content only while a job runs */
    nodis_node *monitor;
    nodis_node *rows; /* with the cards */
    lab_card cards[LAB_CARD_COUNT];
    nodis_node *new_project;
    lab_new_project dialog;
    double width;     /* the page's, in logical pixels */
    int columns, all; /* how the cards lie now: how many fit in a row; all of them, or only the devices */
    int text_columns; /* how many characters of a text fit in the card with the devices */

    /* connecting, and not connected */
    nodis_node *connecting;    /* the lines in the middle */
    nodis_node *problem;       /* the lines of the alert box */
    nodis_node *again;         /* when it is tried again */
    nodis_node *retry, *switch_profile;
} lab_home;

/* Build it in its page, which shows what it had until the first status. */
void lab_home_build(lab_home *h, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_home_free(lab_home *h);
void lab_home_show(lab_home *h, const lab_status *s);
/* The page has this width now, in logical pixels: the next lab_home_show lays the cards out for it. */
void lab_home_set_width(lab_home *h, double width);

#endif /* LAB_HOME_H */
