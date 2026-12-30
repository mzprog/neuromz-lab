/* serverforms.c — the dialogs about the users of a server: a new one, their password, and their tokens. Passwords and
 * tokens go to the server only as what it needs to check them; a new token is shown once. */
#include "serverforms.h"

#include "app.h"
#include "backend/name.h"
#include "ui.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEAST_PASSWORD 8
#define SECRET_WIDTH 520
#define SECRET_HEIGHT 38

static const lab_status *status_of(const lab_server_forms *x) { return x->changer->app->status; }

/* ---------------------------------------------------------- two passwords */

static void add_passwords(lab_form *f) {
    size_t first = f->count;
    lab_form_input(f, "Password, at least 8 characters", "");
    lab_form_input(f, "The same password again", "");
    lab_check(nodis_node_set_bool(f->fields[first], "password", 1));
    lab_check(nodis_node_set_bool(f->fields[first + 1], "password", 1));
}

/* the fields at `first` and after it; it is a mistake only once something is typed in both */
static int check_passwords(const lab_form *f, size_t first, char **why) {
    const char *password = lab_form_value(f, first), *again = lab_form_value(f, first + 1);
    if (*password && strlen(password) < LEAST_PASSWORD)
        return lab_say(why, "The password needs at least %d characters", LEAST_PASSWORD), -1;
    /* (any length, as the program and the server take it: round 5c refused one past 511 bytes) */
    if (*password && *again && strncmp(password, again, strlen(again)))
        return lab_say(why, "The two passwords are not the same"), -1;
    return !*password || strcmp(password, again) ? -1 : 0;
}

/* ------------------------------------------------------------- a new user */

enum { USER_NAME = 0, USER_PASSWORD, USER_AGAIN, USER_ADMIN, USER_TOKENS_ONLY };

static int check_user(lab_form *f, char **why) {
    int has_none = lab_form_is_checked(f, USER_TOKENS_ONLY), wrong;
    const char *name = lab_form_value(f, USER_NAME);
    lab_enable(f->fields[USER_PASSWORD], !has_none);
    lab_enable(f->fields[USER_AGAIN], !has_none);
    if (*name && lab_name_problem(name, why)) return -1;
    wrong = !has_none && check_passwords(f, USER_PASSWORD, why);
    return wrong || !*name ? -1 : 0;
}

static void on_done(const char *error, void *user) {
    lab_form *f = user;
    const lab_server_forms *x = f->user;
    lab_form_end(f, error);
    if (!error) lab_changer_end(x->changer, NULL, lab_or_none(x->text));
}

void lab_server_forms_free(lab_server_forms *x) {
    free(x->text);
    x->text = NULL;
}

static void create_user(lab_form *f) {
    lab_server_forms *x = f->user;
    lab_change c = {LAB_CHANGE_CREATE_USER, NULL, NULL, NULL, 0, 0, NULL};
    c.name = lab_form_value(f, USER_NAME);
    c.value = lab_form_is_checked(f, USER_TOKENS_ONLY) ? "" : lab_form_value(f, USER_PASSWORD);
    c.flag = lab_form_is_checked(f, USER_ADMIN);
    lab_say(&x->text, "%s is created, with a project of the same name", c.name);
    lab_backend_change(f->app->backend, &c, on_done, f);
}

void lab_new_user_open(lab_server_forms *x, lab_changer *changer) {
    static const lab_form_kind kind = {"New user", "Create", "Creating…", check_user, create_user, NULL};
    lab_form *f = &changer->app->form;
    x->changer = changer;
    lab_form_begin(f, changer->app, &kind, x);
    lab_form_input(f, "Name", "");
    add_passwords(f);
    lab_form_checkbox(f, "Admin: may do everything on the server");
    lab_form_checkbox(f, "No password: signs in with tokens only");
    lab_form_show(f);
}

/* --------------------------------------------------------- a new password */

enum { NEW_PASSWORD = 0, NEW_AGAIN, NEW_SAVED };

static int check_password(lab_form *f, char **why) { return check_passwords(f, NEW_PASSWORD, why); }

/* The server has the new one, whatever became of the file. */
static void on_saved(const char *error, void *user) {
    lab_form *f = user;
    lab_server_forms *x = f->user;
    if (error) lab_say(&x->text, "The password is changed, but not saved: %s", error); /* (whole) */
    on_done(NULL, f);
}

static void on_password(const char *error, void *user) {
    lab_form *f = user;
    const lab_server_forms *x = f->user;
    if (!error && x->is_own && lab_form_is_checked(f, NEW_SAVED))
        lab_backend_save_password(f->app->backend, on_saved, f);
    else on_done(error, f);
}

static void change_password(lab_form *f) {
    lab_server_forms *x = f->user;
    lab_change c = {LAB_CHANGE_PASSWORD, NULL, NULL, NULL, 0, 0, NULL};
    c.name = x->user;
    c.value = lab_form_value(f, NEW_PASSWORD);
    if (!x->is_own) lab_say(&x->text, "The password of %s is changed", x->user);
    else
        lab_say(&x->text, "Your password is changed%s",
                lab_form_is_checked(f, NEW_SAVED) ? ", and saved" : ". Lab knows it until it closes");
    lab_backend_change(f->app->backend, &c, on_password, f);
}

void lab_new_password_open(lab_server_forms *x, lab_changer *changer, const char *user) {
    static const lab_form_kind kind = {"New password", "Change", "Changing…", check_password, change_password, NULL};
    lab_form *f = &changer->app->form;
    char *text = NULL; /* (whole: a user's name and a host did not fit in round 5c's 500 bytes) */
    x->changer = changer;
    snprintf(x->user, sizeof x->user, "%s", user);
    x->is_own = !strcmp(user, status_of(x)->user) && !strcmp(status_of(x)->signed_in, "password");
    lab_form_begin(f, changer->app, &kind, x);
    lab_say(&text, "The password that %s signs in with on %s. The tokens stay as they are.", user, status_of(x)->host);
    lab_form_say(f, text ? text : "");
    free(text);
    add_passwords(f);
    if (x->is_own) {
        lab_form_checkbox(f, "Save password");
        lab_str(f->fields[NEW_SAVED], "tooltip", "In client.conf, as readable text");
    }
    lab_form_show(f);
}

/* ------------------------------------------------------------ a new token */

enum { TOKEN_NAME = 0, TOKEN_SCOPE, TOKEN_HOURS, TOKEN_USER };

/* 0: it never expires; -1: it is no whole number from 1 on (any number of them: the server says what it takes; round
 * 5c took at most 876000, which a server before NeuroMZ 2.3 still says) */
static int64_t read_hours(const char *text) {
    char *end;
    long long hours;
    if (!*text) return 0;
    errno = 0;
    hours = strtoll(text, &end, 10); /* (64 bits: a long is 32 on Windows) */
    return *end || hours < 1 || errno == ERANGE ? -1 : (int64_t)hours;
}

static int check_token(lab_form *f, char **why) {
    const lab_server_forms *x = f->user;
    const char *name = lab_form_value(f, TOKEN_NAME), *user;
    if (*name && lab_name_problem(name, why)) return -1;
    if (read_hours(lab_form_value(f, TOKEN_HOURS)) < 0)
        return lab_say(why, "It expires after a whole number of hours, 1 or more, or never"), -1;
    user = status_of(x)->is_admin ? lab_form_value(f, TOKEN_USER) : "";
    return !*name || (*user && lab_name_problem(user, why)) ? -1 : 0;
}

static void close_secret(lab_server_forms *x) {
    nodis_node *dialog = x->secret;
    x->secret = NULL;
    memset(x->token, 0, sizeof x->token);
    lab_check(nodis_window_close_modal(x->changer->app->win, dialog));
}

static void on_close(nodis_event *ev, void *user) {
    (void)ev;
    close_secret(user);
}

/* Escape. (A press beside it does nothing: it is not shown again.) */
static void on_closed(nodis_event *ev, void *user) {
    lab_server_forms *x = user;
    (void)ev;
    x->secret = NULL;
    memset(x->token, 0, sizeof x->token);
}

/* (what came of it is said beside the button, which keeps its text) */
static void on_copy(nodis_event *ev, void *user) {
    lab_server_forms *x = user;
    const nodis_theme *t = nodis_window_theme(x->changer->app->win);
    int is_copied = SDL_SetClipboardText(x->token);
    (void)ev;
    lab_str(x->copied, "text", is_copied ? "The token is copied" : LAB_NO_CLIPBOARD);
    lab_color(x->copied, "color", is_copied ? t->success_text : t->danger_text);
}

static void show_secret(lab_server_forms *x, const char *name) {
    const nodis_theme *t = nodis_window_theme(x->changer->app->win);
    nodis_node *buttons, *text, *copy, *close;
    char title[100 + LAB_NAME_SIZE], about[300 + LAB_NAME_SIZE];
    snprintf(title, sizeof title, "The token %s", name);
    snprintf(about, sizeof about,
             "It is shown only now: the server does not keep it. Who has it signs in as %s. Put it in a profile, or "
             "keep it in a safe place.", x->user);
    x->secret = lab_dialog(title, SECRET_WIDTH, t);
    lab_check(nodis_node_add_handler(x->secret, NODIS_EVENT_TYPE_CLOSE, on_closed, x));
    lab_paragraph(x->secret, about, t->text_muted);
    text = lab_node(x->secret, "textview");
    lab_num(text, "height", SECRET_HEIGHT);
    lab_check(nodis_textview_set_text(text, x->token));
    buttons = lab_row(x->secret, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    x->copied = lab_wrap(lab_muted(buttons, "", t));
    lab_num(x->copied, "grow", 1);
    close = lab_quiet_button(buttons, "Close");
    lab_on_click(close, on_close, x);
    copy = lab_node(buttons, "button");
    lab_str(copy, "text", "Copy");
    lab_on_click(copy, on_copy, x);
    lab_check(nodis_window_open_modal(x->changer->app->win, x->secret));
    lab_focus(copy);
}

static void on_token(const char *error, void *user) {
    lab_form *f = user;
    lab_server_forms *x = f->user;
    char name[LAB_NAME_SIZE];
    snprintf(name, sizeof name, "%s", lab_form_value(f, TOKEN_NAME));
    snprintf(x->token, sizeof x->token, "%s", status_of(x)->secret);
    on_done(error, f);
    if (!error) show_secret(x, name);
}

static void create_token(lab_form *f) {
    lab_server_forms *x = f->user;
    lab_change c = {LAB_CHANGE_CREATE_TOKEN, NULL, NULL, NULL, 0, 0, NULL};
    const char *user = status_of(x)->is_admin ? lab_form_value(f, TOKEN_USER) : "";
    snprintf(x->user, sizeof x->user, "%s", *user ? user : status_of(x)->user);
    c.name = lab_form_value(f, TOKEN_NAME);
    c.other = x->user;
    c.value = lab_form_value(f, TOKEN_SCOPE);
    c.number = read_hours(lab_form_value(f, TOKEN_HOURS));
    lab_say(&x->text, "The token %s is created", c.name);
    lab_backend_change(f->app->backend, &c, on_token, f);
}

void lab_new_token_open(lab_server_forms *x, lab_changer *changer) {
    static const lab_form_kind kind = {"New token", "Create", "Creating…", check_token, create_token, NULL};
    static const char *const scopes[] = {"train", "read", "admin", NULL}, *const fewer[] = {"train", "read", NULL},
                      *const least[] = {"read", NULL};
    lab_form *f = &changer->app->form;
    const lab_status *s = changer->app->status;
    x->changer = changer;
    lab_form_begin(f, changer->app, &kind, x);
    lab_form_say(f, "A program signs in with it, instead of a user name and a password. What it may do: read, train, "
                    "or all that an admin may.");
    lab_form_input(f, "Name", "");
    lab_form_choice(f, !s->may_train ? least : s->is_admin ? scopes : fewer);
    lab_form_input(f, "Expires after so many hours (never)", "");
    if (s->is_admin) lab_form_input(f, "Of the user (yourself)", "");
    lab_form_show(f);
}
