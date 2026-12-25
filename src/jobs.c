/* jobs.c — the Jobs page. It shows one of these:
 *
 *   the list    the jobs of the current project, as `neuromz jobs list`, and what can be done with them (items.c)
 *   a job       all about the one that was chosen, there or on another page (job.c)
 *   a plan      the stages of a model's plan while they run, as `jobs wait MODEL` (plan.c)
 *   a message   for this computer, which has no jobs, and while there is no connection
 *
 * What shows is what the backend follows: leaving it ends the watching, and nothing else. */
#include "jobs.h"

#include "app.h"
#include "backend/rights.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void say(lab_jobs_page *p, const char *text) {
    lab_changer_say(&p->changer, text, nodis_window_theme(p->app->win)->text_muted);
}

/* the jobs of the project in use; NULL: they are not known now */
static const lab_details *known(void *page) {
    lab_jobs_page *p = page;
    const lab_status *s = p->app->status;
    const lab_jobs *j = s && s->connection == LAB_CONNECTION_CONNECTED ? s->jobs : NULL;
    if (!j || j->error[0]) return NULL;
    snprintf(p->list.name, sizeof p->list.name, "%s", j->project);
    snprintf(p->list.role, sizeof p->list.role, "%s", s->role);
    p->list.jobs = j->all;
    p->list.job_count = j->count;
    return &p->list;
}

static void allow_changes(void *page, int allowed) {
    lab_jobs_page *p = page;
    lab_enable(p->prune, allowed);
    lab_items_enable(&p->items, allowed);
}

static void on_prune(nodis_event *ev, void *user) {
    lab_jobs_page *p = user;
    (void)ev;
    if (!p->changer.waiting) lab_prune_open(&p->pruning, &p->changer);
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
    p->prune = lab_quiet_button(p->head, "Prune…", t);
    lab_str(p->prune, "tooltip", "Delete jobs that have finished");
    lab_on_click(p->prune, on_prune, p);
    lab_detach(p->prune);
}

static void build_list(lab_jobs_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_page_content(p->list_view, t);
    lab_num(p->content, "gap", t->spacing[3]);
    p->about = lab_paragraph(p->content, "", t->text_muted);
    p->loading = lab_loading("Loading the jobs", t);
    p->known = lab_node(p->content, "known");
    lab_items_build(&p->items, LAB_ITEMS_QUEUE, &p->changer, p->known, t);
    lab_detach(p->known);
    show_loading(p, 1);
}

void lab_jobs_page_build(lab_jobs_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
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

void lab_jobs_page_free(lab_jobs_page *p) {
    lab_items_free(&p->items);
    nodis_node_free(p->prune);
    nodis_node_free(p->known);
    nodis_node_free(p->about);
    nodis_node_free(p->loading);
    lab_changer_free(&p->changer);
    nodis_node_free(p->head);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_job_view_free(&p->one);
    lab_plan_view_free(&p->plan);
}

/* ---------------------------------------------------------------- showing */

static void show_list(lab_jobs_page *p, const lab_status *s) {
    char text[1300];
    if (!s->jobs) return;
    if (s->jobs->error[0]) snprintf(text, sizeof text, "%s", s->jobs->error);
    else snprintf(text, sizeof text, "The jobs of the project %s", s->jobs->project);
    show_loading(p, 0);
    lab_str(p->about, "text", text);
    lab_place(p->content, p->known, NULL, !s->jobs->error[0]);
    lab_items_show(&p->items);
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

/* It shows the jobs of another project now. */
static void start_anew(lab_jobs_page *p) {
    lab_job_view_open(&p->one, "");
    lab_plan_view_open(&p->plan, NULL, "");
    lab_app_follow(p->app);
    lab_table_reset(&p->items.table);
    lab_place(p->content, p->known, NULL, 0);
    show_loading(p, 1);
    say(p, "");
}

/* s is about another project. (Which one is not known without a connection: when that comes back, all is as before.) */
static int is_other(const lab_jobs_page *p, const lab_status *s) {
    return strcmp(p->profile, s->profile) ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
}

void lab_jobs_page_show(lab_jobs_page *p, const lab_status *s) {
    lab_table_hold(&p->items.table);
    lab_changer_show(&p->changer, s);
    if (is_other(p, s)) {
        snprintf(p->profile, sizeof p->profile, "%s", s->profile);
        snprintf(p->project, sizeof p->project, "%s", s->role_project);
        start_anew(p);
    }
    lab_place(p->head, p->prune, NULL, !lab_blank_is_needed(s) && lab_may_add(s->role));
    if (lab_blank_is_needed(s)) lab_blank_show(&p->message, s);
    else if (view_for(p, s) == p->list_view) show_list(p, s);
    lab_changer_allow(&p->changer);
    lab_job_view_show(&p->one, s);
    lab_plan_view_show(&p->plan, s);
    choose_view(p, s);
}

void lab_jobs_page_wants(const lab_jobs_page *p, lab_jobs_wanted *out) {
    *out = p->plan.wanted;
    out->list = 1;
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
    if (p->one.id[0] || p->plan.wanted.model[0]) {
        say(p, "");
        go_back(p);
    }
    lab_table_show_all(&p->items.table);
}

void lab_jobs_page_close(lab_jobs_page *p, const char *notice) {
    char id[sizeof p->one.id];
    snprintf(id, sizeof id, "%s", p->one.id);
    lab_changer_say(&p->changer, notice, nodis_window_theme(p->app->win)->success);
    go_back(p);
    lab_table_focus(&p->items.table, id);
}
