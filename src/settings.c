/* settings.c — the Settings page: at the left the profiles, at the right a form in two columns for the one chosen. The
 * form is filled when a profile is chosen or saved, never by a status: what the user types stays. When a line of the
 * file keeps the profile from being used, that line shows in place of the form, to be corrected or taken out. */
#include "settings.h"

#include "app.h"
#include "card.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define LIST_WIDTH 260
#define FORM_MIN_WIDTH 420
#define FIELD_MIN_WIDTH 180
#define SHOW_WIDTH 80
#define OUTCOME_HEIGHT 20 /* a line: the buttons under it stay where they are when it comes and goes */
#define SERVER "remote" /* the modes, */
#define LOCAL "local"
#define WITH_TOKEN "token" /* and the logins, in their dropdowns */
#define WITH_PASSWORD "password"

static const char *text_of(const nodis_node *n, const char *key) {
    const char *s = "";
    nodis_node_get_string(n, key, &s);
    return s;
}

static int is_server(const lab_settings *s) { return !strcmp(text_of(s->mode, "value"), SERVER); }
static int with_password(const lab_settings *s) { return !strcmp(text_of(s->login, "value"), WITH_PASSWORD); }

static void say(lab_settings *s, const char *text, nodis_color color) {
    nodis_node *n = s->fault.line ? s->line_outcome : s->outcome;
    lab_str(n, "text", text);
    lab_color(n, "color", color);
}

/* --------------------------------------------------- the form's values */

/* n is in parent, after what is there, or nowhere. (What stays is not touched: it may have the focus.) */
static void place(nodis_node *parent, nodis_node *n, int shown) {
    if (!shown) lab_detach(n);
    else if (!nodis_node_parent(n)) lab_attach(parent, n);
}

/* Show the fields that the mode and the login need. */
static void arrange(lab_settings *s) {
    int server = is_server(s);
    place(s->fields, s->server, server);
    place(s->fields, s->sign_in, server);
    place(s->fields, s->account, server && with_password(s));
    place(s->sign_in, s->token.field, !with_password(s));
    place(s->sign_in, s->no_token, with_password(s));
}

static void hide(lab_secret *x, int hidden) {
    lab_check(nodis_node_set_bool(x->input, "password", hidden));
    lab_str(x->show, "text", hidden ? "Show" : "Hide");
}

/* 0 = ok; -1 = the text is too long, and that is said */
static int take(lab_settings *s, const nodis_node *input, const char *what, char *out, size_t n) {
    char text[80];
    if (snprintf(out, n, "%s", text_of(input, "value")) < (int)n) return 0;
    snprintf(text, sizeof text, "the %s is longer than %d characters", what, (int)n - 1);
    say(s, text, nodis_window_theme(s->app->win)->danger_text);
    return -1;
}

/* What the form says; the login that is not chosen is empty. 0 = ok; -1 = why not is said. */
static int read_form(lab_settings *s, lab_profile_values *v) {
    memset(v, 0, sizeof *v);
    v->has_source = s->was.has_source;
    v->local = !is_server(s);
    if (take(s, s->name, "name", v->name, sizeof v->name) || take(s, s->host, "host", v->host, sizeof v->host) ||
        take(s, s->port, "port", v->port, sizeof v->port))
        return -1;
    if (!with_password(s)) return take(s, s->token.input, "token", v->token, sizeof v->token);
    if (take(s, s->user, "user", v->user, sizeof v->user)) return -1;
    return take(s, s->password.input, "password", v->password, sizeof v->password);
}

static void fill(lab_settings *s, const lab_profile_values *v) {
    lab_backend_cancel_test(s->app->backend);
    lab_enable(s->test, 1);
    lab_str(s->title, "text", v->name[0] ? v->name : "New profile");
    lab_str(s->name, "value", v->name);
    lab_str(s->mode, "value", v->local ? LOCAL : SERVER);
    lab_str(s->host, "value", v->host);
    lab_str(s->port, "value", v->port);
    lab_str(s->login, "value", v->user[0] && !v->token[0] ? WITH_PASSWORD : WITH_TOKEN);
    lab_str(s->user, "value", v->user);
    hide(&s->token, 1);
    hide(&s->password, 1);
    lab_str(s->token.input, "value", v->token);
    lab_str(s->password.input, "value", v->password);
    lab_str(s->password.input, "placeholder", v->has_source ? "From where the profile says" : "Asked when connecting");
    arrange(s);
    say(s, "", nodis_window_theme(s->app->win)->text_muted);
    lab_enable(s->remove, v->name[0] && strcmp(v->name, LAB_LOCAL_PROFILE));
    s->was.has_source = v->has_source;
    read_form(s, &s->was); /* (what the form cannot show is no change) */
    s->was_with_password = with_password(s);
}

/* something in the form is not saved */
static int is_changed(lab_settings *s) {
    lab_profile_values now;
    if (s->fault.line) return strcmp(text_of(s->line.input, "value"), s->fault.text) != 0;
    if (!text_of(s->mode, "value")[0]) return 0; /* it was never filled */
    return read_form(s, &now) || memcmp(&now, &s->was, sizeof now) || with_password(s) != s->was_with_password;
}

/* Show the faulty line of a profile ("": of the file) in place of the form. */
static void show_line(lab_settings *s, const char *name) {
    lab_backend_cancel_test(s->app->backend);
    memset(&s->was, 0, sizeof s->was);
    snprintf(s->was.name, sizeof s->was.name, "%s", name);
    lab_str(s->line_title, "text", *name ? name : "Your settings");
    lab_str(s->why, "text", s->fault.why);
    hide(&s->line, 1);
    lab_str(s->line.input, "value", s->fault.text);
    say(s, "", nodis_window_theme(s->app->win)->text_muted);
}

/* Show a profile, as it is in the file now. */
static void load(lab_settings *s, const char *name) {
    lab_profile_values v;
    char err[1200] = "";
    int wrong = lab_profile_fault(name, &s->fault), failed = 0;
    place(s->columns, s->form, !s->fault.line);
    place(s->columns, s->repair, s->fault.line);
    if (s->fault.line) {
        show_line(s, name);
    } else {
        failed = lab_profile_read(name, &v, err, sizeof err);
        if (!*name) v.local = 0; /* (a new one is for a server) */
        fill(s, &v);
    }
    if (failed || (wrong && !s->fault.line))
        say(s, failed ? err : s->fault.why, nodis_window_theme(s->app->win)->danger_text);
    if (s->app->status) lab_settings_show(s, s->app->status);
}

/* ---------------------------------------------------------- the questions */

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_settings *s = user;
    void (*agreed)(lab_settings *) = s->agreed;
    (void)win;
    s->agreed = NULL;
    if (result == NODIS_DIALOG_RESULT_OK) agreed(s);
}

/* Call agreed(s) if the user clicks the button `yes`. */
static void ask(lab_settings *s, const char *title, const char *text, const char *yes, unsigned flags,
                void (*agreed)(lab_settings *)) {
    s->agreed = agreed;
    lab_check(nodis_window_confirm(s->app->win, title, text, yes, NULL, flags, on_answer, s));
}

static void load_wanted(lab_settings *s) {
    load(s, s->wanted);
    if (!s->wanted[0]) lab_focus(s->name); /* (a new one: its name comes first) */
}

/* Show another profile, or a new one (""), in the form. */
static void go_to(lab_settings *s, const char *name) {
    snprintf(s->wanted, sizeof s->wanted, "%s", name);
    s->goes_on = s->is_saving;
    if (s->is_saving) return; /* (it goes there when that is over) */
    if (is_changed(s)) ask(s, "Discard changes?", "The changes in the form are not saved.", "Discard", 0, load_wanted);
    else load_wanted(s);
}

/* The file is about to be written. Until that is over the page goes on, but nothing else is written. */
static void begin_saving(lab_settings *s, const char *what) {
    s->is_saving = 1;
    say(s, what, nodis_window_theme(s->app->win)->text_muted);
}

/* It is over; 1 = it went well, else why not is said. */
static int end_saving(lab_settings *s, const char *error) {
    s->is_saving = 0;
    if (error) say(s, error, nodis_window_theme(s->app->win)->danger_text);
    return !error;
}

/* what the user wanted to see meanwhile */
static void go_on(lab_settings *s) {
    char name[sizeof s->wanted];
    snprintf(name, sizeof name, "%s", s->wanted);
    if (s->goes_on) go_to(s, name);
}

static void on_deleted(const char *error, void *user) {
    lab_settings *s = user;
    char name[64], text[100];
    snprintf(text, sizeof text, "%s is deleted", s->was.name);
    if (end_saving(s, error)) {
        lab_config_default(name, sizeof name);
        load(s, name);
        say(s, text, nodis_window_theme(s->app->win)->success_text);
    }
    go_on(s);
}

static void delete_profile(lab_settings *s) {
    begin_saving(s, "Deleting…");
    lab_backend_delete_profile(s->app->backend, s->was.name, on_deleted, s);
}

/* -------------------------------------------------------- what is clicked */

static void on_profile(nodis_event *ev, void *user) {
    go_to(user, text_of(nodis_node_first_child(ev->current), "text"));
}

static void on_add(nodis_event *ev, void *user) {
    (void)ev;
    go_to(user, "");
}

static void on_delete(nodis_event *ev, void *user) {
    lab_settings *s = user;
    char text[200];
    (void)ev;
    if (s->is_saving) return;
    snprintf(text, sizeof text, "%s will be removed from client.conf. This cannot be undone.", s->was.name);
    ask(s, "Delete this profile?", text, "Delete", NODIS_CONFIRM_DANGER, delete_profile);
}

/* what was found is about other values */
static void on_change(nodis_event *ev, void *user) {
    lab_settings *s = user;
    (void)ev;
    lab_backend_cancel_test(s->app->backend);
    lab_enable(s->test, 1);
    say(s, "", nodis_window_theme(s->app->win)->text_muted);
    arrange(s);
}

static void on_show(nodis_event *ev, void *user) {
    lab_secret *x = user;
    int hidden = 0;
    (void)ev;
    nodis_node_get_bool(x->input, "password", &hidden);
    hide(x, !hidden);
}

static void on_tested(int works, const char *text, void *user) {
    lab_settings *s = user;
    const nodis_theme *t = nodis_window_theme(s->app->win);
    lab_enable(s->test, 1);
    say(s, text, works ? t->success_text : t->danger_text);
}

static void on_test(nodis_event *ev, void *user) {
    lab_settings *s = user;
    lab_profile_values now;
    (void)ev;
    if (read_form(s, &now)) return;
    say(s, "Connecting…", nodis_window_theme(s->app->win)->text_muted);
    lab_enable(s->test, 0);
    lab_backend_test_profile(s->app->backend, &s->was, &now, on_tested, s);
}

/* what lab_settings_save asked for is over */
static void tell(lab_settings *s, const char *error) {
    lab_settings_fn fn = s->then;
    s->then = NULL;
    if (fn) fn(error, s->then_user);
}

static void on_saved(const char *error, void *user) {
    lab_settings *s = user;
    if (end_saving(s, error)) {
        memcpy(&s->was, &s->saved, sizeof s->was); /* (is_changed compares all of it) */
        if (is_changed(s)) { /* (typed meanwhile: it stays, and is not saved) */
            lab_str(s->title, "text", s->was.name);
            lab_settings_show(s, s->app->status);
        } else {
            load(s, s->saved.name);
        }
        say(s, "Saved", nodis_window_theme(s->app->win)->success_text);
    }
    tell(s, error);
    go_on(s);
}

/* 0 = it is being saved; -1 = not: why is said (or it is saved already) */
static int save_form(lab_settings *s) {
    if (s->is_saving || read_form(s, &s->saved)) return -1;
    s->was_with_password = with_password(s);
    begin_saving(s, "Saving…");
    lab_backend_save_profile(s->app->backend, &s->was, &s->saved, on_saved, s);
    return 0;
}

static void on_save(nodis_event *ev, void *user) {
    (void)ev;
    save_form(user);
}

static void on_corrected(const char *error, void *user) {
    lab_settings *s = user;
    char name[64];
    snprintf(name, sizeof name, "%s", s->was.name);
    if (end_saving(s, error)) {
        if (!*name) lab_config_default(name, sizeof name); /* (it was the whole file that could not be read) */
        load(s, name);
        if (!s->fault.why[0]) say(s, "Saved", nodis_window_theme(s->app->win)->success_text);
    }
    tell(s, error ? error : s->fault.line ? s->fault.why : NULL); /* (another line may be faulty now) */
    go_on(s);
}

/* Put a text in the place of the faulty line, or take it out (""), and go on with what is there then. */
static void correct_line(lab_settings *s, const char *line) {
    if (s->is_saving) return;
    begin_saving(s, "Saving…");
    lab_backend_correct_profile(s->app->backend, s->was.name, &s->fault, line, on_corrected, s);
}

static void on_save_line(nodis_event *ev, void *user) {
    lab_settings *s = user;
    char line[sizeof s->fault.text];
    (void)ev;
    if (!take(s, s->line.input, "line", line, sizeof line)) correct_line(s, line);
}

static void on_take_out(nodis_event *ev, void *user) {
    (void)ev;
    correct_line(user, "");
}

/* --------------------------------------------------------------- building */

/* a small name over a control, in one of the two columns */
static nodis_node *field(nodis_node *row, const char *name, const nodis_theme *t) {
    nodis_node *n = lab_node(row, "field");
    lab_num(n, "grow", 1);
    lab_num(n, "min_width", FIELD_MIN_WIDTH);
    lab_num(n, "gap", t->spacing[1]);
    lab_muted(n, name, t);
    return n;
}

/* a row of the form; the columns are as wide in each */
static nodis_node *row(nodis_node *form, const nodis_theme *t) {
    nodis_node *n = lab_node(form, "row");
    lab_str(n, "direction", "row");
    lab_num(n, "gap", t->spacing[4]);
    return n;
}

static nodis_node *input(lab_settings *s, nodis_node *parent, nodis_handler_fn on_enter) {
    nodis_node *n = lab_node(parent, "input");
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, s));
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_SUBMIT, on_enter, s));
    return n;
}

static void build_secret(lab_settings *s, lab_secret *x, nodis_node *parent, const char *name,
                         nodis_handler_fn on_enter, const nodis_theme *t) {
    nodis_node *n;
    x->field = field(parent, name, t);
    n = lab_row(x->field, "secret");
    lab_num(n, "gap", t->spacing[1]);
    x->input = input(s, n, on_enter);
    lab_num(x->input, "grow", 1);
    x->show = lab_quiet_button(n, "Show");
    lab_num(x->show, "width", SHOW_WIDTH);
    lab_on_click(x->show, on_show, x);
}

/* a dropdown with two options */
static nodis_node *choice(lab_settings *s, nodis_node *parent, const char *const values[2],
                          const char *const texts[2]) {
    nodis_node *n = lab_node(parent, "dropdown");
    int i;
    for (i = 0; i < 2; i++) {
        nodis_node *option = lab_node(n, "option");
        lab_str(option, "value", values[i]);
        lab_str(option, "text", texts[i]);
    }
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, s));
    return n;
}

static void build_fields(lab_settings *s, nodis_node *form, const nodis_theme *t) {
    static const char *const modes[] = {SERVER, LOCAL}, *const mode_texts[] = {"Server", "This computer"};
    static const char *const logins[] = {WITH_TOKEN, WITH_PASSWORD},
                             *const login_texts[] = {"Token", "User and password"};
    nodis_node *first;
    s->fields = lab_node(form, "fields");
    lab_num(s->fields, "gap", t->spacing[3]);
    first = row(s->fields, t);
    s->name = input(s, field(first, "Name", t), on_save);
    s->mode = choice(s, field(first, "Mode", t), modes, mode_texts);
    s->server = row(s->fields, t);
    s->host = input(s, field(s->server, "Host", t), on_save);
    s->port = input(s, field(s->server, "Port", t), on_save);
    s->sign_in = row(s->fields, t);
    s->login = choice(s, field(s->sign_in, "Sign in with", t), logins, login_texts);
    build_secret(s, &s->token, s->sign_in, "Token", on_save, t);
    s->no_token = field(s->sign_in, "", t);
    s->account = row(s->fields, t);
    s->user = input(s, field(s->account, "User", t), on_save);
    build_secret(s, &s->password, s->account, "Password", on_save, t);
}

/* a panel beside the profiles, not in the tree yet */
static nodis_node *build_panel(nodis_node **title, const nodis_theme *t) {
    nodis_node *n = NULL;
    lab_check(nodis_node_create(&n, "panel"));
    lab_num(n, "grow", 1);
    lab_num(n, "min_width", FORM_MIN_WIDTH);
    lab_num(n, "gap", t->spacing[4]);
    *title = lab_wrap(lab_heading(n, "", t->font_large));
    return n;
}

static nodis_node *build_outcome(nodis_node *panel, const nodis_theme *t) {
    nodis_node *n = lab_paragraph(panel, "", t->text_muted);
    lab_num(n, "min_height", OUTCOME_HEIGHT);
    return n;
}

static void build_form(lab_settings *s, const nodis_theme *t) {
    nodis_node *buttons;
    s->form = build_panel(&s->title, t);
    build_fields(s, s->form, t);
    s->outcome = build_outcome(s->form, t);
    buttons = lab_row(s->form, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    s->test = lab_quiet_button(buttons, "Test connection");
    lab_on_click(s->test, on_test, s);
    lab_spacer(buttons);
    s->remove = lab_danger_button(buttons, "Delete");
    lab_on_click(s->remove, on_delete, s);
    s->save = lab_node(buttons, "button");
    lab_str(s->save, "text", "Save");
    lab_on_click(s->save, on_save, s);
}

static void build_repair(lab_settings *s, const nodis_theme *t) {
    nodis_node *buttons;
    s->repair = build_panel(&s->line_title, t);
    s->why = lab_paragraph(s->repair, "", t->text);
    build_secret(s, &s->line, s->repair, "The line, to correct or to take out", on_save_line, t);
    s->line_outcome = build_outcome(s->repair, t);
    buttons = lab_row(s->repair, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_spacer(buttons);
    s->take_out = lab_danger_button(buttons, "Take it out");
    lab_on_click(s->take_out, on_take_out, s);
    s->save_line = lab_node(buttons, "button");
    lab_str(s->save_line, "text", "Save");
    lab_on_click(s->save_line, on_save_line, s);
}

double lab_settings_min_width(const nodis_theme *t) { return FORM_MIN_WIDTH + 2 * (double)t->spacing[5]; }

void lab_settings_build(lab_settings *s, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    nodis_node *scroll = lab_node(page, "scroll"), *columns, *panel;
    s->app = app;
    lab_num(scroll, "grow", 1);
    s->columns = columns = lab_page_content(scroll, t);
    lab_str(columns, "direction", "row");
    lab_str(columns, "align", "start");
    lab_check(nodis_node_set_bool(columns, "flex_wrap", 1));
    lab_num(columns, "gap", t->spacing[4]);

    panel = lab_node(columns, "panel");
    lab_num(panel, "width", LIST_WIDTH);
    lab_num(panel, "gap", t->spacing[3]);
    lab_heading(panel, "Profiles", t->font_normal);
    s->list = lab_node(panel, "profiles");
    lab_num(s->list, "gap", t->spacing[1]);
    s->add = lab_quiet_button(panel, "Add profile");
    lab_on_click(s->add, on_add, s);

    build_form(s, t);
    build_repair(s, t);
    lab_attach(columns, s->form);
}

void lab_settings_free(lab_settings *s) {
    nodis_node_free(s->token.field);
    nodis_node_free(s->no_token);
    nodis_node_free(s->server);
    nodis_node_free(s->sign_in);
    nodis_node_free(s->account);
    nodis_node_free(s->form);
    nodis_node_free(s->repair);
}

/* --------------------------------------------------------------- the page */

void lab_settings_open(lab_settings *s) {
    if (!s->is_saving && !is_changed(s)) load(s, s->app->status ? s->app->status->profile : "");
}

/* the profile in use, or the default one when it is not in the file */
static void profile_to_correct(const lab_status *status, char *out, size_t n) {
    size_t i;
    snprintf(out, n, "%s", status->profile);
    for (i = 0; i < status->profile_count && strcmp(status->profiles[i].name, out); i++) {
    }
    if (status->profile_count && i == status->profile_count) lab_config_default(out, n);
}

void lab_settings_correct(lab_settings *s, const lab_status *status) {
    lab_fault fault;
    char name[64];
    profile_to_correct(status, name, sizeof name);
    /* what the user types in its form already may be the correction */
    if (!is_changed(s) || strcmp(s->was.name, name) || lab_profile_fault(name, &fault)) go_to(s, name);
    if (s->agreed) return; /* (asked about other changes first) */
    if (s->fault.line) lab_focus(s->line.input);
    else if (status->failure == LAB_FAILURE_SAVED_PASSWORD && with_password(s)) lab_focus(s->password.input);
}

void lab_settings_add(lab_settings *s) { go_to(s, ""); }

int lab_settings_is_changed(lab_settings *s) { return is_changed(s); }

void lab_settings_save(lab_settings *s, lab_settings_fn fn, void *user) {
    char line[sizeof s->fault.text];
    s->then = fn;
    s->then_user = user;
    if (s->is_saving) return; /* (told when that is over) */
    if (s->fault.line) {
        if (!take(s, s->line.input, "line", line, sizeof line)) correct_line(s, line);
        else tell(s, text_of(s->line_outcome, "text"));
    } else if (save_form(s)) {
        tell(s, text_of(s->outcome, "text"));
    }
}

void lab_settings_discard(lab_settings *s) {
    if (!s->is_saving) load(s, s->was.name);
}

static void add_entry(lab_settings *s, const char *name, const char *where, int chosen) {
    const nodis_theme *t = nodis_window_theme(s->app->win);
    nodis_node *n = lab_node(s->list, "button");
    lab_num(n, "padding", t->spacing[2]);
    lab_num(n, "gap", t->spacing[0]);
    lab_color(n, "background", chosen ? t->surface_alt : t->surface);
    lab_paragraph(n, name, t->text);
    lab_wrap(lab_muted(n, where, t));
    if (*where) lab_on_click(n, on_profile, s);
}

void lab_settings_show(lab_settings *s, const lab_status *status) {
    size_t i;
    lab_clear(s->list);
    for (i = 0; i < status->profile_count; i++) {
        const lab_profile *p = &status->profiles[i];
        char where[320];
        snprintf(where, sizeof where, "%s%s", p->host[0] ? p->host : "server",
                 strcmp(p->name, status->profile) ? "" : " · current");
        add_entry(s, p->name, where, !strcmp(p->name, s->was.name));
    }
    if (!s->was.name[0] && !s->fault.line) add_entry(s, "New profile", "not saved yet", 1);
}
