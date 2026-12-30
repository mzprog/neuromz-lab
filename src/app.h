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

#include "backend/backend.h"
#include "connection.h"
#include "form.h"
#include "home.h"
#include "jobs.h"
#include "models.h"
#include "newmodel.h"
#include "newproject.h"
#include "pages.h"
#include "password.h"
#include "projects.h"
#include "run.h"
#include "serverpage.h"
#include "settings.h"
#include "sidemenu.h"
#include "statusbar.h"
#include "topbar.h"
#include "train.h"

#define LAB_NAME "NeuroMZ Lab"

typedef struct lab_app {
    nodis_window *win;
    lab_topbar topbar;
    lab_sidemenu sidemenu;
    lab_pages pages;
    lab_home home;
    lab_projects projects;
    lab_models_page models;
    lab_newmodel new_model;
    lab_train train;
    lab_run_page run;
    lab_jobs_page jobs;
    lab_server_page server;
    lab_settings settings;
    lab_password password;
    lab_form form; /* the dialog that asks for a few things, for all pages */
    lab_statusbar statusbar;
    lab_backend *backend;     /* NULL before lab_app_connect */
    const lab_status *status; /* the backend's last one; NULL: none yet */
    uint64_t seconds;         /* the timer that counts in the connection's tooltip; 0: the mouse is not there */
    char *switching;          /* the profile that lab_app_switch goes to, once what Settings has is saved or not: whole
                               * (round 5c: char[64], which went to another profile than a longer name) */
} lab_app;

/* Make the window with everything in it, on the Home page, not connected. On failure *out is NULL. */
nodis_status lab_app_create(lab_app **out);
/* Connect to the default profile of the client configuration, and show how that goes, from the first moments of
 * lab_app_run on. The connection is checked every check_interval_ms; jobs that run are looked at every
 * job_interval_ms while a page shows them, and one that is watched alone every second. */
nodis_status lab_app_connect(lab_app *app, int check_interval_ms, int job_interval_ms);
/* Use another profile, for as long as the program runs, from the menu of the avatar: no dialog is open then. If the
 * Settings form has changes that are not saved, it asks first: save them, discard them, or go back. */
void lab_app_switch(lab_app *app, const char *profile);
/* Run the window until the user closes it. */
nodis_status lab_app_run(lab_app *app);
/* (NULL is allowed) */
void lab_app_free(lab_app *app);

/* The window's least size, in logical pixels: nothing is cut in it, on any page, but on a screen that
 * is lower. The user cannot make it smaller. */
void lab_app_min_size(const lab_app *app, double *width, double *height);

/* Go to a page. */
void lab_app_show(lab_app *app, lab_page page);
/* The same, and it is at its first view, at the top, whatever was open there: the side menu does it. */
void lab_app_show_top(lab_app *app, lab_page page);
/* Go to the Projects page, to all about this project. */
void lab_app_open_project(lab_app *app, const char *name);
/* Go to the Models page, to all about this model of the project in use. */
void lab_app_open_model(lab_app *app, const char *name);
/* The same for one of this computer: the file NAME.nmz in this folder. */
void lab_app_open_file(lab_app *app, const char *folder, const char *name);
/* Go to the Train page with this model, or with the file at this path on this computer. */
void lab_app_open_train(lab_app *app, const char *model);
/* The same with the Run page. */
void lab_app_open_run(lab_app *app, const char *model);
/* Go to the Jobs page, to all about this job, of any project. */
void lab_app_open_job(lab_app *app, const char *id);
/* The same, to watch the plan of a model (backend/status.h says which one). */
void lab_app_open_plan(lab_app *app, const lab_jobs_wanted *w);
/* What a page shows has changed: have the backend read what that needs, and no more. */
void lab_app_follow(lab_app *app);
/* Show the name of the loaded model (NULL: none). */
void lab_app_set_model(lab_app *app, const char *name);
/* Show the state of the connection: on the avatar, and in the status bar with this text and tooltip. */
void lab_app_set_connection(lab_app *app, lab_connection c, const char *text, const char *tooltip);

#endif /* LAB_APP_H */
