/* project.c — all about one project: what the server tells of it, in cards, and what the neuromz program can change:
 * `project use`, `project delete`, `grant`, `revoke`, and `settings set`. What the user may not do is not offered; what
 * the server refuses is said. */
#include "project.h"

#include "app.h"
#include "backend/name.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define OUTCOME_HEIGHT 20 /* a line: the cards under it stay where they are when it comes and goes */
#define USER_MIN_WIDTH 120
#define ROLE_WIDTH 110

static const nodis_theme *theme_of(const lab_project_view *v) { return nodis_window_theme(v->app->win); }

static void say(lab_project_view *v, const char *text, nodis_color color) {
    lab_str(v->outcome, "text", text);
    lab_color(v->outcome, "color", color);
}

/* what is known of the open project; NULL: nothing yet, or the server does not show it */
static const lab_details *details_of(const lab_project_view *v) {
    const lab_details *d = v->app->status ? v->app->status->details : NULL;
    return d && !strcmp(d->name, v->name) && !d->error[0] ? d : NULL;
}

/* One change at a time, and none before the project is known. */
static void allow_changes(lab_project_view *v) {
    int allowed = !v->waiting && details_of(v);
    lab_enable(v->use, allowed);
    lab_enable(v->remove, allowed);
    lab_enable(v->give, allowed);
    lab_setform_enable(&v->limits, allowed);
}

/* Ask the server for a change; `what` says so, until fn(error, v). */
static void change(lab_project_view *v, const char *what, const lab_change *c, lab_done_fn fn) {
    v->waiting = 1;
    allow_changes(v);
    say(v, what, theme_of(v)->text_muted);
    lab_backend_change(v->app->backend, c, fn, v);
}

/* The change has ended; error NULL: it went well, and then `what` says so. */
static void end_wait(lab_project_view *v, const char *error, const char *what) {
    v->waiting = 0;
    allow_changes(v);
    say(v, error ? error : what, error ? theme_of(v)->danger : theme_of(v)->success);
}

/* ---------------------------------------------------------- the questions */

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_project_view *v = user;
    void (*agreed)(lab_project_view *) = v->agreed;
    (void)win;
    v->agreed = NULL;
    if (result == NODIS_DIALOG_RESULT_OK && !v->waiting && details_of(v)) agreed(v);
}

/* Call agreed(v) if the user clicks the button `yes`. */
static void ask(lab_project_view *v, const char *title, const char *text, const char *yes,
                void (*agreed)(lab_project_view *)) {
    v->agreed = agreed;
    lab_check(nodis_window_confirm(v->app->win, title, text, yes, NULL, on_answer, v));
}

/* ------------------------------------------------------------ the changes */

static void on_used(const char *error, void *user) {
    lab_project_view *v = user;
    char text[120];
    snprintf(text, sizeof text, "%s is the current project now", v->name);
    end_wait(v, error, text);
}

static void on_use(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0};
    (void)ev;
    c.name = v->name;
    change(v, "Asking the server…", &c, on_used);
}

static void on_deleted(const char *error, void *user) {
    lab_project_view *v = user;
    char text[120];
    snprintf(text, sizeof text, "%s is deleted", v->name);
    end_wait(v, error, text);
    if (!error) lab_projects_close(&v->app->projects, text);
}

/* It has something in it that the server deletes only when that is wanted, too. */
static int holds_something(const lab_details *d) { return d->usage > 0 || d->model_count || d->dataset_count; }

static void delete_project(lab_project_view *v) {
    lab_change c = {LAB_CHANGE_DELETE, NULL, NULL, NULL, 0, 0};
    c.name = v->name;
    c.flag = holds_something(details_of(v));
    change(v, "Deleting…", &c, on_deleted);
}

/* "2 models, 1 dataset, 3 jobs, 1.5 MiB"; "": nothing is in it */
static void list_contents(const lab_details *d, char *out, size_t n) {
    const struct {
        long long count;
        const char *what;
    } all[] = {{(long long)d->model_count, "model"}, {(long long)d->dataset_count, "dataset"}, {d->job_count, "job"}};
    char size[48];
    size_t i, used = 0;
    *out = '\0';
    for (i = 0; i < sizeof all / sizeof all[0]; i++)
        if (all[i].count)
            used += (size_t)snprintf(out + used, n - used, "%s%lld %s%s", used ? ", " : "", all[i].count, all[i].what,
                                     all[i].count == 1 ? "" : "s");
    if (d->usage <= 0) return;
    lab_format_bytes(d->usage, size, sizeof size);
    snprintf(out + used, n - used, "%s%s", used ? ", " : "", size);
}

static void on_delete(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    const lab_details *d = details_of(v);
    char title[120], text[400], contents[200];
    (void)ev;
    if (!d) return;
    list_contents(d, contents, sizeof contents);
    snprintf(title, sizeof title, "Delete the project %s?", v->name);
    snprintf(text, sizeof text, "%s%s. This cannot be undone.",
             contents[0] ? "All that is in it is deleted too: " : "It is empty", contents);
    ask(v, title, text, "Delete", delete_project);
}

static void on_member_set(const char *error, void *user) {
    lab_project_view *v = user;
    if (!error) lab_str(v->user, "value", "");
    end_wait(v, error, "The members are changed");
}

static void on_give(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_GRANT, NULL, "", "", 0, 0};
    char why[200];
    (void)ev;
    if (v->waiting || !details_of(v)) return; /* (Enter) */
    c.name = v->name;
    nodis_node_get_string(v->user, "value", &c.other);
    nodis_node_get_string(v->role, "value", &c.value);
    if (lab_name_problem(c.other, why, sizeof why)) { /* (the names of users have the rule of those of projects) */
        say(v, *c.other ? why : "Type the name of a user first", theme_of(v)->danger);
        return;
    }
    change(v, "Asking the server…", &c, on_member_set);
}

static void revoke(lab_project_view *v) {
    lab_change c = {LAB_CHANGE_REVOKE, NULL, NULL, NULL, 0, 0};
    c.name = v->name;
    c.other = v->member;
    change(v, "Asking the server…", &c, on_member_set);
}

/* the user of a member's row */
static const char *member_of(nodis_node *row) {
    const char *name = "";
    if (row) nodis_node_get_string(nodis_node_first_child(row), "text", &name);
    return name;
}

static void on_revoke(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    char title[200], text[200];
    if (v->waiting) return;
    snprintf(v->member, sizeof v->member, "%s", member_of(nodis_node_parent(ev->current)));
    snprintf(title, sizeof title, "Remove %s from %s?", v->member, v->name);
    snprintf(text, sizeof text, "%s has no role in the project then. Their jobs and models stay.", v->member);
    ask(v, title, text, "Remove", revoke);
}

static void on_limit_set(const char *error, void *user) {
    lab_project_view *v = user;
    end_wait(v, error, "The limit is changed");
    if (!error) lab_setform_reset(&v->limits);
}

static void set_limit(void *user, const char *key, const char *value) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_LIMIT, NULL, NULL, NULL, 0, 0};
    if (!value[0]) {
        say(v, "Type the new value first", theme_of(v)->danger);
        return;
    }
    c.name = v->name;
    c.other = key;
    c.value = value;
    change(v, "Asking the server…", &c, on_limit_set);
}

/* the limits that can be changed: all of them */
static int limit_at(void *user, size_t i, lab_set_choice *out) {
    const lab_details *d = details_of(user);
    char value[80];
    if (!d || i >= d->setting_count) return 0;
    snprintf(out->key, sizeof out->key, "%s", d->settings[i].name);
    snprintf(out->label, sizeof out->label, "%s", lab_format_setting(out->key, "", value, sizeof value));
    snprintf(out->hint, sizeof out->hint, "%s", lab_setting_hint(out->key));
    snprintf(out->value, sizeof out->value, "%s", d->settings[i].value);
    return 1;
}

static void on_back(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    (void)ev;
    lab_projects_close(&v->app->projects, "");
}

/* -------------------------------------------------------------- the cards */

static void fill_about(lab_project_view *v, nodis_node *body, const lab_details *d) {
    const nodis_theme *t = theme_of(v);
    char text[48];
    lab_format_bytes(d->usage, text, sizeof text);
    lab_line(body, "Stored", d->usage < 0 ? "not known" : text, t);
    lab_line(body, "Owner", d->owner[0] ? d->owner : "nobody", t);
    lab_line(body, "Your role", d->role[0] ? d->role : "none", t);
    lab_format_time(d->created, text, sizeof text);
    lab_line(body, "Created", text, t);
}

/* `may` change them: then each but the project's owner has a button */
static int same_members(nodis_node *body, const lab_details *d, int may) {
    nodis_node *row = nodis_node_first_child(body);
    size_t i;
    for (i = 0; i < d->member_count && row; i++, row = nodis_node_next_sibling(row)) {
        const char *role = "";
        nodis_node_get_string(nodis_node_next_sibling(nodis_node_first_child(row)), "text", &role);
        if (strcmp(member_of(row), d->members[i].user) || strcmp(role, d->members[i].role)) return 0;
        if ((nodis_node_child_count(row) == 3) != (may && strcmp(d->members[i].user, d->owner))) return 0;
    }
    return i == d->member_count && !row;
}

/* (they have buttons: so they stay while they are the same) */
static void fill_members(lab_project_view *v, nodis_node *body, const lab_details *d) {
    const nodis_theme *t = theme_of(v);
    int may = lab_may_manage_project(v->app->status, d->role);
    size_t i;
    lab_place(v->cards[LAB_PROJECT_MEMBERS].panel, v->form, NULL, may);
    if (same_members(body, d, may)) return;
    lab_clear(body);
    for (i = 0; i < d->member_count; i++) {
        const lab_member *m = &d->members[i];
        nodis_node *row = lab_row(body, "member"), *button;
        lab_num(row, "gap", t->spacing[2]);
        lab_num(lab_paragraph(row, m->user, t->text), "grow", 1);
        lab_muted(row, m->role, t);
        if (!may || !strcmp(m->user, d->owner)) continue; /* (the owner stays a member) */
        button = lab_quiet_button(row, "Remove", t);
        lab_num(button, "padding", t->spacing[0]);
        lab_num(button, "padding_left", t->spacing[2]);
        lab_num(button, "padding_right", t->spacing[2]);
        lab_on_click(button, on_revoke, v);
    }
}

/* a job: a name and at the right a value, and under them what else there is to say */
static void entry(nodis_node *body, const char *name, const char *value, const char *more, const nodis_theme *t) {
    nodis_node *n = lab_node(body, "entry"), *top = lab_row(n, "line");
    lab_num(top, "gap", t->spacing[2]);
    lab_num(lab_paragraph(top, name, t->text), "grow", 1);
    lab_muted(top, value, t);
    lab_wrap(lab_muted(n, more, t));
}

static int describe_model(void *user, size_t i, lab_row_text *out) {
    lab_describe_stored(&details_of(user)->models[i], out);
    return 1;
}

static int describe_dataset(void *user, size_t i, lab_row_text *out) {
    lab_describe_stored(&details_of(user)->datasets[i], out);
    return 1;
}

static void fill_models(lab_project_view *v, nodis_node *body, const lab_details *d) {
    lab_rows_show(&v->models, d->model_count);
    lab_place(body, v->none[0], NULL, !d->model_count);
}

static void fill_datasets(lab_project_view *v, nodis_node *body, const lab_details *d) {
    lab_rows_show(&v->datasets, d->dataset_count);
    lab_place(body, v->none[1], NULL, !d->dataset_count);
}

static void fill_jobs(lab_project_view *v, nodis_node *body, const lab_details *d) {
    const nodis_theme *t = theme_of(v);
    char text[300];
    size_t i;
    for (i = 0; i < d->shown_jobs; i++) {
        const lab_project_job *j = &d->jobs[i];
        snprintf(text, sizeof text, "%s · %s · %s", j->id, j->type, j->dataset);
        entry(body, j->model, j->state, text, t);
    }
    if (d->job_count > (long long)d->shown_jobs) {
        snprintf(text, sizeof text, "and %lld older", d->job_count - (long long)d->shown_jobs);
        lab_muted(body, text, t);
    }
    if (!d->job_count) lab_muted(body, "No jobs", t);
    snprintf(text, sizeof text, "%lld", d->batch_count);
    if (d->batch_count) lab_line(body, "Batches", text, t);
}

/* each with what sets it, as `settings show --project` */
static void fill_settings(lab_project_view *v, nodis_node *body, const lab_details *d) {
    size_t i;
    for (i = 0; i < d->setting_count; i++) {
        const lab_setting *x = &d->settings[i];
        const char *who = strchr(x->source, ':');
        char value[80], text[200];
        const char *label = lab_format_setting(x->name, x->value, value, sizeof value);
        snprintf(text, sizeof text, "%s · %s", value,
                 !who ? "the server" : !strncmp(x->source, "project:", 8) ? "this project" : who + 1);
        lab_line(body, label, text, theme_of(v));
    }
}

static const struct {
    const char *title;
    void (*fill)(lab_project_view *v, nodis_node *body, const lab_details *d);
    int stays; /* what is in it is not made anew each time */
} cards[LAB_PROJECT_CARD_COUNT] = {
    [LAB_PROJECT_ABOUT] = {"Project", fill_about, 0},    [LAB_PROJECT_MEMBERS] = {"Members", fill_members, 1},
    [LAB_PROJECT_MODELS] = {"Models", fill_models, 1},   [LAB_PROJECT_DATASETS] = {"Datasets", fill_datasets, 1},
    [LAB_PROJECT_JOBS] = {"Jobs", fill_jobs, 0},         [LAB_PROJECT_SETTINGS] = {"Limits", fill_settings, 0},
};

static void show_count(lab_project_view *v, lab_project_card c, long long count) {
    char text[64];
    snprintf(text, sizeof text, count ? "%s (%lld)" : "%s", cards[c].title, count);
    lab_str(v->cards[c].title, "text", text);
}

/* --------------------------------------------------------------- building */

static void build_member_form(lab_project_view *v, const nodis_theme *t) {
    static const char *const roles[] = {"reader", "trainer", "owner"};
    nodis_node *form = v->form = lab_row(v->cards[LAB_PROJECT_MEMBERS].panel, "form");
    size_t i;
    lab_check(nodis_node_set_bool(form, "flex_wrap", 1));
    lab_num(form, "gap", t->spacing[2]);
    v->user = lab_node(form, "input");
    lab_num(v->user, "grow", 1);
    lab_num(v->user, "min_width", USER_MIN_WIDTH);
    lab_num(v->user, "width", USER_MIN_WIDTH);
    lab_str(v->user, "placeholder", "User");
    lab_check(nodis_node_add_handler(v->user, NODIS_EVENT_TYPE_SUBMIT, on_give, v));
    v->role = lab_node(form, "dropdown");
    lab_num(v->role, "width", ROLE_WIDTH);
    for (i = 0; i < sizeof roles / sizeof roles[0]; i++) lab_str(lab_node(v->role, "option"), "text", roles[i]);
    lab_str(v->role, "value", roles[0]);
    v->give = lab_quiet_button(form, "Give role", t);
    lab_on_click(v->give, on_give, v);
}

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t) {
    nodis_node *content, *line;
    int i;
    v->app = app;
    lab_check(nodis_node_create(&v->view, "scroll"));
    lab_num(v->view, "grow", 1);
    content = lab_node(v->view, "content");
    lab_num(content, "padding", t->spacing[5]);
    lab_num(content, "gap", t->spacing[4]);

    v->buttons = lab_row(content, "buttons");
    lab_num(v->buttons, "gap", t->spacing[2]);
    v->back = lab_quiet_button(v->buttons, "All projects", t);
    lab_on_click(v->back, on_back, v);
    lab_spacer(v->buttons);
    v->remove = lab_quiet_button(v->buttons, "Delete", t);
    lab_color(v->remove, "color", t->danger);
    lab_on_click(v->remove, on_delete, v);
    lab_check(nodis_node_create(&v->use, "button"));
    lab_str(v->use, "text", "Use this project");
    lab_on_click(v->use, on_use, v);

    line = lab_row(content, "line"); /* the marks go under a long name */
    lab_check(nodis_node_set_bool(line, "flex_wrap", 1));
    lab_num(line, "gap", t->spacing[2]);
    v->title = lab_wrap(lab_heading(line, "", t->font_title));
    v->marks = lab_row(line, "marks");
    lab_num(v->marks, "gap", t->spacing[2]);
    v->outcome = lab_paragraph(content, "", t->text_muted);
    lab_num(v->outcome, "min_height", OUTCOME_HEIGHT);

    v->rows = lab_cards(content, t);
    for (i = 0; i < LAB_PROJECT_CARD_COUNT; i++) lab_card_build(&v->cards[i], cards[i].title, t);
    lab_rows_build(&v->models, app->win, v->cards[LAB_PROJECT_MODELS].body, describe_model, NULL, v);
    lab_rows_build(&v->datasets, app->win, v->cards[LAB_PROJECT_DATASETS].body, describe_dataset, NULL, v);
    v->none[0] = lab_muted(v->cards[LAB_PROJECT_MODELS].body, "No models", t);
    v->none[1] = lab_muted(v->cards[LAB_PROJECT_DATASETS].body, "No datasets", t);
    build_member_form(v, t);
    lab_setform_build(&v->limits, v->cards[LAB_PROJECT_SETTINGS].panel, 1, limit_at, set_limit, v, t);
}

void lab_project_view_free(lab_project_view *v) {
    int i;
    nodis_node_free(v->use);
    nodis_node_free(v->remove);
    nodis_node_free(v->form);
    nodis_node_free(v->none[0]);
    nodis_node_free(v->none[1]);
    lab_setform_free(&v->limits);
    for (i = 0; i < LAB_PROJECT_CARD_COUNT; i++) nodis_node_free(v->cards[i].panel);
    nodis_node_free(v->view);
}

/* ---------------------------------------------------------------- showing */

static void place_cards(lab_project_view *v, int shown) {
    int i;
    if (shown == (nodis_node_first_child(v->rows) != NULL)) return;
    for (i = 0; i < LAB_PROJECT_CARD_COUNT; i++) {
        if (shown) lab_attach(v->rows, v->cards[i].panel);
        else lab_detach(v->cards[i].panel);
    }
}

static void show_details(lab_project_view *v, const lab_details *d, int current) {
    int i;
    lab_clear(v->marks);
    if (current) lab_mark(v->marks, "current", theme_of(v));
    if (d->is_default) lab_mark(v->marks, "your default", theme_of(v));
    lab_place(v->buttons, v->use, NULL, !current);
    lab_place(v->buttons, v->remove, v->use, lab_may_delete_project(v->app->status, d->role, v->name));
    lab_setform_show(&v->limits, lab_may_change_limits(d->role));
    for (i = 0; i < LAB_PROJECT_CARD_COUNT; i++) {
        if (!cards[i].stays) lab_clear(v->cards[i].body);
        cards[i].fill(v, v->cards[i].body, d);
    }
    show_count(v, LAB_PROJECT_MEMBERS, (long long)d->member_count);
    show_count(v, LAB_PROJECT_MODELS, (long long)d->model_count);
    show_count(v, LAB_PROJECT_DATASETS, (long long)d->dataset_count);
    show_count(v, LAB_PROJECT_JOBS, d->job_count);
}

void lab_project_view_show(lab_project_view *v, const lab_status *s) {
    const lab_details *d = details_of(v);
    int was_known = nodis_node_first_child(v->rows) != NULL;
    lab_rows_hold(&v->models);
    lab_rows_hold(&v->datasets);
    if (s->connection == LAB_CONNECTION_CONNECTING) v->waiting = 0; /* (what was asked before has no answer) */
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0]) return;
    place_cards(v, d != NULL);
    if (d) show_details(v, d, !strcmp(v->name, s->role_project));
    if (d && !was_known) lab_setform_reset(&v->limits); /* (it had another project's) */
    if (d && !was_known && !v->waiting) say(v, "", theme_of(v)->text_muted);
    if (!d && s->details && !strcmp(s->details->name, v->name)) say(v, s->details->error, theme_of(v)->danger);
    allow_changes(v);
}

void lab_project_view_open(lab_project_view *v, const char *name) {
    if (!strcmp(name, v->name)) return;
    snprintf(v->name, sizeof v->name, "%s", name);
    v->waiting = 0;
    lab_str(v->title, "text", name);
    lab_str(v->user, "value", "");
    lab_clear(v->marks);
    lab_detach(v->use);
    lab_detach(v->remove);
    lab_clear(v->cards[LAB_PROJECT_MEMBERS].body);
    lab_rows_clear(&v->models);
    lab_rows_clear(&v->datasets);
    place_cards(v, 0);
    say(v, name[0] ? "Asking the server…" : "", theme_of(v)->text_muted);
    allow_changes(v);
    lab_num(v->view, "offset_y", 0);
}
