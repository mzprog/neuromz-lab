/* serverpage.h — the Server page: what the server is, its users and their tokens, and what a user stores and may; for
 * this computer, what it and Lab are (serverpage.c). */
#ifndef LAB_SERVERPAGE_H
#define LAB_SERVERPAGE_H

#include "blank.h"
#include "card.h"
#include "changer.h"
#include "chooser.h"
#include "items.h"
#include "serverforms.h"
#include "setform.h"

typedef enum lab_server_tab {
    LAB_SERVER_OVERVIEW = 0,
    LAB_SERVER_STORAGE,
    LAB_SERVER_LIMITS,
    LAB_SERVER_USERS,  /* these two only on a server with accounts */
    LAB_SERVER_TOKENS,
    LAB_SERVER_TABS
} lab_server_tab;

typedef struct lab_server_page {
    struct lab_app *app;
    nodis_node *page;      /* it has the head and under it the view or the message */
    nodis_node *title;
    nodis_node *view, *content;
    lab_hero hero;         /* the server: its address, and what one is there; with these, for who may: */
    nodis_node *own_password, *release;
    nodis_node *about;     /* why there is nothing to see */
    nodis_node *asking;    /* until it told of another user, too */
    nodis_node *loading;   /* until the server told, in place of these: */
    nodis_node *tabs, *tab[LAB_SERVER_TABS];
    nodis_node *cards, *wide; /* the overview: figures, and a long text */
    nodis_node *of_user;   /* over the storage or the limits, for an admin: whose they are */
    lab_chooser users;
    nodis_node *user_actions, *new_user, *new_token; /* (the first is there for an admin) */
    nodis_node *box[LAB_SERVER_TABS]; /* what of that user is in these two, or nothing until it is known: */
    nodis_node *kinds;     /* how much is stored of each kind, over */
    lab_items kept, people, tokens;
    nodis_node *limits_title, *limits_lines, *system_lines;
    lab_setform limits;    /* under those lines, for an admin */
    lab_blank message;     /* why there is no server now */
    lab_changer changer;
    lab_server_forms forms;
    lab_details list;      /* what the changer knows: the users, the tokens and what is stored */
    char wanted[LAB_NAME_SIZE];       /* the user that is chosen; "": oneself */
    const char *profile; /* held (lab_hold; round 5c: profile[64]) */
    char limit_of[LAB_NAME_SIZE];
} lab_server_page;

void lab_server_page_build(lab_server_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_server_page_free(lab_server_page *p);
/* "Server", or for a profile without one "This computer" */
const char *lab_server_page_title(const lab_status *s);
/* Go back to the first tab, and to one's own storage and limits. */
void lab_server_page_leave(lab_server_page *p);
void lab_server_page_show(lab_server_page *p, const lab_status *s);

#endif /* LAB_SERVERPAGE_H */
