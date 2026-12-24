/* app.h — NeuroMZ Lab: its window and the parts of it (app.c).
 *
 *   ┌────────────────────────────────────────────┐
 *   │ topbar    NeuroMZ Lab      Model: name  (?) │
 *   ├──────────┬─────────────────────────────────┤
 *   │ sidemenu │ pages: the current one          │
 *   ├──────────┴─────────────────────────────────┤
 *   │ statusbar                                  │
 *   └────────────────────────────────────────────┘
 */
#ifndef LAB_APP_H
#define LAB_APP_H

#include "connection.h"
#include "pages.h"
#include "sidemenu.h"
#include "statusbar.h"
#include "topbar.h"

#define LAB_NAME "NeuroMZ Lab"

typedef struct lab_app {
    nodis_window *win;
    lab_topbar topbar;
    lab_sidemenu sidemenu;
    lab_pages pages;
    lab_statusbar statusbar;
} lab_app;

/* Make the window with everything in it, on the Home page, not connected. On failure *out is NULL. */
nodis_status lab_app_create(lab_app **out);
/* Run the window until the user closes it. */
nodis_status lab_app_run(lab_app *app);
/* (NULL is allowed) */
void lab_app_free(lab_app *app);

/* Go to a page. */
void lab_app_show(lab_app *app, lab_page page);
/* Show the name of the loaded model (NULL: none). */
void lab_app_set_model(lab_app *app, const char *name);
/* Show the state of the connection: on the avatar, and in the status bar with this text and tooltip. */
void lab_app_set_connection(lab_app *app, lab_connection c, const char *text, const char *tooltip);

#endif /* LAB_APP_H */
