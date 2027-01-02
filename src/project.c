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
#include <stdlib.h>
#include <string.h>

#define TITLE_MIN_WIDTH 280
#define FEW_MEMBERS 8 /* that show at first */
#define LIMITS_WIDTH 560

static const nodis_theme *theme_of(const lab_project_view *v) { return nodis_window_theme(v->app->win); }

/* what is known of the open project; NULL: nothing yet, or the server does not show it */
static const lab_details *known(const lab_project_view *v) {
    const lab_status *s = v->app->status;
    const lab_details *d = s && s->connection == LAB_CONNECTION_CONNECTED ? s->details : NULL;
    return d && v->name[0] && !strcmp(d->name, v->name) && !d->error ? d : NULL;
}
static const lab_details *known_of(void *page) { return known(page); }

/* One change at a time, and none before the project is known. */
static void allow_changes(void *page, int allowed) {
    lab_project_view *v = page;
    int kind;
    lab_enable(v->use, allowed);
    lab_enable(v->use_default, allowed);
    lab_enable(v->remove, allowed);
    lab_enable(v->describe, allowed);
    lab_enable(v->give, allowed);
    lab_enable(v->upload, allowed);
    lab_enable(v->delete_some, allowed);
    lab_enable(v->delete_all, allowed);
    lab_setform_enable(&v->limits, allowed);
    for (kind = 0; kind < LAB_PROJECT_TABS; kind++) lab_items_enable(&v->items[kind], allowed);
    lab_colls_enable(&v->colls, allowed);
}

static void say(lab_project_view *v, const char *text, nodis_color color) { lab_changer_say(&v->changer, text, color); }

static void change(lab_project_view *v, const char *what, const lab_change *c, lab_done_fn fn) {
    lab_changer_start(&v->changer, what, c, 1, fn, v);
}

static int end(lab_project_view *v, const char *error, const char *what) {
    return lab_changer_end(&v->changer, error, what);
}

/* ------------------------------------------------------------ the changes */

static void on_used(const char *error, void *user) {
    lab_project_view *v = user;
    char text[200 + LAB_NAME_SIZE];
    snprintf(text, sizeof text, "%s is the current project now", v->changer.changed);
    end(v, error, text);
}

static void on_use(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL};
    (void)ev;
    c.name = v->name;
    change(v, "Switching the project…", &c, on_used);
}

static void on_default_used(const char *error, void *user) {
    end(user, error, "Your default project is the current one now");
}

static void on_use_default(nodis_event *ev, void *user) {
    static const lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL}; /* (the name "") */
    (void)ev;
    change(user, "Switching the project…", &c, on_default_used);
}

static void on_deleted(const char *error, void *user) {
    lab_project_view *v = user;
    char text[200 + LAB_NAME_SIZE];
    snprintf(text, sizeof text, "%s is deleted", v->changer.changed);
    if (end(v, error, text) && !error) lab_projects_close(&v->app->projects, text);
}

/* It has something in it that the server deletes only when that is wanted, too. */
static int holds_something(const lab_details *d) { return d->usage > 0 || d->model_count || d->dataset_count; }

static void delete_project(void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_DELETE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    c.flag = holds_something(known(v));
    change(v, "Deleting…", &c, on_deleted);
}

/* how many of the project's models are saved versions of others */
static size_t count_versions(const lab_details *d) {
    size_t i, versions = 0;
    for (i = 0; i < d->model_count; i++) versions += d->models[i].is_version != 0;
    return versions;
}

/* "2 models (5 with versions), 1 dataset, 3 jobs, 1.5 MiB"; "": nothing is in it */
static void list_contents(const lab_details *d, char *out, size_t n) {
    size_t versions = count_versions(d);
    const struct {
        long long count;
        const char *what;
    } all[] = {{(long long)(d->model_count - versions), "model"},
               {(long long)d->dataset_count, "dataset"},
               {(long long)d->job_count, "job"}};
    char size[48];
    size_t i, used = 0;
    *out = '\0';
    for (i = 0; i < sizeof all / sizeof all[0]; i++) {
        if (all[i].count)
            used += (size_t)snprintf(out + used, n - used, "%s%lld %s%s", used ? ", " : "", all[i].count, all[i].what,
                                     all[i].count == 1 ? "" : "s");
        if (!i && versions) used += (size_t)snprintf(out + used, n - used, " (%zu with versions)", d->model_count);
    }
    if (d->usage <= 0) return;
    lab_format_bytes(d->usage, size, sizeof size);
    snprintf(out + used, n - used, "%s%s", used ? ", " : "", size);
}

static void on_delete(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    const lab_details *d = known(v);
    char title[120 + LAB_NAME_SIZE], text[400 + LAB_NAME_SIZE], contents[200];
    (void)ev;
    if (!d) return;
    list_contents(d, contents, sizeof contents);
    snprintf(title, sizeof title, "Delete the project %s?", v->name);
    snprintf(text, sizeof text, "%s%s. This cannot be undone.",
             contents[0] ? "All that is in it is deleted too: " : "It is empty", contents);
    lab_changer_ask(&v->changer, title, text, "Delete", NULL, NODIS_CONFIRM_DANGER, delete_project, v);
}

static void on_member_set(const char *error, void *user) { end(user, error, "The members are changed"); }

/* the dialog that gives a user a role: `grant USER ROLE` */
static const char *const roles[] = {"reader", "trainer", "owner", NULL};

static int check_member(lab_form *f, char **why) {
    const char *user = lab_form_value(f, 0);
    if (!*user) return -1; /* (no mistake yet) */
    return lab_name_problem(user, why) ? -1 : 0; /* (the names of users have the rule of those of projects) */
}

static void on_granted(const char *error, void *user) {
    lab_form *f = user;
    lab_project_view *v = f->user;
    if (!error) end(v, NULL, "The members are changed");
    lab_form_end(f, error);
}

static void grant(lab_form *f) {
    lab_project_view *v = f->user;
    lab_change c = {LAB_CHANGE_GRANT, NULL, "", "", 0, 0, NULL};
    c.name = v->name;
    c.other = lab_form_value(f, 0);
    c.value = lab_form_value(f, 1);
    lab_backend_change(f->app->backend, &c, on_granted, f);
}

static void on_give(nodis_event *ev, void *user) {
    static const lab_form_kind kind = {NULL, "Give role", "Giving…", check_member, grant, NULL};
    lab_project_view *v = user;
    lab_form *f = &v->app->form;
    (void)ev;
    if (v->changer.waiting || !known(v)) return;
    v->give_kind = kind;
    snprintf(v->give_title, sizeof v->give_title, "Give a role in %s", v->name);
    v->give_kind.title = v->give_title;
    lab_form_begin(f, v->app, &v->give_kind, v);
    lab_form_say(f, "A member who has a role already gets this one instead.");
    lab_form_input(f, "User", "");
    lab_form_choice(f, roles);
    lab_form_show(f);
}

/* ---------------------------------------- (round 6a) its description */

static void on_described(const char *error, void *user) {
    lab_form *f = user;
    lab_project_view *v = f->user;
    if (!error) end(v, NULL, "The description is changed");
    lab_form_end(f, error);
}

static void describe(lab_form *f) {
    lab_project_view *v = f->user;
    lab_change c = {LAB_CHANGE_DESCRIBE, NULL, "", "", 0, 0, NULL};
    c.name = v->name;
    c.value = lab_form_value(f, 0);
    lab_backend_change(f->app->backend, &c, on_described, f);
}

/* (any text is one: the server keeps it whole, and "" is none) */
static int check_description(lab_form *f, char **why) {
    (void)f, (void)why;
    return 0;
}

static void on_describe(nodis_event *ev, void *user) {
    static const lab_form_kind kind = {NULL, "Save", "Saving…", check_description, describe, NULL};
    lab_project_view *v = user;
    lab_form *f = &v->app->form;
    const lab_details *d = known(v);
    (void)ev;
    if (v->changer.waiting || !d) return;
    v->give_kind = kind;
    snprintf(v->give_title, sizeof v->give_title, "Describe %s", v->name);
    v->give_kind.title = v->give_title;
    lab_form_begin(f, v->app, &v->give_kind, v);
    lab_form_say(f, "What the project is for, as its members see it. With nothing written it has no description.");
    lab_form_input(f, "Description", lab_or_none(d->description));
    lab_form_show(f);
}

static void revoke(void *user) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_REVOKE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    c.other = v->member;
    change(v, "Changing the members…", &c, on_member_set);
}

/* the user of a member */
static const char *member_of(nodis_node *row) {
    const char *name = "";
    if (row) nodis_node_get_string(nodis_node_first_child(row), "text", &name);
    return name;
}

static void on_revoke(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    char title[200 + 2 * LAB_NAME_SIZE], text[200 + 2 * LAB_NAME_SIZE];
    if (v->changer.waiting) return;
    snprintf(v->member, sizeof v->member, "%s", member_of(nodis_node_parent(ev->current)));
    snprintf(title, sizeof title, "Remove %s from %s?", v->member, v->name);
    snprintf(text, sizeof text, "%s has no role in the project then. Their jobs and models stay.", v->member);
    lab_changer_ask(&v->changer, title, text, "Remove", NULL, 0, revoke, v);
}

static void on_limit_set(const char *error, void *user) {
    lab_project_view *v = user;
    if (!error) end(v, NULL, "The limit is changed");
    lab_setform_end(&v->limits, error);
}

static void set_limit(void *user, const char *key, const char *value) {
    lab_project_view *v = user;
    lab_change c = {LAB_CHANGE_LIMIT, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    c.other = key;
    c.value = value;
    lab_backend_change(v->app->backend, &c, on_limit_set, v);
}

/* the limits that can be changed: all of them */
static int limit_at(void *user, size_t i, lab_set_choice *out) {
    const lab_details *d = known(user);
    return d ? lab_setting_choice(d->settings, d->setting_count, i, out) : 0;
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

/* (round 6a, project-info) "Models 1.2 MiB · datasets 300 KiB · the rest 4 KiB · last used ..." and its description;
 * (round 6d) "· collections 214 KiB" after the datasets, when the server says it */
static void show_about(lab_project_view *v, const lab_details *d) {
    char text[400], models[48], datasets[48], colls[80] = "", rest[48], when[48];
    size_t used = 0;
    text[0] = '\0';
    if (d->detail.is_known) {
        lab_format_bytes(d->detail.models, models, sizeof models);
        lab_format_bytes(d->detail.datasets, datasets, sizeof datasets);
        lab_format_bytes(d->detail.rest, rest, sizeof rest);
        if (d->detail.has_collections) {
            char size[48];
            lab_format_bytes(d->detail.collections, size, sizeof size);
            snprintf(colls, sizeof colls, " · collections %s", size);
        }
        used = (size_t)snprintf(text, sizeof text, "models %s · datasets %s%s · the rest %s", models, datasets, colls,
                                rest);
    }
    if (d->last_used > 0 && used < sizeof text) {
        lab_format_time(d->last_used, when, sizeof when);
        snprintf(text + used, sizeof text - used, "%slast used %s", used ? " · " : "", when);
    }
    lab_clear(v->about);
    if (d->description && d->description[0]) lab_paragraph(v->about, d->description, theme_of(v)->text);
    if (text[0]) lab_paragraph(v->about, text, theme_of(v)->text_muted);
}

static void show_hero(lab_project_view *v, const lab_status *s, const lab_details *d) {
    const lab_project *own = default_of(s);
    int current = !strcmp(v->name, s->role_project);
    char size[48], when[48], text[400 + 2 * LAB_NAME_SIZE];
    lab_clear(v->hero.marks);
    if (current) lab_mark(v->hero.marks, "current", theme_of(v));
    if (d->is_default) lab_mark(v->hero.marks, "your default", theme_of(v));
    lab_format_bytes(d->usage, size, sizeof size);
    lab_format_time(d->created, when, sizeof when);
    snprintf(text, sizeof text, "%s stored · owner %s · your role %s · created %s", d->usage < 0 ? "?" : size,
             d->owner[0] ? d->owner : "nobody", d->role[0] ? d->role : "none", when);
    lab_str(v->hero.facts, "text", text);
    lab_place(v->hero.buttons, v->use, NULL, !current);
    lab_place(v->hero.buttons, v->use_default, v->use,
              own && strcmp(own->name, s->role_project) && strcmp(own->name, v->name));
    lab_place(v->hero.buttons, v->remove, nodis_node_first_child(v->hero.buttons),
              lab_may_delete_project(s, d->role, v->name));
    lab_place(v->hero.buttons, v->describe, v->use,
              s->can.project_info && (s->is_admin || lab_may_manage_project(s, d->role)));
    show_about(v, d);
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
    button = lab_quiet_button(n, "Remove");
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
    lab_place(nodis_node_parent(v->members_title), v->give, NULL, may);
    lab_place(nodis_node_parent(v->members_title), v->show_all, nodis_node_parent(v->give) ? v->give : NULL,
              d->member_count > FEW_MEMBERS);
    if (same_members(v, d, may)) return;
    lab_clear(v->members);
    for (i = 0; i < shown_members(v, d); i++) /* (the owner stays a member) */
        add_member(v, &d->members[i], may && strcmp(d->members[i].user, d->owner));
}

static void on_show_all(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    (void)ev;
    v->shows_all = !v->shows_all;
    if (known(v)) show_members(v, known(v));
}

static void show_limits(lab_project_view *v, const lab_details *d) {
    lab_clear(v->limits_lines);
    lab_setting_lines(v->limits_lines, d->settings, d->setting_count, "project:", "this project", theme_of(v));
    snprintf(v->limits.title, sizeof v->limits.title, "Change a limit of %s", v->name);
    lab_setform_show(&v->limits, lab_may_change_limits(d->role));
}

/* --------------------------------------------------- what is in the project */

static void on_uploaded(void *user, const lab_chored *out, const char *text) {
    (void)out;
    lab_changer_end(&((lab_project_view *)user)->changer, NULL, text);
}

static void on_upload(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    (void)ev;
    v->files.app = v->app;
    snprintf(v->files.project, sizeof v->files.project, "%s", v->name);
    v->files.done = on_uploaded;
    v->files.user = v;
    lab_fileform_open(&v->files, LAB_FILEFORM_DATASETS);
}

/* ---- the datasets' deletes (round 5e): all of them, or those whose names start so, as `datasets truncate` and
 * `datasets delete NAME*`; the server lists them first, with the space that really frees */

static void on_datasets_deleted(void *user, const char *error, const lab_deletion *d) {
    lab_project_view *v = user;
    char *text = NULL, freed[64], count[32]; /* (whole) */
    size_t deleted = 0;
    const char *at;
    for (at = lab_or_none(d->deleted); *at; at++) deleted += *at == '\n';
    lab_deleting_freed(d, freed, sizeof freed);
    lab_format_count((long long)deleted, count, sizeof count);
    lab_say(&text, "%s dataset%s %s deleted%s", count, deleted == 1 ? "" : "s", deleted == 1 ? "is" : "are", freed);
    end(v, error, lab_or_none(text));
    free(text);
}

/* the user may delete every dataset of the project (the server refuses a truncate otherwise) */
static int may_delete_all(const lab_project_view *v, const lab_details *d) {
    size_t i;
    for (i = 0; i < d->dataset_count; i++)
        if (!lab_may_change(v->app->status, d->role, d->datasets[i].owner)) return 0;
    return d->dataset_count > 0;
}

static void on_delete_all(nodis_event *ev, void *user) {
    lab_project_view *v = user;
    char *what = NULL; /* (whole) */
    (void)ev;
    if (v->changer.waiting || !known(v)) return;
    lab_say(&what, "all datasets of %s", v->name);
    lab_deleting_start(&v->deleting, &v->changer, LAB_CHANGE_TRUNCATE, "", v->name, lab_or_none(what),
                       on_datasets_deleted, v);
    free(what);
}

static int check_start(lab_form *f, char **why) {
    const char *start = lab_form_value(f, 0);
    if (strchr(start, '*')) lab_say(why, "Only the start of the names: Lab puts the * after it");
    return !*start || strchr(start, '*') ? -1 : 0;
}

static void delete_by_start(lab_form *f) {
    lab_project_view *v = f->user;
    char *pattern = NULL, *what = NULL; /* (whole) */
    lab_say(&pattern, "%s*", lab_form_value(f, 0));
    lab_say(&what, "the datasets whose names start with %s", lab_form_value(f, 0));
    lab_form_end(f, NULL);
    lab_deleting_start(&v->deleting, &v->changer, LAB_CHANGE_DELETE_DATASET, lab_or_none(pattern), v->name,
                       lab_or_none(what), on_datasets_deleted, v);
    free(pattern);
    free(what);
}

static void on_delete_by_start(nodis_event *ev, void *user) {
    static const lab_form_kind kind = {"Delete datasets by the start of their names", "Find them", "Looking…",
                                       check_start, delete_by_start, NULL};
    lab_project_view *v = user;
    lab_form *f = &v->app->form;
    (void)ev;
    if (v->changer.waiting || !known(v)) return;
    lab_form_begin(f, v->app, &kind, v);
    lab_form_say(f, "Those of one model, or of none: the server refuses a start that names datasets of several models. "
                    "Nothing is deleted before you have seen them, and how much space that frees.");
    lab_form_input(f, "The start of their names, as books- for books-1, books-2", "");
    lab_form_show(f);
}

/* the tab that is in front; the others are shown when they are chosen */
static void show_tabs(lab_project_view *v) {
    const lab_details *d = known(v);
    int64_t selected = 0;
    size_t i;
    for (i = 0; i < LAB_PROJECT_TABS; i++) lab_table_hold(&v->items[i].table);
    if (!d) return;
    lab_table_title(v->tab[LAB_ITEMS_MODELS], "Models", d->model_count - count_versions(d));
    lab_table_title(v->tab[LAB_ITEMS_DATASETS], "Datasets", d->dataset_count);
    lab_table_title(v->tab[LAB_ITEMS_JOBS], "Jobs", d->job_count);
    lab_place(v->uploads, v->upload, nodis_node_first_child(v->uploads), lab_may_add(d->role));
    lab_place(v->uploads, v->delete_some, v->delete_all, v->app->status->can_delete_data && lab_may_add(d->role) &&
                                                d->dataset_count > 0);
    lab_place(v->uploads, v->delete_all, NULL, v->app->status->can_delete_data && may_delete_all(v, d));
    lab_place(v->tab[LAB_ITEMS_DATASETS], v->uploads, nodis_node_first_child(v->tab[LAB_ITEMS_DATASETS]),
              nodis_node_child_count(v->uploads) > 0);
    /* (round 6d) the collections: the last tab, so the others keep their places */
    lab_place(v->tabs, v->colls_tab, NULL, lab_colls_may(v->app->status, d->role));
    lab_colls_open_project(&v->colls, v->name);
    nodis_node_get_int(v->tabs, "selected", &selected);
    if (selected == LAB_PROJECT_TABS) lab_colls_show(&v->colls, v->app->status, d->role);
    else lab_items_show(&v->items[selected]);
}

static void on_tab(nodis_event *ev, void *user) {
    (void)ev;
    show_tabs(user);
}

/* --------------------------------------------------------------- building */

static void build_tabs(lab_project_view *v) {
    int kind;
    v->tabs = lab_node(v->known, "tabs");
    for (kind = 0; kind < LAB_PROJECT_TABS; kind++) {
        v->tab[kind] = lab_node(v->tabs, "tab");
        lab_items_build(&v->items[kind], (lab_item_kind)kind, &v->changer, v->tab[kind]);
    }
    v->uploads = lab_row(v->tab[LAB_ITEMS_DATASETS], "uploads");
    v->upload = lab_quiet_button(v->uploads, "Upload…");
    lab_str(v->upload, "tooltip", "Send files of this computer to the project, as datasets");
    lab_on_click(v->upload, on_upload, v);
    v->delete_some = lab_danger_button(v->uploads, "Delete by name…");
    lab_str(v->delete_some, "tooltip", "The datasets whose names start so, as datasets delete NAME* does it");
    lab_on_click(v->delete_some, on_delete_by_start, v);
    v->delete_all = lab_danger_button(v->uploads, "Delete all…");
    lab_str(v->delete_all, "tooltip", "Every dataset of the project, as datasets truncate does it");
    lab_on_click(v->delete_all, on_delete_all, v);
    lab_detach(v->delete_some);
    lab_detach(v->delete_all);
    lab_num(v->tab[LAB_ITEMS_DATASETS], "gap", theme_of(v)->spacing[2]);
    lab_detach(v->uploads);
    v->colls_tab = lab_node(v->tabs, "tab"); /* (round 6d) */
    lab_colls_build(&v->colls, v->app, &v->changer, v->colls_tab, theme_of(v));
    lab_detach(v->colls_tab);
    lab_check(nodis_node_add_handler(v->tabs, NODIS_EVENT_TYPE_CHANGE, on_tab, v));
}

static void build_bar(lab_project_view *v, const nodis_theme *t) {
    nodis_node *bar = lab_page_head(v->view, t);
    v->back = lab_quiet_button(bar, "All projects");
    lab_on_click(v->back, on_back, v);
    lab_changer_build(&v->changer, bar, 0, t);
}

static void build_hero(lab_project_view *v, const nodis_theme *t) {
    lab_hero_build(&v->hero, v->content, TITLE_MIN_WIDTH, t);
    v->remove = lab_danger_button(v->hero.buttons, "Delete…");
    lab_on_click(v->remove, on_delete, v);
    v->use_default = lab_quiet_button(v->hero.buttons, "Use my default project");
    lab_on_click(v->use_default, on_use_default, v);
    v->use = lab_node(v->hero.buttons, "button");
    lab_str(v->use, "text", "Use this project");
    lab_on_click(v->use, on_use, v);
    v->describe = lab_quiet_button(v->hero.buttons, "Describe…"); /* (round 6a) */
    lab_str(v->describe, "tooltip", "Write what the project is for");
    lab_on_click(v->describe, on_describe, v);
    v->about = lab_node(nodis_node_parent(v->hero.facts), "about");
    lab_num(v->about, "gap", t->spacing[1]);
    lab_detach(v->remove);
    lab_detach(v->use_default);
    lab_detach(v->use);
    lab_detach(v->describe);
}

static void build_member_form(lab_project_view *v, nodis_node *head, const nodis_theme *t) {
    v->give = lab_quiet_button(head, "Give a role…");
    lab_num(v->give, "padding", t->spacing[0]);
    lab_num(v->give, "padding_left", t->spacing[2]);
    lab_num(v->give, "padding_right", t->spacing[2]);
    lab_on_click(v->give, on_give, v);
    lab_detach(v->give);
}

static void build_members(lab_project_view *v, const nodis_theme *t) {
    nodis_node *head;
    v->members_box = lab_node(v->known, "panel");
    lab_num(v->members_box, "gap", t->spacing[2]);
    head = lab_row(v->members_box, "head");
    lab_num(head, "gap", t->spacing[2]);
    v->members_title = lab_heading(head, "", t->font_normal);
    v->show_all = lab_quiet_button(head, "");
    lab_num(v->show_all, "padding", t->spacing[0]);
    lab_num(v->show_all, "padding_left", t->spacing[2]);
    lab_num(v->show_all, "padding_right", t->spacing[2]);
    lab_on_click(v->show_all, on_show_all, v);
    v->members = lab_row(v->members_box, "members");
    lab_check(nodis_node_set_bool(v->members, "flex_wrap", 1));
    lab_num(v->members, "gap", t->spacing[2]);
    build_member_form(v, head, t);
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
    lab_setform_build(&v->limits, v->app, inside, "Change a limit…", limit_at, set_limit, v,
                      "Inherit it: the project sets none itself, and the level above holds", t);
}

void lab_project_view_build(lab_project_view *v, struct lab_app *app, const nodis_theme *t) {
    v->app = app;
    v->changer.app = app;
    v->changer.page = v;
    v->changer.about = v->name;
    v->changer.known = known_of;
    v->changer.allow = allow_changes;
    lab_check(nodis_node_create(&v->view, "project"));
    lab_num(v->view, "grow", 1);
    build_bar(v, t);
    v->scroll = lab_node(v->view, "scroll");
    lab_num(v->scroll, "grow", 1);
    v->content = lab_page_content(v->scroll, t);
    build_hero(v, t);
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    build_members(v, t);
    build_tabs(v);
    build_limits(v, t);
    lab_detach(v->known);
    v->loading = lab_loading("Loading the project", t);
}

void lab_project_view_free(lab_project_view *v) {
    int kind;
    for (kind = 0; kind < LAB_PROJECT_TABS; kind++) lab_items_free(&v->items[kind]);
    lab_colls_free(&v->colls);
    if (!nodis_node_parent(v->colls_tab)) nodis_node_free(v->colls_tab);
    lab_fileform_free(&v->files);
    lab_setform_free(&v->limits);
    if (!nodis_node_parent(v->give)) nodis_node_free(v->give);
    if (!nodis_node_parent(v->upload)) nodis_node_free(v->upload);
    if (!nodis_node_parent(v->delete_some)) nodis_node_free(v->delete_some);
    if (!nodis_node_parent(v->delete_all)) nodis_node_free(v->delete_all);
    nodis_node_free(v->uploads);
    lab_deleting_free(&v->deleting);
    nodis_node_free(v->show_all);
    nodis_node_free(v->known);
    nodis_node_free(v->loading);
    lab_changer_free(&v->changer);
    nodis_node_free(v->use);
    nodis_node_free(v->use_default);
    nodis_node_free(v->remove);
    nodis_node_free(v->describe);
    nodis_node_free(v->view);
}

/* ---------------------------------------------------------------- showing */

void lab_project_view_show(lab_project_view *v, const lab_status *s) {
    const lab_details *d = known(v);
    int was_known = nodis_node_parent(v->known) != NULL;
    lab_changer_show(&v->changer, s);
    show_tabs(v);
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0]) return;
    lab_place(v->content, v->known, NULL, d != NULL);
    if (d) {
        show_hero(v, s, d);
        show_members(v, d);
        show_limits(v, d);
    }
    if (d && !was_known && !v->changer.waiting) say(v, "", theme_of(v)->text_muted);
    if (!d && s->details && !strcmp(s->details->name, v->name)) say(v, lab_or_none(s->details->error), theme_of(v)->danger_text);
    if (s->details && !strcmp(s->details->name, v->name)) lab_detach(v->loading);
    lab_changer_allow(&v->changer);
}

void lab_project_view_open(lab_project_view *v, const char *name) {
    int kind;
    lab_num(v->scroll, "offset_y", 0);
    if (!strcmp(name, v->name)) return;
    snprintf(v->name, sizeof v->name, "%s", name);
    v->shows_all = 0;
    lab_str(v->hero.title, "text", name);
    lab_str(v->hero.facts, "text", "");
    lab_clear(v->hero.marks);
    lab_detach(v->use);
    lab_detach(v->use_default);
    lab_detach(v->remove);
    lab_detach(v->describe);
    lab_clear(v->about);
    lab_clear(v->members);
    for (kind = 0; kind < LAB_PROJECT_TABS; kind++) lab_table_reset(&v->items[kind].table);
    lab_detach(v->colls_tab);
    lab_colls_open_project(&v->colls, name);
    lab_check(nodis_node_set_int(v->tabs, "selected", LAB_ITEMS_MODELS));
    lab_check(nodis_node_clear_state(v->limits_section, NODIS_STATE_OPEN));
    lab_detach(v->known);
    lab_place(v->content, v->loading, NULL, name[0] != '\0');
    say(v, "", theme_of(v)->text_muted);
    lab_changer_allow(&v->changer);
}
