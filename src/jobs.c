/* jobs.c — the Jobs page. It shows one of these:
 *
 *   the list    the jobs of the current project or of all, as `neuromz jobs list`, and its batches, as `batch list`,
 *               each in a tab, and what can be done with them (items.c)
 *   a job       all about the one that was chosen, there or on another page (job.c)
 *   a plan      the stages of a model's plan while they run, as `jobs wait MODEL` (plan.c)
 *   a message   for this computer, which has no jobs, and while there is no connection
 *
 * What shows is what the backend follows: leaving it ends the watching, and nothing else. */
#include "jobs.h"

#include "app.h"
#include "backend/text.h"
#include "backend/memory.h"
#include "backend/rights.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCOPE_WIDTH 170
#define TAG_WIDTH 170
#define BATCH_WIDTH 230

enum { TAB_JOBS = 0, TAB_BATCHES };

static const char *const scopes[] = {"This project", "All projects"};
#define ALL_TAGS "All tags"
#define ALL_BATCHES "All batches"

static void say(lab_jobs_page *p, const char *text) {
    lab_changer_say(&p->changer, text, nodis_window_theme(p->app->win)->text_muted);
}

static void show_tabs(lab_jobs_page *p, const lab_jobs *j);
static void on_filter(nodis_event *ev, void *user);
static void on_tab(nodis_event *ev, void *user);
static void open_batch(void *page, const char *id);

/* the jobs of the project in use; NULL: they are not known now */
static const lab_details *known(void *page) {
    lab_jobs_page *p = page;
    const lab_status *s = p->app->status;
    const lab_jobs *j = s && s->connection == LAB_CONNECTION_CONNECTED ? s->jobs : NULL;
    if (!j || j->error) return NULL;
    snprintf(p->list.name, sizeof p->list.name, "%s", j->project);
    snprintf(p->list.role, sizeof p->list.role, "%s", s->role);
    p->list.jobs = p->is_picking ? p->picked : j->all;
    p->list.job_count = p->is_picking ? p->picked_count : j->count;
    p->list.batches = j->batches;
    p->list.batch_count = j->batch_count;
    return &p->list;
}

static void allow_changes(void *page, int allowed) {
    lab_jobs_page *p = page;
    lab_enable(p->prune, allowed);
    lab_enable(p->new_batch, allowed);
    lab_items_enable(&p->items, allowed);
    lab_items_enable(&p->batch_items, allowed);
}

/* ------------------------------------------------------ which jobs show */

/* what is chosen there; NULL: all */
static const char *chosen(const lab_chooser *c, const char *all) {
    const char *value = "";
    nodis_node_get_string(c->dropdown, "value", &value);
    return strcmp(value, all) ? value : NULL;
}

/* (a name in the list is the id and the label: "b3  monthly") */
static int is_batch(const char *id, const char *name) {
    size_t n = strcspn(name, " ");
    return strlen(id) == n && !strncmp(id, name, n);
}

/* the next of a job's tags at *at ("a,b,c"): 1 = one is in *tag and *n */
static int next_tag(const char **at, const char **tag, size_t *n) {
    if (!*at || !**at) return 0;
    *tag = *at;
    *n = strcspn(*at, ",");
    *at += *n + ((*at)[*n] == ',');
    return 1;
}

static int has_tag(const lab_job *j, const char *tag) {
    const char *at = j->tags, *one;
    size_t n;
    while (next_tag(&at, &one, &n))
        if (n == strlen(tag) && !strncmp(one, tag, n)) return 1;
    return 0;
}

static void pick(lab_jobs_page *p, const lab_jobs *all) {
    const char *tag = chosen(&p->tags, ALL_TAGS), *batch = chosen(&p->batches, ALL_BATCHES);
    lab_job *more;
    size_t i;
    while (p->picked_count) lab_job_let_go(&p->picked[--p->picked_count]);
    p->is_picking = tag || batch;
    if (!p->is_picking) return;
    more = realloc(p->picked, (all->count + 1) * sizeof *more);
    if (!more) {
        lab_check(NODIS_ERR_NOMEM);
        return;
    }
    p->picked = more;
    for (i = 0; i < all->count; i++)
        if ((!tag || has_tag(&all->all[i], tag)) && (!batch || is_batch(all->all[i].batch, batch))) {
            p->picked[p->picked_count] = all->all[i];
            lab_job_hold(&p->picked[p->picked_count++]);
        }
}

static int offers(const lab_command *names, const char *name) { return lab_command_find(names, name) < names->count; }

/* There are others to choose now. What was chosen, and is there no more, is not any longer. */
static void offer(lab_jobs_page *p, lab_chooser *c, lab_command *names, const char *all) {
    const char *value = chosen(c, all);
    int is_gone = value && !offers(names, value);
    lab_place(p->filters, c->dropdown, c == &p->tags ? p->batches.dropdown : NULL, names->count > 0);
    lab_chooser_offer(c, names);
    if (is_gone) lab_str(c->dropdown, "value", all);
}

static void add_batch(lab_command *names, const char *id, const char *label) {
    char *name = NULL; /* (whole: a label has any length) */
    label = lab_or_none(label);
    if (lab_say(&name, "%s%s%s", id, label[0] ? "  " : "", label)) names->is_broken = 1;
    else if (!offers(names, name)) lab_command_add(names, name, LAB_PART_NONE);
    free(name);
}

static void offer_filters(lab_jobs_page *p, const lab_jobs *j) {
    lab_command tags = {0}, batches = {0};
    lab_text one = {0};
    size_t i, n;
    for (i = 0; i < j->batch_count; i++) add_batch(&batches, j->batches[i].id, j->batches[i].label);
    for (i = 0; i < j->count; i++) {
        const lab_job *x = &j->all[i];
        const char *at = x->tags, *tag;
        while (next_tag(&at, &tag, &n)) {
            one.n = 0;
            lab_text_add(&one, tag, n);
            if (!one.is_broken && !offers(&tags, lab_text_of(&one)))
                lab_command_add(&tags, lab_text_of(&one), LAB_PART_NONE);
        }
        if (x->batch[0] && strcmp(x->project, j->project)) add_batch(&batches, x->batch, "");
    }
    lab_text_free(&one);
    offer(p, &p->batches, &batches, ALL_BATCHES);
    offer(p, &p->tags, &tags, ALL_TAGS);
}

static void forget_filters(lab_jobs_page *p) {
    lab_str(p->tags.dropdown, "value", ALL_TAGS);
    lab_str(p->batches.dropdown, "value", ALL_BATCHES);
}

static void on_prune(nodis_event *ev, void *user) {
    lab_jobs_page *p = user;
    const char *tag = chosen(&p->tags, ALL_TAGS);
    (void)ev;
    if (!p->changer.waiting) lab_prune_open(&p->pruning, &p->changer, tag ? tag : "", p->is_everywhere);
}

/* The new one is in the tab of the batches. */
static void on_made(void *page) {
    lab_jobs_page *p = page;
    lab_check(nodis_node_set_int(nodis_node_parent(p->tab[0]), "selected", TAB_BATCHES));
    if (known(p)) show_tabs(p, p->app->status->jobs);
    lab_table_focus(&p->batch_items.table, p->app->status->made);
}

static void on_new_batch(nodis_event *ev, void *user) {
    lab_jobs_page *p = user;
    (void)ev;
    p->making.made = on_made;
    if (!p->changer.waiting) lab_new_batch_open(&p->making, &p->changer);
}

/* The server is asked for the list: that shows in its place. */
static void show_loading(lab_jobs_page *p, int is_loading) {
    lab_place(p->content, p->about, nodis_node_first_child(p->content), !is_loading);
    lab_place(p->content, p->loading, NULL, is_loading);
}

/* --------------------------------------------------------------- building */

static void build_head(lab_jobs_page *p, const nodis_theme *t) {
    p->head = lab_page_head(p->page, t);
    lab_heading(p->head, lab_page_title(LAB_PAGE_JOBS), t->font_title);
    lab_changer_build(&p->changer, p->head, 0, t);
    p->prune = lab_quiet_button(p->head, "Prune…");
    lab_str(p->prune, "tooltip", "Delete jobs that have finished");
    lab_on_click(p->prune, on_prune, p);
    lab_detach(p->prune);
    p->new_batch = lab_quiet_button(p->head, "New batch…");
    lab_str(p->new_batch, "tooltip", "Make a batch, to put jobs into it");
    lab_on_click(p->new_batch, on_new_batch, p);
    lab_detach(p->new_batch);
}

static nodis_node *build_filter(lab_jobs_page *p, const char *all, double width) {
    nodis_node *n = lab_node(p->filters, "dropdown");
    lab_num(n, "width", width);
    lab_str(lab_node(n, "option"), "text", all);
    lab_str(n, "value", all);
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_filter, p));
    return n;
}

static void build_tabs(lab_jobs_page *p, const nodis_theme *t) {
    nodis_node *tabs = lab_node(p->known, "tabs");
    p->tab[TAB_JOBS] = lab_node(tabs, "tab");
    p->tab[TAB_BATCHES] = lab_node(tabs, "tab");
    lab_num(p->tab[TAB_JOBS], "gap", t->spacing[3]);
    p->filters = lab_row(p->tab[TAB_JOBS], "filters");
    lab_check(nodis_node_set_bool(p->filters, "flex_wrap", 1));
    lab_num(p->filters, "gap", t->spacing[2]);
    p->scope = build_filter(p, scopes[0], SCOPE_WIDTH);
    lab_str(lab_node(p->scope, "option"), "text", scopes[1]);
    p->tags.dropdown = build_filter(p, ALL_TAGS, TAG_WIDTH);
    p->batches.dropdown = build_filter(p, ALL_BATCHES, BATCH_WIDTH);
    lab_detach(p->tags.dropdown);
    lab_detach(p->batches.dropdown);
    lab_items_build(&p->items, LAB_ITEMS_QUEUE, &p->changer, p->tab[TAB_JOBS]);
    lab_items_build(&p->batch_items, LAB_ITEMS_BATCHES, &p->changer, p->tab[TAB_BATCHES]);
    p->batch_items.open_batch = open_batch;
    lab_check(nodis_node_add_handler(tabs, NODIS_EVENT_TYPE_CHANGE, on_tab, p));
}

static void build_list(lab_jobs_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_page_content(p->list_view, t);
    lab_num(p->content, "gap", t->spacing[3]);
    p->about = lab_paragraph(p->content, "", t->text_muted);
    p->loading = lab_loading("Loading the jobs", t);
    p->known = lab_node(p->content, "known");
    build_tabs(p, t);
    lab_detach(p->known);
    show_loading(p, 1);
}

static void build_all(lab_jobs_page *p, struct lab_app *app, const nodis_theme *t) {
    nodis_node *page = p->page;
    p->is_built = 1;
    p->changer.app = app;
    p->changer.page = p;
    p->changer.about = p->project;
    p->changer.known = known;
    p->changer.allow = allow_changes;
    lab_clear(page); /* the title it had before */
    build_head(p, t);
    build_list(p, t);
    lab_blank_build(&p->message, app, t, "This computer has no jobs",
                      "Jobs are what a server works on, one after the other. To see them, switch to a profile that has "
                      "one.",
                      "The jobs come with its answer.");
    lab_job_view_build(&p->one, app, t);
    lab_plan_view_build(&p->plan, app, t);
}

void lab_jobs_page_build(lab_jobs_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    build_all(p, app, t);
}

void lab_jobs_page_free(lab_jobs_page *p) {
    if (!p->is_built) return;
    lab_items_free(&p->items);
    lab_items_free(&p->batch_items);
    nodis_node_free(p->tags.dropdown);
    nodis_node_free(p->batches.dropdown);
    lab_chooser_free(&p->tags);
    lab_chooser_free(&p->batches);
    lab_jobs_free_all(p->picked, p->picked_count);
    lab_prune_free(&p->pruning);
    nodis_node_free(p->prune);
    nodis_node_free(p->new_batch);
    nodis_node_free(p->known);
    nodis_node_free(p->about);
    nodis_node_free(p->loading);
    lab_changer_free(&p->changer);
    nodis_node_free(p->head);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_job_view_free(&p->one);
    lab_plan_view_free(&p->plan);
    p->is_built = 0;
}

/* All that it has made is freed; whose jobs it showed stays, so that what is opened when it is built again stays open. */
static void free_all(lab_jobs_page *p) {
    struct lab_app *app = p->app;
    nodis_node *page = p->page;
    const char *profile = p->profile; /* (held: it goes on holding it) */
    char project[sizeof p->project];
    size_t sorts[2] = {p->items.table.sort, p->batch_items.table.sort};
    int descending[2] = {p->items.table.is_descending, p->batch_items.table.is_descending};
    p->profile = NULL;
    memcpy(project, p->project, sizeof project);
    lab_jobs_page_free(p);
    lab_clear(page);
    memset(p, 0, sizeof *p);
    p->app = app;
    p->page = page;
    p->profile = profile;
    memcpy(p->project, project, sizeof project);
    p->items.table.sort = sorts[0]; /* (only these two stay: the tables are sorted so when it is built again) */
    p->items.table.is_descending = descending[0];
    p->batch_items.table.sort = sorts[1];
    p->batch_items.table.is_descending = descending[1];
    p->is_freed = 1;
    lab_give_back_memory();
}

static int is_waiting(const lab_jobs_page *p) { return p->changer.waiting || p->one.changer.waiting; }

void lab_jobs_page_left(lab_jobs_page *p) {
    if (p->is_built && !is_waiting(p)) free_all(p); /* (else once that has ended) */
}

void lab_jobs_page_enter(lab_jobs_page *p) {
    size_t sorts[2] = {p->items.table.sort, p->batch_items.table.sort};
    int descending[2] = {p->items.table.is_descending, p->batch_items.table.is_descending};
    if (p->is_built) return;
    build_all(p, p->app, nodis_window_theme(p->app->win));
    if (p->is_freed) { /* sorted as it was */
        lab_table_sort_by(&p->items.table, sorts[0], descending[0]);
        lab_table_sort_by(&p->batch_items.table, sorts[1], descending[1]);
    }
    if (p->app->status) lab_jobs_page_show(p, p->app->status); /* (what is known shows at once) */
}

/* ---------------------------------------------------------------- showing */

/* "The jobs of the project music", and of the batch that is chosen what `batch show` says */
/* (whole, into out) */
static void describe(const lab_jobs_page *p, const lab_jobs *j, lab_text *out) {
    const char *batch = chosen(&p->batches, ALL_BATCHES);
    char jobs[160], done[32], total[32];
    size_t i = 0;
    while (batch && i < j->batch_count && !is_batch(j->batches[i].id, batch)) i++;
    if (batch && i < j->batch_count) {
        const lab_batch *b = &j->batches[i];
        const char *label = lab_or_none(b->label);
        lab_batch_jobs(b, jobs, sizeof jobs);
        lab_format_count(b->done, done, sizeof done);
        lab_format_count(b->total, total, sizeof total);
        lab_text_say(out, "The batch %s%s%s: %s · jobs %s · %s of %s%s mini-batches · owner %s", b->id,
                     label[0] ? " " : "", label, b->state, jobs, done, total, b->is_open ? "+" : "", b->owner);
    } else if (j->is_everywhere) {
        lab_text_say(out, "The jobs of all projects that you see");
    } else {
        lab_text_say(out, "The jobs of the project %s", j->project);
    }
}

/* the tab that is in front, and what it is about; the other is shown when it is chosen */
static void show_tabs(lab_jobs_page *p, const lab_jobs *j) {
    int64_t selected = 0;
    lab_text text = {0};
    lab_table_title(p->tab[TAB_JOBS], "Jobs", j->count);
    lab_table_title(p->tab[TAB_BATCHES], "Batches", j->batch_count);
    nodis_node_get_int(nodis_node_parent(p->tab[0]), "selected", &selected);
    if (selected == TAB_BATCHES) lab_text_say(&text, "The batches of the project %s", j->project);
    else describe(p, j, &text);
    lab_str(p->about, "text", text.is_broken ? "" : lab_text_of(&text));
    lab_text_free(&text);
    lab_items_show(selected == TAB_BATCHES ? &p->batch_items : &p->items);
}

static void show_list(lab_jobs_page *p, const lab_status *s) {
    const lab_jobs *j = s->jobs;
    if (!j || j->is_everywhere != p->is_everywhere) return;
    show_loading(p, 0);
    lab_place(p->content, p->known, NULL, !j->error);
    if (j->error) {
        lab_str(p->about, "text", j->error);
        return;
    }
    offer_filters(p, j);
    pick(p, j);
    lab_table_hide(&p->items.table, LAB_JOB_PROJECT, !j->is_everywhere);
    show_tabs(p, j);
}

static nodis_node *view_for(const lab_jobs_page *p, const lab_status *s) {
    if (lab_blank_is_needed(s)) return p->message.view;
    if (p->plan.wanted.model[0]) return p->plan.view;
    return p->one.id[0] ? p->one.view : p->list_view;
}

/* Put the view that is right now in the page. */
static void choose_view(lab_jobs_page *p, const lab_status *s) {
    nodis_node *view = view_for(p, s);
    if (nodis_node_parent(view)) return;
    lab_detach(p->list_view);
    lab_detach(p->one.view);
    lab_detach(p->plan.view);
    lab_detach(p->message.view);
    lab_place(p->page, p->head, NULL, view == p->list_view || view == p->message.view);
    lab_attach(p->page, view);
}

/* What is open is another view now: have it read, and show what is known of it. */
static void show_open(lab_jobs_page *p) {
    const lab_status *s = p->app->status;
    lab_app_follow(p->app);
    lab_job_view_show(&p->one, s);
    lab_plan_view_show(&p->plan, s);
    if (view_for(p, s) == p->list_view) show_list(p, s);
    choose_view(p, s);
}

/* Another choice, over the jobs. */
static void choose_scope(lab_jobs_page *p, int is_everywhere) {
    const lab_status *s = p->app->status;
    if (is_everywhere != p->is_everywhere) { /* (the server is asked) */
        p->is_everywhere = is_everywhere;
        lab_table_hold(&p->items.table);
        lab_place(p->content, p->known, NULL, 0);
        show_loading(p, 1);
        lab_app_follow(p->app);
    }
    if (s && s->jobs && view_for(p, s) == p->list_view) show_list(p, s);
}

static void on_filter(nodis_event *ev, void *user) {
    lab_jobs_page *p = user;
    const char *scope = "";
    (void)ev;
    nodis_node_get_string(p->scope, "value", &scope);
    p->items.table.page = 0;
    choose_scope(p, !strcmp(scope, scopes[1]));
}

static void on_tab(nodis_event *ev, void *user) {
    lab_jobs_page *p = user;
    const lab_details *d = known(p);
    (void)ev;
    if (d) show_tabs(p, p->app->status->jobs);
}

/* The batch was clicked: its jobs show, as with `batch show`. */
static void open_batch(void *page, const char *id) {
    lab_jobs_page *p = page;
    size_t i = 0;
    while (i < p->batches.names.count && !is_batch(id, p->batches.names.args[i])) i++;
    if (i == p->batches.names.count) return;
    lab_table_show_all(&p->items.table);
    lab_str(p->tags.dropdown, "value", ALL_TAGS);
    lab_str(p->batches.dropdown, "value", p->batches.names.args[i]);
    lab_check(nodis_node_set_int(nodis_node_parent(p->tab[0]), "selected", TAB_JOBS));
    choose_scope(p, p->is_everywhere);
    nodis_node_focus(p->batches.dropdown);
}

/* It shows the jobs of another project now. */
static void start_anew(lab_jobs_page *p) {
    lab_job_view_open(&p->one, "");
    lab_plan_view_open(&p->plan, NULL, "");
    p->is_everywhere = 0;
    lab_str(p->scope, "value", scopes[0]);
    forget_filters(p);
    lab_app_follow(p->app);
    lab_table_reset(&p->items.table);
    lab_table_reset(&p->batch_items.table);
    lab_place(p->content, p->known, NULL, 0);
    show_loading(p, 1);
    say(p, "");
}

/* s is about another project. (Which one is not known without a connection: when that comes back, all is as before.) */
static int is_other(const lab_jobs_page *p, const lab_status *s) {
    return strcmp(lab_or_none(p->profile), lab_or_none(s->profile)) ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
}

/* who may add to one of the projects may have jobs there to delete */
static int may_prune(const lab_status *s) {
    size_t i;
    if (lab_may_add(s->role)) return 1;
    for (i = 0; s->jobs && i < s->jobs->count; i++)
        if (lab_may_add(s->jobs->all[i].role)) return 1;
    return 0;
}

void lab_jobs_page_show(lab_jobs_page *p, const lab_status *s) {
    int is_connected = !lab_blank_is_needed(s);
    if (!p->is_built) return;
    if (p->app->pages.current != LAB_PAGE_JOBS) { /* left while a change went on: freed once that has ended */
        lab_jobs_page_left(p);
        if (!p->is_built) return;
    }
    lab_table_hold(&p->items.table);
    lab_table_hold(&p->batch_items.table);
    lab_changer_show(&p->changer, s);
    if (is_other(p, s)) {
        lab_held_set(&p->profile, lab_or_none(s->profile));
        snprintf(p->project, sizeof p->project, "%s", s->role_project);
        start_anew(p);
    }
    lab_place(p->head, p->prune, NULL, is_connected && may_prune(s));
    lab_place(p->head, p->new_batch, p->prune, is_connected && lab_may_add(s->role));
    if (!is_connected) lab_blank_show(&p->message, s);
    else if (view_for(p, s) == p->list_view) show_list(p, s);
    lab_changer_allow(&p->changer);
    lab_job_view_show(&p->one, s);
    lab_plan_view_show(&p->plan, s);
    choose_view(p, s);
}

void lab_jobs_page_wants(const lab_jobs_page *p, lab_jobs_wanted *out) {
    *out = p->plan.wanted;
    out->list = !out->model[0]; /* (not under the plan monitor: the last one stays until the list shows again) */
    out->everywhere = p->is_everywhere;
    if (!out->model[0]) snprintf(out->job, sizeof out->job, "%s", p->one.id);
}

/* -------------------------------------------------------- what is opened */

void lab_jobs_page_open(lab_jobs_page *p, const char *id) {
    say(p, "");
    lab_plan_view_open(&p->plan, NULL, "");
    lab_job_view_open(&p->one, id);
    show_open(p);
    nodis_node_focus(p->one.back); /* (the row that had it is gone; an open dialog keeps it) */
}

void lab_jobs_page_open_plan(lab_jobs_page *p, const lab_jobs_wanted *w) {
    say(p, "");
    if (!w->batch[0]) lab_job_view_open(&p->one, ""); /* (it is opened from a model, not from a job) */
    lab_plan_view_open(&p->plan, w, p->one.id);
    show_open(p);
    nodis_node_focus(p->plan.back);
}

void lab_jobs_page_close_plan(lab_jobs_page *p) {
    lab_plan_view_open(&p->plan, NULL, "");
    show_open(p);
    nodis_node_focus(p->one.back);
}

static void go_back(lab_jobs_page *p) {
    lab_job_view_open(&p->one, "");
    lab_plan_view_open(&p->plan, NULL, "");
    show_open(p);
}

void lab_jobs_page_leave(lab_jobs_page *p) {
    if (!p->is_built) return; /* (it is built anew when it shows) */
    if (p->one.id[0] || p->plan.wanted.model[0]) {
        say(p, "");
        go_back(p);
    }
    forget_filters(p);
    lab_str(p->scope, "value", scopes[0]);
    lab_table_show_all(&p->items.table);
    lab_table_show_all(&p->batch_items.table);
    lab_check(nodis_node_set_int(nodis_node_parent(p->tab[0]), "selected", TAB_JOBS));
    choose_scope(p, 0);
}

void lab_jobs_page_close(lab_jobs_page *p, const char *notice) {
    char id[sizeof p->one.id];
    snprintf(id, sizeof id, "%s", p->one.id);
    lab_changer_say(&p->changer, notice, nodis_window_theme(p->app->win)->success_text);
    go_back(p);
    lab_table_focus(&p->items.table, id);
}
