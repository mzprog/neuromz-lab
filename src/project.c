/* project.c — all about one project. At the top what it is and what can be done with it, under that its members, then
 * what is in it (items.c), and at the end its limits. The bar with the way back stays in view while the rest scrolls:
 * it says what became of a change, wherever that was asked for.
 *
 * The changes are those of the neuromz program: `project use`, `project delete`, `grant`, `revoke`, and `settings
 * set`. What the user may not do is not offered; what the server refuses is said. */
#include "project.h"

#include "app.h"
#include "backend/name.h"
#include "backend/rights.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define TITLE_MIN_WIDTH 280
#define FEW_MEMBERS 8 /* that show at first */
#define MEMBERS_FORM_WIDTH 420
#define LIMITS_WIDTH 560
#define USER_MIN_WIDTH 120
#define ROLE_WIDTH 110

static const nodis_theme *theme_of(const lab_project_view *v) { return nodis_window_theme(v->app->win); }

static void say(lab_project_view *v, const char *text, nodis_color color) {
    lab_str(v->outcome, "text", text);
    lab_color(v->outcome, "color", color);
}

const lab_details *lab_project_view_known(const lab_project_view *v) {
    const lab_details *d = v->app->status ? v->app->status->details : NULL;
    return d && !strcmp(d->name, v->name) && !d->error[0] ? d : NULL;
}

/* One change at a time, and none before the project is known. */
static void allow_changes(lab_project_view *v) {
    int allowed = !v->waiting && lab_project_view_known(v);
    lab_enable(v->use, allowed);
    lab_enable(v->use_default, allowed);
    lab_enable(v->remove, allowed);
    lab_enable(v->give, allowed);
    lab_setform_enable(&v->limits, allowed);
    lab_items_enable(&v->items, allowed);
}

void lab_project_view_change(lab_project_view *v, const char *what, const lab_change *all, size_t count,
                             lab_done_fn fn, void *user) {
    v->waiting = 1;
    snprintf(v->changed, sizeof v->changed, "%s", v->name);
    allow_changes(v);
    say(v, what, theme_of(v)->text_muted);
    lab_backend_change_all(v->app->backend, all, count, fn, user);
}

static void change(lab_project_view *v, const char *what, const lab_change *c, lab_done_fn fn) {
    lab_project_view_change(v, what, c, 1, fn, v);
}

int lab_project_view_end(lab_project_view *v, const char *error, const char *what) {
    int is_open = !v->waiting || !strcmp(v->changed, v->name);
    v->waiting = 0;
    allow_changes(v);
    if (is_open) say(v, error ? error : what, error ? theme_of(v)->danger : theme_of(v)->success);
    else if (lab_project_view_known(v)) say(v, "", theme_of(v)->text_muted);
    return is_open;
}

/* ---------------------------------------------------------- the questions */

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_project_view *v = user;
    void (*agreed)(lab_project_view *) = v->agreed;
    (void)win;
    v->agreed = NULL;
    if (result == NODIS_DIALOG_RESULT_OK && !v->waiting && lab_project_view_known(v)) agreed(v);
}

void lab_project_view_ask(lab_project_view *v, const char *title, const char *text, const char *yes, const char *no,
                          void (*agreed)(lab_project_view *)) {
    v->agreed = agreed;
    lab_check(nodis_window_confirm(v->app->win, title, text, yes, no, on_answer, v));
}

/* ------------------------------------------------------------ the changes */

static void on_used(const char *error, void *user) {
    lab_project_view *v = user;
    char text[120];
    snprintf(text, sizeof text, "%s is the current project now", v->changed);
    lab_project_view_end(v, error, text);
}

static void on_use(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL};
    (void)ev;
    c.name = v->name;
    change(v, "Asking the server…", &c, on_used);
}

static void on_default_used(const char *error, void *user) {
    lab_project_view_end(user, error, "Your default project is the current one now");
}

static void on_use_default(nodis_event *ev, void *user) {
    static const lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL}; /* (the name "") */
    (void)ev;
    change(user, "Asking the server…", &c, on_default_used);
}

static void on_deleted(const char *error, void *user) {
    lab_project_view *v = user;
    char text[120];
    snprintf(text, sizeof text, "%s is deleted", v->changed);
    if (lab_project_view_end(v, error, text) && !error) lab_projects_close(&v->app->projects, text);
}

/* It has something in it that the server deletes only when that is wanted, too. */
static int holds_something(const lab_details *d) { return d->usage > 0 || d->model_count || d->dataset_count; }

static void delete_project(lab_project_view *v) {
    lab_change c = {LAB_CHANGE_DELETE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    c.flag = holds_something(lab_project_view_known(v));
    change(v, "Deleting…", &c, on_deleted);
}

/* "2 models, 1 dataset, 3 jobs, 1.5 MiB"; "": nothing is in it */
static void list_contents(const lab_details *d, char *out, size_t n) {
    const struct {
        long long count;
        const char *what;
    } all[] = {{(long long)d->model_count, "model"},
               {(long long)d->dataset_count, "dataset"},
               {(long long)d->job_count, "job"}};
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
    const lab_details *d = lab_project_view_known(v);
    char title[120], text[400], contents[200];
    (void)ev;
    if (!d) return;
    list_contents(d, contents, sizeof contents);
    snprintf(title, sizeof title, "Delete the project %s?", v->name);
    snprintf(text, sizeof text, "%s%s. This cannot be undone.",
             contents[0] ? "All that is in it is deleted too: " : "It is empty", contents);
    lab_project_view_ask(v, title, text, "Delete", NULL, delete_project);
}

static void on_member_set(const char *error, void *user) {
    lab_project_view *v = user;
    if (lab_project_view_end(v, error, "The members are changed") && !error) lab_str(v->user, "value", "");
}

static void on_give(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_GRANT, NULL, "", "", 0, 0, NULL};
    char why[200];
    (void)ev;
    if (v->waiting || !lab_project_view_known(v)) return; /* (Enter) */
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
    lab_change c = {LAB_CHANGE_REVOKE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    c.other = v->member;
    change(v, "Asking the server…", &c, on_member_set);
}

/* the user of a member */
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
    lab_project_view_ask(v, title, text, "Remove", NULL, revoke);
}

static void on_limit_set(const char *error, void *user) {
    lab_project_view *v = user;
    if (lab_project_view_end(v, error, "The limit is changed") && !error) lab_setform_reset(&v->limits);
}

static void set_limit(void *user, const char *key, const char *value) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_LIMIT, NULL, NULL, NULL, 0, 0, NULL};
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
    const lab_details *d = lab_project_view_known(user);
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

/* --------------------------------------------------------- what it says */

static const lab_project *default_of(const lab_status *s) {
    size_t i;
    for (i = 0; i < s->project_count; i++)
        if (s->projects[i].is_default) return &s->projects[i];
    return NULL;
}

static void show_hero(lab_project_view *v, const lab_status *s, const lab_details *d) {
    const lab_project *own = default_of(s);
    int current = !strcmp(v->name, s->role_project);
    char size[48], when[48], text[400];
    lab_clear(v->marks);
    if (current) lab_mark(v->marks, "current", theme_of(v));
    if (d->is_default) lab_mark(v->marks, "your default", theme_of(v));
    lab_format_bytes(d->usage, size, sizeof size);
    lab_format_time(d->created, when, sizeof when);
    snprintf(text, sizeof text, "%s stored · owner %s · your role %s · created %s", d->usage < 0 ? "?" : size,
             d->owner[0] ? d->owner : "nobody", d->role[0] ? d->role : "none", when);
    lab_str(v->facts, "text", text);
    lab_place(v->buttons, v->use, NULL, !current);
    lab_place(v->buttons, v->use_default, v->use,
              own && strcmp(own->name, s->role_project) && strcmp(own->name, v->name));
    lab_place(v->buttons, v->remove, nodis_node_first_child(v->buttons),
              lab_may_delete_project(s, d->role, v->name));
}

/* how many of the members show now */
static size_t shown_members(const lab_project_view *v, const lab_details *d) {
    return v->shows_all || d->member_count <= FEW_MEMBERS ? d->member_count : FEW_MEMBERS;
}

/* `may` change them: then each but the project's owner has a button */
static int same_members(const lab_project_view *v, const lab_details *d, int may) {
    nodis_node *n = nodis_node_first_child(v->members);
    size_t i;
    for (i = 0; i < shown_members(v, d) && n; i++, n = nodis_node_next_sibling(n)) {
        const char *role = "";
        nodis_node_get_string(nodis_node_next_sibling(nodis_node_first_child(n)), "text", &role);
        if (strcmp(member_of(n), d->members[i].user) || strcmp(role, d->members[i].role)) return 0;
        if ((nodis_node_child_count(n) == 3) != (may && strcmp(d->members[i].user, d->owner))) return 0;
    }
    return i == shown_members(v, d) && !n;
}

static void add_member(lab_project_view *v, const lab_member *m, int has_button) {
    const nodis_theme *t = theme_of(v);
    nodis_node *n = lab_row(v->members, "member"), *button;
    lab_num(n, "gap", t->spacing[2]);
    lab_num(n, "padding", t->spacing[1]);
    lab_num(n, "padding_left", t->spacing[2]);
    lab_num(n, "padding_right", t->spacing[2]);
    lab_num(n, "radius", t->radius_small);
    lab_color(n, "background", t->surface_alt);
    lab_label(n, m->user);
    lab_muted(n, m->role, t);
    if (!has_button) return;
    button = lab_quiet_button(n, "Remove", t);
    lab_num(button, "padding", t->spacing[0]);
    lab_num(button, "padding_left", t->spacing[2]);
    lab_num(button, "padding_right", t->spacing[2]);
    lab_on_click(button, on_revoke, v);
}

/* (they have buttons: so they stay while they are the same) */
static void show_members(lab_project_view *v, const lab_details *d) {
    int may = lab_may_manage_project(v->app->status, d->role);
    char text[64];
    size_t i;
    snprintf(text, sizeof text, "Members (%d)", (int)d->member_count);
    lab_str(v->members_title, "text", text);
    snprintf(text, sizeof text, v->shows_all ? "Show fewer" : "Show all %d", (int)d->member_count);
    lab_str(v->show_all, "text", text);
    lab_place(nodis_node_parent(v->members_title), v->show_all, NULL, d->member_count > FEW_MEMBERS);
    lab_place(v->members_box, v->form, NULL, may);
    if (same_members(v, d, may)) return;
    lab_clear(v->members);
    for (i = 0; i < shown_members(v, d); i++) /* (the owner stays a member) */
        add_member(v, &d->members[i], may && strcmp(d->members[i].user, d->owner));
}

static void on_show_all(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    (void)ev;
    v->shows_all = !v->shows_all;
    if (lab_project_view_known(v)) show_members(v, lab_project_view_known(v));
}

/* each with what sets it, as `settings show --project` */
static void show_limits(lab_project_view *v, const lab_details *d) {
    size_t i;
    lab_clear(v->limits_lines);
    for (i = 0; i < d->setting_count; i++) {
        const lab_setting *x = &d->settings[i];
        const char *who = strchr(x->source, ':');
        char value[80], text[200];
        const char *label = lab_format_setting(x->name, x->value, value, sizeof value);
        snprintf(text, sizeof text, "%s · %s", value,
                 !who ? "the server" : !strncmp(x->source, "project:", 8) ? "this project" : who + 1);
        lab_line(v->limits_lines, label, text, theme_of(v));
    }
    lab_setform_show(&v->limits, lab_may_change_limits(d->role));
}

/* --------------------------------------------------------------- building */

static void build_bar(lab_project_view *v, const nodis_theme *t) {
    nodis_node *bar = lab_row(v->view, "bar");
    lab_num(bar, "gap", t->spacing[3]);
    lab_num(bar, "padding", t->spacing[5]);
    lab_num(bar, "padding_top", t->spacing[4]);
    lab_num(bar, "padding_bottom", t->spacing[2]);
    v->back = lab_quiet_button(bar, "All projects", t);
    lab_on_click(v->back, on_back, v);
    v->outcome = lab_paragraph(bar, "", t->text_muted);
    lab_num(v->outcome, "grow", 1);
}

static void build_hero(lab_project_view *v, const nodis_theme *t) {
    nodis_node *hero = lab_row(v->content, "hero"), *texts = lab_node(hero, "texts"), *line;
    lab_check(nodis_node_set_bool(hero, "flex_wrap", 1));
    lab_num(hero, "gap", t->spacing[3]);
    lab_num(texts, "grow", 1);
    lab_num(texts, "min_width", TITLE_MIN_WIDTH);
    lab_num(texts, "gap", t->spacing[1]);
    line = lab_row(texts, "line"); /* the marks go under a long name */
    lab_check(nodis_node_set_bool(line, "flex_wrap", 1));
    lab_num(line, "gap", t->spacing[2]);
    v->title = lab_wrap(lab_heading(line, "", t->font_title));
    v->marks = lab_row(line, "marks");
    lab_num(v->marks, "gap", t->spacing[2]);
    v->facts = lab_wrap(lab_muted(texts, "", t));
    v->buttons = lab_row(hero, "buttons");
    lab_check(nodis_node_set_bool(v->buttons, "flex_wrap", 1));
    lab_num(v->buttons, "gap", t->spacing[2]);
    v->remove = lab_quiet_button(v->buttons, "Delete…", t);
    lab_color(v->remove, "color", t->danger);
    lab_on_click(v->remove, on_delete, v);
    v->use_default = lab_quiet_button(v->buttons, "Use my default project", t);
    lab_on_click(v->use_default, on_use_default, v);
    v->use = lab_node(v->buttons, "button");
    lab_str(v->use, "text", "Use this project");
    lab_on_click(v->use, on_use, v);
    lab_detach(v->remove);
    lab_detach(v->use_default);
    lab_detach(v->use);
}

static void build_member_form(lab_project_view *v, const nodis_theme *t) {
    static const char *const roles[] = {"reader", "trainer", "owner"};
    nodis_node *form = v->form = lab_row(v->members_box, "form");
    size_t i;
    lab_check(nodis_node_set_bool(form, "flex_wrap", 1));
    lab_num(form, "gap", t->spacing[2]);
    lab_num(form, "max_width", MEMBERS_FORM_WIDTH);
    v->user = lab_node(form, "input");
    lab_num(v->user, "grow", 1);
    lab_num(v->user, "min_width", USER_MIN_WIDTH);
    lab_str(v->user, "placeholder", "User");
    lab_check(nodis_node_add_handler(v->user, NODIS_EVENT_TYPE_SUBMIT, on_give, v));
    v->role = lab_node(form, "dropdown");
    lab_num(v->role, "width", ROLE_WIDTH);
    for (i = 0; i < sizeof roles / sizeof roles[0]; i++) lab_str(lab_node(v->role, "option"), "text", roles[i]);
    lab_str(v->role, "value", roles[0]);
    v->give = lab_quiet_button(form, "Give role", t);
    lab_on_click(v->give, on_give, v);
}

static void build_members(lab_project_view *v, const nodis_theme *t) {
    nodis_node *head;
    v->members_box = lab_node(v->known, "panel");
    lab_num(v->members_box, "gap", t->spacing[2]);
    head = lab_row(v->members_box, "head");
    lab_num(head, "gap", t->spacing[2]);
    v->members_title = lab_heading(head, "", t->font_normal);
    v->show_all = lab_quiet_button(head, "", t);
    lab_num(v->show_all, "padding", t->spacing[0]);
    lab_num(v->show_all, "padding_left", t->spacing[2]);
    lab_num(v->show_all, "padding_right", t->spacing[2]);
    lab_on_click(v->show_all, on_show_all, v);
    v->members = lab_row(v->members_box, "members");
    lab_check(nodis_node_set_bool(v->members, "flex_wrap", 1));
    lab_num(v->members, "gap", t->spacing[2]);
    build_member_form(v, t);
}

static void build_limits(lab_project_view *v, const nodis_theme *t) {
    nodis_node *inside;
    v->limits_section = lab_node(v->known, "collapsible");
    lab_str(v->limits_section, "title", "Limits");
    inside = lab_node(v->limits_section, "limits");
    lab_num(inside, "max_width", LIMITS_WIDTH);
    lab_num(inside, "gap", t->spacing[3]);
    v->limits_lines = lab_node(inside, "lines");
    lab_num(v->limits_lines, "gap", t->spacing[2]);
    lab_setform_build(&v->limits, inside, 1, limit_at, set_limit, v, t);
}

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t) {
    v->app = app;
    lab_check(nodis_node_create(&v->view, "project"));
    lab_num(v->view, "grow", 1);
    build_bar(v, t);
    v->scroll = lab_node(v->view, "scroll");
    lab_num(v->scroll, "grow", 1);
    v->content = lab_node(v->scroll, "content");
    lab_num(v->content, "padding", t->spacing[5]);
    lab_num(v->content, "padding_top", t->spacing[1]); /* (room for a focus ring) */
    lab_num(v->content, "gap", t->spacing[4]);
    build_hero(v, t);
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    build_members(v, t);
    lab_items_build(&v->items, v, v->known, t);
    build_limits(v, t);
    lab_detach(v->known);
}

void lab_project_view_free(lab_project_view *v) {
    lab_items_free(&v->items);
    lab_setform_free(&v->limits);
    nodis_node_free(v->form);
    nodis_node_free(v->show_all);
    nodis_node_free(v->known);
    nodis_node_free(v->use);
    nodis_node_free(v->use_default);
    nodis_node_free(v->remove);
    nodis_node_free(v->view);
}

/* ---------------------------------------------------------------- showing */

void lab_project_view_show(lab_project_view *v, const lab_status *s) {
    const lab_details *d = lab_project_view_known(v);
    int was_known = nodis_node_parent(v->known) != NULL;
    if (s->connection == LAB_CONNECTION_CONNECTING) v->waiting = 0; /* (what was asked before has no answer) */
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0]) d = NULL;
    lab_items_show(&v->items, d);
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0]) return;
    lab_place(v->content, v->known, NULL, d != NULL);
    if (d) {
        show_hero(v, s, d);
        show_members(v, d);
        show_limits(v, d);
    }
    if (d && !was_known) lab_setform_reset(&v->limits); /* (it had another project's) */
    if (d && !was_known && !v->waiting) say(v, "", theme_of(v)->text_muted);
    if (!d && s->details && !strcmp(s->details->name, v->name)) say(v, s->details->error, theme_of(v)->danger);
    allow_changes(v);
}

void lab_project_view_open(lab_project_view *v, const char *name) {
    lab_num(v->scroll, "offset_y", 0);
    if (!strcmp(name, v->name)) return;
    snprintf(v->name, sizeof v->name, "%s", name);
    v->shows_all = 0;
    lab_str(v->title, "text", name);
    lab_str(v->facts, "text", "");
    lab_str(v->user, "value", "");
    lab_clear(v->marks);
    lab_detach(v->use);
    lab_detach(v->use_default);
    lab_detach(v->remove);
    lab_clear(v->members);
    lab_items_reset(&v->items);
    lab_check(nodis_node_clear_state(v->limits_section, NODIS_STATE_OPEN));
    lab_detach(v->known);
    say(v, name[0] ? "Asking the server…" : "", theme_of(v)->text_muted);
    allow_changes(v);
}
