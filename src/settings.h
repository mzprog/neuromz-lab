/* settings.h — the Settings page: the profiles of the client configuration, and a form for one of them (settings.c). */
#ifndef LAB_SETTINGS_H
#define LAB_SETTINGS_H

#include "backend/profile.h"

#include <nodis/nodis.h>

struct lab_app;

/* what a save asked for from elsewhere came to: error NULL, it is saved */
typedef void (*lab_settings_fn)(const char *error, void *user);

/* a text that is hidden behind dots until its button is clicked */
typedef struct lab_secret {
    nodis_node *field, *input, *show;
} lab_secret;

typedef struct lab_settings {
    struct lab_app *app;
    nodis_node *list, *add; /* a button for each profile; the one that begins a new one */
    nodis_node *columns;    /* the profiles, and beside them the form, or the faulty line */
    nodis_node *form;
    nodis_node *title;
    nodis_node *fields, *name, *mode;
    nodis_node *server, *host, *port;     /* a row; only for a server, as those after it */
    nodis_node *sign_in, *login;          /* a row, with the token in it for that login, */
    nodis_node *no_token;                 /* or nothing */
    nodis_node *account, *user;           /* a row, for a login with a password */
    lab_secret token, password;
    nodis_node *outcome, *test, *remove, *save;
    nodis_node *repair;     /* in the place of the form, when a line of the file must be corrected first: */
    nodis_node *line_title, *why, *line_outcome, *take_out, *save_line;
    lab_secret line;        /* (it may have a token in it) */
    lab_fault fault;        /* the line; its number is 0 when the form shows */
    lab_profile_values was; /* the form as it was filled; its name "": a new profile */
    int was_with_password;  /* the login that was chosen then */
    char *wanted;           /* the profile to show next, if the user agrees, whole; "" or NULL: a new one */
    int is_saving;          /* the file is written: a busy disk may take seconds */
    int goes_on;            /* then `wanted` is to show */
    lab_profile_values saved; /* what is written into it */
    void (*agreed)(struct lab_settings *s); /* what the open question is about; NULL: none is open */
    lab_settings_fn then;   /* told when the save that lab_settings_save began is over; NULL: none */
    void *then_user;
} lab_settings;

/* Build it in its page, under the title. */
void lab_settings_build(lab_settings *s, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_settings_free(lab_settings *s);
/* The page is about to show: the form gets the profile in use, unless something in it is not saved. */
void lab_settings_open(lab_settings *s);
/* The page shows, for what is wrong in the profile in use: go to it, and to what is to correct, if that is known. */
void lab_settings_correct(lab_settings *s, const lab_status *status);
/* the least width in which everything in the page shows */
double lab_settings_min_width(const nodis_theme *t);
/* Begin a new profile; what is not saved in the form is asked about first. */
void lab_settings_add(lab_settings *s);
/* Something in the form is not saved. */
int lab_settings_is_changed(lab_settings *s);
/* Save what is in the form, as its Save button does; then fn(NULL, or why it could not be, user). */
void lab_settings_save(lab_settings *s, lab_settings_fn fn, void *user);
/* Forget what is not saved: the form shows the profile as it is in the file. */
void lab_settings_discard(lab_settings *s);
/* Show which profiles there are; the form stays as it is. */
void lab_settings_show(lab_settings *s, const lab_status *status);

#endif /* LAB_SETTINGS_H */
