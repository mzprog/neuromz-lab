/* serverpage.c — the Server page. Its tabs are `show server --full` with `show device --full`, `show storage --detail`,
 * `settings show` of a user and of the server, `user list` and `token list`; their changes are those of the neuromz
 * program: `user create`, `passwd`, `quota` and `delete`, `token create` and `delete`, `settings set --user`, and
 * `release`. Who is no admin sees their own account, and what they may of it. For this computer there is only the first
 * tab: `show device --full` and `version --full`. */
#include "serverpage.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/text.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIMITS_WIDTH 560
#define USER_WIDTH 220
#define HERO_TITLE_MIN_WIDTH 280 /* the address beside its marks */
#define YOURSELF "You"

static const nodis_theme *theme_of(const lab_server_page *p) { return nodis_window_theme(p->app->win); }

/* what the server said of itself; NULL: nothing yet, or it did not */
static const lab_site *site_of(const lab_server_page *p) {
    const lab_status *s = p->app->status;
    const lab_site *x = s && s->connection == LAB_CONNECTION_CONNECTED ? s->site : NULL;
    return x && !x->error ? x : NULL;
}

/* It is of the user that is chosen now. */
static int is_of_wanted(const lab_server_page *p, const lab_site *x) {
    return !strcmp(x->user, p->wanted[0] ? p->wanted : p->app->status->user);
}

static const lab_details *known(void *page) {
    lab_server_page *p = page;
    const lab_site *x = site_of(p);
    if (!x) return NULL;
    p->list.users = x->users;
    p->list.user_count = x->user_count;
    p->list.tokens = x->tokens;
    p->list.token_count = x->token_count;
    p->list.kept = x->kept;
    p->list.kept_count = x->kept_count;
    return &p->list;
}

static void allow_changes(void *page, int allowed) {
    lab_server_page *p = page;
    lab_enable(p->own_password, allowed);
    lab_enable(p->release, allowed);
    lab_enable(p->new_user, allowed);
    lab_enable(p->new_token, allowed);
    lab_setform_enable(&p->limits, allowed);
    lab_items_enable(&p->people, allowed);
    lab_items_enable(&p->tokens, allowed);
}

static void say(lab_server_page *p, const char *text, nodis_color color) { lab_changer_say(&p->changer, text, color); }

static void show(lab_server_page *p);

/* ------------------------------------------------------------ the changes */

static void on_released(const char *error, void *user) {
    lab_server_page *p = user;
    const lab_released *r = &p->app->status->released;
    char text[300];
    snprintf(text, sizeof text, "The GPU is released: %.1f MiB given back%s%s", r->freed_mb,
             r->has_ended ? ", and the server uses it no more until the next GPU job" : "",
             r->held_mb > 0 ? "" : ".");
    if (r->held_mb > 0)
        snprintf(text + strlen(text), sizeof text - strlen(text), "; %.1f MiB still held by models in use", r->held_mb);
    lab_changer_end(&p->changer, error, text);
}

static void on_release(nodis_event *ev, void *user) {
    static const lab_change c = {LAB_CHANGE_RELEASE, NULL, NULL, NULL, 0, 0, NULL};
    lab_server_page *p = user;
    (void)ev;
    lab_changer_start(&p->changer, "Releasing the GPU…", &c, 1, on_released, p);
}

static void open_password(void *page, const char *name) {
    lab_server_page *p = page;
    lab_new_password_open(&p->forms, &p->changer, name);
}

static void on_own_password(nodis_event *ev, void *user) {
    lab_server_page *p = user;
    (void)ev;
    open_password(p, p->app->status->user);
}

static void on_new_user(nodis_event *ev, void *user) {
    lab_server_page *p = user;
    (void)ev;
    lab_new_user_open(&p->forms, &p->changer);
}

static void on_new_token(nodis_event *ev, void *user) {
    lab_server_page *p = user;
    (void)ev;
    lab_new_token_open(&p->forms, &p->changer);
}

static void on_limit_set(const char *error, void *user) {
    lab_server_page *p = user;
    if (!error) lab_changer_end(&p->changer, NULL, "The limit is changed");
    lab_setform_end(&p->limits, error);
}

static void set_limit(void *user, const char *key, const char *value) {
    lab_server_page *p = user;
    lab_change c = {LAB_CHANGE_USER_LIMIT, NULL, NULL, NULL, 0, 0, NULL};
    c.name = p->limit_of;
    c.other = key;
    c.value = value;
    lab_backend_change(p->app->backend, &c, on_limit_set, p);
}

static int limit_at(void *user, size_t i, lab_set_choice *out) {
    const lab_site *x = site_of(user);
    return x ? lab_setting_choice(x->settings, x->setting_count, i, out) : 0;
}

/* ------------------------------------------------------------- whose it is */

/* Another user's storage and limits show. */
static void want(lab_server_page *p, const char *name) {
    int is_own = !strcmp(name, YOURSELF) || !strcmp(name, p->app->status->user);
    snprintf(p->wanted, sizeof p->wanted, "%s", is_own ? "" : name);
    lab_str(p->users.dropdown, "value", is_own ? YOURSELF : name);
    lab_table_reset(&p->kept.table);
    lab_app_follow(p->app);
    show(p);
}

static void on_user(nodis_event *ev, void *user) {
    lab_server_page *p = user;
    const char *name = "";
    (void)ev;
    nodis_node_get_string(p->users.dropdown, "value", &name);
    want(p, name);
}

/* A user was clicked: what is theirs shows. */
static void open_user(void *page, const char *name) {
    lab_server_page *p = page;
    if (!site_of(p)) return;
    lab_check(nodis_node_set_int(p->tabs, "selected", LAB_SERVER_STORAGE));
    want(p, name);
    nodis_node_focus(p->users.dropdown);
}

static void offer_users(lab_server_page *p, const lab_site *x) {
    lab_command names = {0};
    size_t i;
    int is_there = !p->wanted[0];
    for (i = 0; i < x->user_count; i++) {
        if (!strcmp(x->users[i].name, p->app->status->user)) continue;
        lab_command_add(&names, x->users[i].name, LAB_PART_NONE);
        is_there |= !strcmp(x->users[i].name, p->wanted);
    }
    lab_chooser_offer(&p->users, &names);
    if (!is_there) want(p, YOURSELF); /* (that one is deleted) */
}

/* ---------------------------------------------------------------- showing */

static void show_overview(lab_server_page *p, const lab_site *x) {
    const nodis_theme *t = theme_of(p);
    lab_card card = {0};
    const char *title = "";
    size_t i;
    lab_clear(p->cards);
    lab_clear(p->wide);
    for (i = 0; i < x->fact_count; i++) {
        if (strcmp(x->facts[i].card, title)) {
            title = x->facts[i].card;
            lab_card_build(&card, title, t);
            lab_attach(x->facts[i].name[0] ? p->cards : p->wide, card.panel);
        }
        if (!x->facts[i].name[0]) lab_paragraph(card.body, x->facts[i].value, t->text_muted);
        else lab_line(card.body, x->facts[i].name, x->facts[i].value, t);
    }
}

static void add_kind(lab_server_page *p, const char *name, long long size, const char *more) {
    char bytes[48], text[300];
    lab_format_bytes(size, bytes, sizeof bytes);
    snprintf(text, sizeof text, "%s%s%s", bytes, more[0] ? " · " : "", more);
    lab_line(p->kinds, name, text, theme_of(p));
}

static void show_storage(lab_server_page *p, const lab_site *x) {
    const lab_storage *s = &x->storage;
    char text[200], size[48];
    lab_clear(p->kinds);
    if (!s->is_known) {
        lab_paragraph(p->kinds, "This server is too old to say what is stored on it", theme_of(p)->text_muted);
        return;
    }
    if (s->quota_mb > 0)
        snprintf(text, sizeof text, "of %lld MiB (%.1f%%)", s->quota_mb,
                 100.0 * (double)s->used / 1048576.0 / (double)s->quota_mb);
    else snprintf(text, sizeof text, "no quota");
    add_kind(p, "In all", s->used, text);
    lab_format_bytes(s->client_models, size, sizeof size);
    snprintf(text, sizeof text, "every version%s%s", s->client_models > 0 ? "; made for clients: " : "",
             s->client_models > 0 ? size : "");
    add_kind(p, "Models", s->models, text);
    /* (round 6d) the server counts the collections among the datasets: here each on its own line */
    add_kind(p, "Datasets", s->has_collections ? s->datasets - s->collections : s->datasets, "");
    if (s->has_collections) add_kind(p, "Collections", s->collections, "their items, vectors and indexes");
    add_kind(p, "Jobs", s->jobs, "their events and outputs");
    if (s->uploads > 0)
        add_kind(p, "Unfinished uploads", s->uploads, "deleted 24 hours after their last bytes");
    if (s->imports > 0) add_kind(p, "Files of imports", s->imports, "kept for an import that has not succeeded");
    if (s->disk_free >= 0) add_kind(p, "Free on the server's disk", s->disk_free, "");
    lab_items_show(&p->kept);
}

static void show_limits(lab_server_page *p, const lab_site *x) {
    const nodis_theme *t = theme_of(p);
    char text[200 + LAB_NAME_SIZE];
    int has_users = p->app->status->has_users;
    snprintf(text, sizeof text, "The limits of %s", x->user);
    lab_str(p->limits_title, "text", text);
    lab_place(nodis_node_parent(p->limits_lines), p->limits_title, p->limits_lines, has_users);
    lab_clear(p->limits_lines);
    lab_clear(p->system_lines);
    lab_setting_lines(p->limits_lines, x->settings, x->setting_count, "user:", "this user", t);
    lab_setting_lines(p->system_lines, x->system, x->system_count, "", "", t);
    snprintf(p->limit_of, sizeof p->limit_of, "%s", x->user);
    snprintf(p->limits.title, sizeof p->limits.title, "Change a limit of %s", x->user);
    lab_setform_show(&p->limits, has_users && p->app->status->is_admin);
}

/* Under the choice of the user is what the server said of that one, or that it is asked. 0: it is. */
static int show_box(lab_server_page *p, const lab_site *x, int which) {
    const lab_status *s = p->app->status;
    nodis_node *tab = p->tab[which];
    int is_known = is_of_wanted(p, x);
    if (nodis_node_parent(p->of_user) != tab) lab_detach(p->of_user);
    if (nodis_node_parent(p->asking) != tab) lab_detach(p->asking);
    lab_place(tab, p->of_user, nodis_node_first_child(tab), s->is_admin && s->has_users);
    lab_place(tab, p->box[which], NULL, is_known);
    lab_place(tab, p->asking, NULL, !is_known);
    return is_known;
}

/* the tabs that there are, and the one that is in front; the others are shown when they are chosen */
static void show_tabs(lab_server_page *p, const lab_site *x) {
    const lab_status *s = p->app->status;
    int64_t selected = 0;
    int i;
    for (i = LAB_SERVER_TABS - 1; i > 0; i--) {
        int is_there = !s->local && (i < LAB_SERVER_USERS || s->has_users);
        nodis_node *next = i + 1 < LAB_SERVER_TABS ? p->tab[i + 1] : NULL;
        lab_place(p->tabs, p->tab[i], next && nodis_node_parent(next) ? next : NULL, is_there);
    }
    lab_table_title(p->tab[LAB_SERVER_USERS], "Users", x->user_count);
    lab_table_title(p->tab[LAB_SERVER_TOKENS], "Tokens", x->token_count);
    nodis_node_get_int(p->tabs, "selected", &selected);
    if (s->local || (selected >= LAB_SERVER_USERS && !s->has_users)) {
        if (selected) lab_check(nodis_node_set_int(p->tabs, "selected", 0));
        selected = 0;
    }
    if ((selected == LAB_SERVER_STORAGE || selected == LAB_SERVER_LIMITS) && !show_box(p, x, (int)selected)) return;
    if (selected == LAB_SERVER_OVERVIEW) show_overview(p, x);
    if (selected == LAB_SERVER_STORAGE) show_storage(p, x);
    if (selected == LAB_SERVER_LIMITS) show_limits(p, x);
    lab_place(p->tab[LAB_SERVER_USERS], p->user_actions, nodis_node_first_child(p->tab[LAB_SERVER_USERS]), s->is_admin);
    if (selected == LAB_SERVER_USERS) lab_items_show(&p->people);
    if (selected == LAB_SERVER_TOKENS) lab_items_show(&p->tokens);
}

/* what this page is about has another name then */
const char *lab_server_page_title(const lab_status *s) {
    return s && s->local ? "This computer" : lab_page_title(LAB_PAGE_SERVER);
}

/* what it is, and who one is there; as Home says it */
static void show_hero(lab_server_page *p, const lab_status *s) {
    char *text = NULL, up[48]; /* (whole: a profile's name has any length) */
    const char *profile = lab_or_none(s->profile);
    lab_str(p->hero.title, "text", s->local ? lab_server_page_title(s) : s->host);
    lab_clear(p->hero.marks);
    if (!s->local && s->is_admin) lab_mark(p->hero.marks, "admin", theme_of(p));
    if (s->local) lab_say(&text, "Profile %s · local", profile);
    else if (!s->server[0]) lab_say(&text, "Profile %s", profile); /* (not connected yet) */
    else {
        lab_format_duration((double)s->uptime_s, up, sizeof up);
        lab_say(&text, "Profile %s · %s %s · up %s · signed in as %s with %s", profile, s->server, s->version, up,
                s->user, !strcmp(s->signed_in, "none") ? "no password or token" : s->signed_in);
    }
    lab_str(p->hero.facts, "text", lab_or_none(text));
    free(text);
}

static void show(lab_server_page *p) {
    const lab_status *s = p->app->status;
    const lab_site *x = site_of(p);
    const char *why = s && s->site ? lab_or_none(s->site->error) : "";
    int is_connected = s && s->connection == LAB_CONNECTION_CONNECTED;
    if (s) show_hero(p, s);
    lab_place(p->content, p->loading, NULL, !x && !why[0]);
    lab_place(p->content, p->about, NULL, !x && why[0]);
    lab_str(p->about, "text", why);
    lab_place(p->content, p->tabs, NULL, x != NULL);
    lab_place(p->hero.buttons, p->release, NULL, is_connected && !s->local && s->is_admin && x && x->can_release);
    lab_place(p->hero.buttons, p->own_password, p->release, is_connected && !s->local && lab_may_set_password(s, s->user));
    if (!x) return;
    offer_users(p, x);
    show_tabs(p, x);
}

static void on_tab(nodis_event *ev, void *user) {
    (void)ev;
    show(user);
}

/* It is about another server now. */
static void start_anew(lab_server_page *p, const lab_status *s) {
    lab_held_set(&p->profile, lab_or_none(s->profile));
    p->changer.about = lab_or_none(p->profile); /* (held for as long as p has it) */
    p->wanted[0] = p->limit_of[0] = '\0';
    lab_str(p->users.dropdown, "value", YOURSELF);
    lab_table_reset(&p->kept.table);
    lab_table_reset(&p->people.table);
    lab_table_reset(&p->tokens.table);
    lab_check(nodis_node_set_int(p->tabs, "selected", LAB_SERVER_OVERVIEW));
    say(p, "", theme_of(p)->text_muted);
}

void lab_server_page_leave(lab_server_page *p) {
    p->wanted[0] = '\0';
    lab_str(p->users.dropdown, "value", YOURSELF);
    lab_table_show_all(&p->kept.table);
    lab_table_show_all(&p->people.table);
    lab_table_show_all(&p->tokens.table);
    lab_check(nodis_node_set_int(p->tabs, "selected", LAB_SERVER_OVERVIEW));
    if (!p->changer.waiting) say(p, "", theme_of(p)->text_muted);
    show(p);
}

void lab_server_page_show(lab_server_page *p, const lab_status *s) {
    int is_needed = !s->local && lab_blank_is_needed(s);
    lab_table_hold(&p->kept.table);
    lab_table_hold(&p->people.table);
    lab_table_hold(&p->tokens.table);
    lab_changer_show(&p->changer, s);
    if (strcmp(lab_or_none(p->profile), lab_or_none(s->profile))) start_anew(p, s);
    lab_str(p->title, "text", lab_server_page_title(s));
    if (is_needed) lab_blank_show(&p->message, s);
    lab_place(p->page, p->message.view, NULL, is_needed);
    lab_place(p->page, p->view, NULL, !is_needed);
    show(p);
    lab_changer_allow(&p->changer);
}

/* --------------------------------------------------------------- building */

static void build_head(lab_server_page *p, const nodis_theme *t) {
    nodis_node *head = lab_page_head(p->page, t);
    p->title = lab_heading(head, lab_page_title(LAB_PAGE_SERVER), t->font_title);
    lab_changer_build(&p->changer, head, 0, t);
}

static void build_hero(lab_server_page *p, const nodis_theme *t) {
    lab_hero_build(&p->hero, p->content, HERO_TITLE_MIN_WIDTH, t);
    p->own_password = lab_quiet_button(p->hero.buttons, "Change password…");
    lab_str(p->own_password, "tooltip", "Your own on this server");
    lab_on_click(p->own_password, on_own_password, p);
    lab_detach(p->own_password);
    p->release = lab_quiet_button(p->hero.buttons, "Release GPU");
    lab_str(p->release, "tooltip", "Have the server give back the memory of its GPU that no job uses now");
    lab_on_click(p->release, on_release, p);
    lab_detach(p->release);
}

/* a row over a table, with a button */
static nodis_node *build_button(lab_server_page *p, lab_server_tab tab, const char *text, nodis_handler_fn fn) {
    nodis_node *n = lab_quiet_button(lab_row(p->tab[tab], "actions"), text);
    lab_on_click(n, fn, p);
    return n;
}

static void build_limits(lab_server_page *p, const nodis_theme *t) {
    nodis_node *box = p->box[LAB_SERVER_LIMITS], *own;
    lab_num(box, "max_width", LIMITS_WIDTH);
    lab_num(box, "gap", t->spacing[5]);
    own = lab_node(box, "limits");
    lab_num(own, "gap", t->spacing[3]);
    p->limits_title = lab_heading(own, "", t->font_normal);
    p->limits_lines = lab_node(own, "lines");
    lab_num(p->limits_lines, "gap", t->spacing[2]);
    lab_setform_build(&p->limits, p->app, own, "Change a limit…", limit_at, set_limit, p,
                      "Inherit it: the user sets none of their own, and the server's value holds", t);
    own = lab_node(box, "system");
    lab_num(own, "gap", t->spacing[3]);
    lab_heading(own, "The server's own limits", t->font_normal);
    p->system_lines = lab_node(own, "lines");
    lab_num(p->system_lines, "gap", t->spacing[2]);
    lab_wrap(lab_muted(own, "They hold where neither the project nor the user has another. The server's configuration "
                            "file sets them.", t));
}

static void build_choice(lab_server_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->of_user, "of"));
    lab_str(p->of_user, "direction", "row");
    lab_str(p->of_user, "align", "center");
    lab_num(p->of_user, "gap", t->spacing[2]);
    lab_muted(p->of_user, "User", t);
    p->users.dropdown = lab_node(p->of_user, "dropdown");
    lab_num(p->users.dropdown, "width", USER_WIDTH);
    lab_str(lab_node(p->users.dropdown, "option"), "text", YOURSELF);
    lab_str(p->users.dropdown, "value", YOURSELF);
    lab_check(nodis_node_add_handler(p->users.dropdown, NODIS_EVENT_TYPE_CHANGE, on_user, p));
}

static void build_tabs(lab_server_page *p, const nodis_theme *t) {
    static const char *const titles[LAB_SERVER_TABS] = {"Overview", "Storage", "Limits", "Users", "Tokens"};
    int i;
    lab_check(nodis_node_create(&p->tabs, "tabs"));
    for (i = 0; i < LAB_SERVER_TABS; i++) {
        p->tab[i] = lab_node(p->tabs, "tab");
        lab_str(p->tab[i], "title", titles[i]);
        lab_num(p->tab[i], "gap", t->spacing[3]);
        if (i == LAB_SERVER_STORAGE || i == LAB_SERVER_LIMITS) p->box[i] = lab_node(p->tab[i], "box");
    }
    p->cards = lab_cards(p->tab[LAB_SERVER_OVERVIEW], t);
    p->wide = lab_node(p->tab[LAB_SERVER_OVERVIEW], "wide");
    lab_num(p->tab[LAB_SERVER_OVERVIEW], "gap", t->spacing[4]);
    lab_num(p->box[LAB_SERVER_STORAGE], "gap", t->spacing[4]);
    p->kinds = lab_node(p->box[LAB_SERVER_STORAGE], "kinds");
    lab_num(p->kinds, "gap", t->spacing[2]);
    lab_num(p->kinds, "max_width", LIMITS_WIDTH);
    lab_items_build(&p->kept, LAB_ITEMS_KEPT, &p->changer, p->box[LAB_SERVER_STORAGE]);
    build_limits(p, t);
    p->new_user = build_button(p, LAB_SERVER_USERS, "New user…", on_new_user);
    p->user_actions = nodis_node_parent(p->new_user);
    lab_items_build(&p->people, LAB_ITEMS_USERS, &p->changer, p->tab[LAB_SERVER_USERS]);
    p->people.open_user = open_user;
    p->people.open_password = open_password;
    p->new_token = build_button(p, LAB_SERVER_TOKENS, "New token…", on_new_token);
    lab_items_build(&p->tokens, LAB_ITEMS_TOKENS, &p->changer, p->tab[LAB_SERVER_TOKENS]);
    lab_check(nodis_node_add_handler(p->tabs, NODIS_EVENT_TYPE_CHANGE, on_tab, p));
}

void lab_server_page_build(lab_server_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    p->changer.app = app;
    p->changer.page = p;
    p->changer.about = ""; /* (the profile's, from start_anew on: its text moves) */
    p->changer.known = known;
    p->changer.allow = allow_changes;
    lab_clear(page); /* the title it had before */
    build_head(p, t);
    p->view = lab_node(page, "scroll");
    lab_num(p->view, "grow", 1);
    p->content = lab_page_content(p->view, t);
    build_hero(p, t);
    lab_check(nodis_node_create(&p->about, "label"));
    lab_wrap(p->about);
    p->loading = lab_loading("Asking the server", t);
    p->asking = lab_loading("Asking the server", t);
    build_choice(p, t);
    build_tabs(p, t);
    lab_blank_build(&p->message, app, t, "", "", "What it is comes with its answer.");
}

void lab_server_page_free(lab_server_page *p) {
    int i;
    lab_items_free(&p->kept);
    lab_items_free(&p->people);
    lab_items_free(&p->tokens);
    lab_setform_free(&p->limits);
    lab_server_forms_free(&p->forms);
    lab_detach(p->of_user);
    nodis_node_free(p->of_user);
    lab_chooser_free(&p->users);
    for (i = 0; i < LAB_SERVER_TABS; i++) {
        if (p->box[i] && !nodis_node_parent(p->box[i])) nodis_node_free(p->box[i]);
        if (!nodis_node_parent(p->tab[i])) nodis_node_free(p->tab[i]);
    }
    if (!nodis_node_parent(p->user_actions)) nodis_node_free(p->user_actions);
    nodis_node_free(p->asking);
    nodis_node_free(p->loading);
    nodis_node_free(p->about);
    nodis_node_free(p->tabs);
    nodis_node_free(p->own_password);
    nodis_node_free(p->release);
    lab_changer_free(&p->changer);
    nodis_node_free(p->view);
    lab_blank_free(&p->message);
}
