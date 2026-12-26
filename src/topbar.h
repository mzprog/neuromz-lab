/* topbar.h — the bar at the top: the name, the loaded model, and the avatar with its menu (topbar.c). */
#ifndef LAB_TOPBAR_H
#define LAB_TOPBAR_H

#include "connection.h"

struct lab_app;

typedef struct lab_topbar {
    nodis_node *bar;
    nodis_node *model;          /* the pill with the loaded model; NULL when there is none */
    nodis_node *avatar, *dot;   /* the button with the user's letter, and the connection's dot on it */
    nodis_node *menu;           /* the avatar's menu: */
    nodis_node *account, *role; /* lines to read: user@host; the role and the profile */
    nodis_node *profiles;       /* a submenu: the profiles to switch to */
    nodis_node *add_profile, *server, *settings;
} lab_topbar;

void lab_topbar_build(lab_topbar *b, struct lab_app *app, nodis_node *parent, const nodis_theme *t);
double lab_topbar_height(void);
/* Open the avatar's menu. */
void lab_topbar_open_menu(struct lab_app *app);
/* Show the name of the loaded model; NULL: none is loaded, and nothing shows. */
void lab_topbar_set_model(lab_topbar *b, const nodis_theme *t, const char *name);
void lab_topbar_set_connection(lab_topbar *b, const nodis_theme *t, lab_connection c);
/* Show who the user is and where: the letter on the avatar, and the first lines of its menu; and the profiles. */
void lab_topbar_set_account(lab_topbar *b, struct lab_app *app, const lab_status *s);

#endif /* LAB_TOPBAR_H */
