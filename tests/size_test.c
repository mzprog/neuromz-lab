/* size_test.c — the window at its least size: every page, with the side menu expanded and collapsed, in every state of
 * the connection, shows all that is on it. One scenario of those at the end, as connect_test.
 *
 *   size_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "backend/text.h"
#include "shown.h"

#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come */
/* as long as a name can be */
#define LONG_NAME "a-profile-with-a-name-that-is-as-long-as-a-name-of-one-can-be-1"

#define LONG_MODEL "a-model-with-a-name-so-long-that-its-versions" /* (NAME@LABEL has 64 at most, too) */
#define LONG_LABEL "have-the-longest-1"
#define LONG_PROJECT "a-project-with-a-name-that-is-as-long-as-a-name-of-one-can-be-12"

/* ------------------------------------------------- a low display, or one with another scale */

static float display_scale = 1;
static int display_height = 768;
#ifndef _WIN32
/* in the place of SDL's, which say so much for the display that is none */
float SDL_GetWindowDisplayScale(SDL_Window *window) { return (void)window, display_scale; }
bool SDL_GetDisplayUsableBounds(SDL_DisplayID display, SDL_Rect *area) {
    const SDL_Rect all = {0, 0, 1024, display_height};
    (void)display;
    *area = all;
    return true;
}
#endif
/* what Lab's window has: so many of its pixels are one of the layout's */
static double scale(void) {
    float now = 0;
    CHECK(nodis_window_scale(app->win, &now) == NODIS_OK && now == display_scale);
    return now;
}

/* ----------------------------------------------------------------- checks */

static int overlap(nodis_rect a, nodis_rect b) {
    return a.x + a.w > b.x + 1 && b.x + b.w > a.x + 1 && a.y + a.h > b.y + 1 && b.y + b.h > a.y + 1;
}

static int is_in(nodis_rect in, nodis_rect r, int scrolls) {
    return r.x >= in.x - 1 && r.x + r.w <= in.x + in.w + 1 &&
           (scrolls || (r.y >= in.y - 1 && r.y + r.h <= in.y + in.h + 1));
}

static void complain(const char *what, const nodis_node *n, nodis_rect r, nodis_rect other) {
    fprintf(stderr, "  %s: %s %s: %g,%g %gx%g, and %g,%g %gx%g\n", what, nodis_node_tag(n), texts(n), r.x, r.y, r.w,
            r.h, other.x, other.y, other.w, other.h);
}

/* It is a tab that is not in front: it keeps the place that it had when it was. */
static int is_behind(nodis_node *n) {
    int64_t selected = 0;
    if (strcmp(nodis_node_tag(n), "tab")) return 0;
    nodis_node_get_int(nodis_node_parent(n), "selected", &selected);
    while ((n = nodis_node_prev_sibling(n)) != NULL) selected--;
    return selected != 0;
}

/* Nothing in n is outside it (what is higher than a scroll is not cut), and nothing covers what is beside it. */
static void check_inside(const nodis_node *n) {
    nodis_rect in = nodis_node_rect(n);
    int scrolls = !strcmp(nodis_node_tag(n), "scroll");
    nodis_node *k, *other;
    if (!strcmp(nodis_node_tag(n), "table")) check_fit((nodis_node *)n);
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k)) {
        nodis_rect r = nodis_node_rect(k);
        if (k == app->topbar.dot || r.w <= 0 || r.h <= 0 || is_behind(k)) continue; /* (the dot lies on the avatar) */
        if (is_hidden_cell(k)) continue;
        CHECK(is_in(in, r, scrolls));
        if (!is_in(in, r, scrolls)) complain("it is cut", k, r, in);
        for (other = nodis_node_next_sibling(k); other; other = nodis_node_next_sibling(other)) {
            nodis_rect o = nodis_node_rect(other);
            if (other == app->topbar.dot || o.w <= 0 || o.h <= 0 || is_behind(other) || !overlap(r, o)) continue;
            if (is_hidden_cell(other)) continue;
            CHECK(!"it covers what is beside it");
            complain("they overlap", k, r, o);
        }
        check_inside(k);
    }
}

/* ------------------------------------------------------------------ steps */

static double least_w, least_h;

/* as small as the user can: a pixel is asked for */
static void shrink(void) {
    lab_app_min_size(app, &least_w, &least_h);
    resize_window(1, 1);
}
static int is_least(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win));
    double k = scale();
    return least_w > 0 && fabs(root.w - ceil(k * least_w)) <= k && fabs(root.h - ceil(k * least_h)) <= k;
}

/* the pages in turn, first beside the whole side menu, then beside the narrow one */
static int page;
static void look_at_all(void) {
    check_inside(nodis_window_root(app->win));
    if (page % LAB_PAGE_COUNT != LAB_PAGE_HOME || app->status->connection == LAB_CONNECTION_CONNECTED) check_page_top();
    CHECK(is_least());
    page++;
    if (page == LAB_PAGE_COUNT) lab_sidemenu_collapse(&app->sidemenu, 1);
    if (page == 2 * LAB_PAGE_COUNT) return;
    lab_app_show(app, (lab_page)(page % LAB_PAGE_COUNT));
    if (page % LAB_PAGE_COUNT == LAB_PAGE_SETTINGS) lab_settings_open(&app->settings);
}
/* each pass looks at one: the window laid it out since the one before */
static int all_seen(void) {
    static int laid_out;
    if (page < 2 * LAB_PAGE_COUNT && laid_out++ % 3 == 2) look_at_all();
    return page == 2 * LAB_PAGE_COUNT;
}
static void go_home(void) {
    lab_sidemenu_collapse(&app->sidemenu, 0);
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_expanded(void) { return app->pages.current == LAB_PAGE_HOME && !app->sidemenu.collapsed; }

/* A window that is too low for the side menu: its pages scroll, and the one that shows is in view. */
static nodis_node *entry(lab_page p) { return app->sidemenu.entries[p].button; }
static int is_in_menu(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    return r.h > 0 && is_in(nodis_node_rect(app->sidemenu.scroll), r, 0);
}
static void at_low_menu(void) {
    nodis_rect menu = nodis_node_rect(app->sidemenu.bar), toggle = nodis_node_rect(app->sidemenu.toggle);
    CHECK(least_h * scale() == display_height); /* (it is lower than Lab wants, and the window fits on it) */
    CHECK(is_in_menu(entry(LAB_PAGE_HOME)) && !is_in_menu(entry(LAB_PAGE_RUN)));
    CHECK(is_in(menu, toggle, 0) && !overlap(nodis_node_rect(app->sidemenu.scroll), toggle));
    turn_wheel(app->sidemenu.scroll, -4);
}
static int is_menu_down(void) { return is_in_menu(entry(LAB_PAGE_RUN)); }
static void open_by_menu(void) {
    CHECK(!is_in_menu(entry(LAB_PAGE_HOME)));
    click(entry(LAB_PAGE_RUN));
}
static int is_run_page(void) {
    static int laid_out;
    return app->pages.current == LAB_PAGE_RUN && laid_out++ > 3;
}
static void leave_by_code(void) { /* (as a link on a page does) */
    CHECK(is_menu_down());
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_home_in_menu(void) { return is_in_menu(entry(LAB_PAGE_HOME)); }

/* the width is that of the page that needs the most: one pixel less and it would be cut */
static int is_form_seen(void) { return nodis_node_rect(app->settings.form).w > 0 && is_least(); }
static void at_form(void) {
    CHECK(fabs(nodis_node_rect(app->settings.form).w + 48 - nodis_node_rect(app->pages.area).w) < 1);
    go_home();
}

/* The message box is as wide as the page has room, in the middle, and its text goes on in as many rows as it needs.
 * Returns how many. */
static int check_box(double width) {
    nodis_node *title = nodis_node_first_child(app->home.problem);
    nodis_rect area = nodis_node_rect(app->pages.area), box = nodis_node_rect(nodis_node_parent(app->home.problem)),
               text = nodis_node_rect(nodis_node_next_sibling(title)), again = nodis_node_rect(app->home.again);
    double x, row = 0;
    CHECK(nodis_window_measure_text(app->win, "x", 0, NULL, NULL, 0, &x, &row) == NODIS_OK && row > 0);
    CHECK(fabs(box.w - width) < 1 && fabs((box.x + box.w / 2) - (area.x + area.w / 2)) < 1);
    CHECK(fabs(again.x - box.x) < 1 && again.y > box.y + box.h);
    CHECK(fabs(nodis_node_rect(app->home.retry).x + nodis_node_rect(app->home.retry).w - (box.x + box.w)) < 1);
    check_inside(app->home.page);
    return (int)lround(text.h / row);
}
static void at_least_box(void) {
    /* (two rows or more: "cannot connect to HOST:PORT: why" has the port since round 5d, A3) */
    CHECK(check_box(least_w - 201 - 48) >= 2 && least_w < 700);
    resize_window(1280, 800);
}
static int is_wide(void) { return nodis_node_rect(nodis_window_root(app->win)).w == 1280; }
static int rows_when_wide;
static void at_wide_box(void) {
    rows_when_wide = check_box(640);
    resize_window(800, 500);
}
static int is_between(void) { return nodis_node_rect(nodis_window_root(app->win)).w == 800; }
static void at_box_between(void) {
    CHECK(check_box(800 - 201 - 48) >= rows_when_wide);
    close_window();
}
/* The third button, and a text at their left that has no room beside them. Both show when the line breaks during the
 * login; here the status only says so. */
static void add_text(void) {
    lab_status s = *app->status;
    s.retry_ms = 300000;
    lab_home_show(&app->home, &s);
}
static int is_text_laid_out(void) { return nodis_node_rect(app->home.again).w > 0; }
static void at_three_buttons(void) {
    nodis_rect again = nodis_node_rect(app->home.again), first = nodis_node_rect(app->home.switch_profile);
    CHECK(in_window(app->home.correct) && first.y > again.y + again.h);
    check_inside(app->home.page);
    close_window();
}
static void show_settings(void) {
    lab_sidemenu_collapse(&app->sidemenu, 0);
    lab_app_show(app, LAB_PAGE_SETTINGS);
}

/* the Projects page with a name that is as long as can be: the list, all about the project, and the question */
static void show_projects(void) {
    lab_app_show(app, LAB_PAGE_PROJECTS);
}
static int is_project_list(void) { return is_laid_out(app->projects.items.table.view) && is_least(); }
static void open_long(void) {
    check_inside(app->projects.page);
    lab_app_open_project(app, LONG_PROJECT);
}
static int is_long_open(void) { return is_laid_out(app->projects.one.known); }
static void use_long(void) {
    check_inside(app->projects.page);
    click(app->projects.one.use);
}
static int is_long_used(void) {
    return !strcmp(app->status->role_project, LONG_PROJECT) && !app->projects.one.changer.waiting;
}
static void narrow_menu(void) {
    check_inside(app->projects.page);
    lab_sidemenu_collapse(&app->sidemenu, 1);
}
static int is_narrow(void) {
    static int laid_out;
    return laid_out++ > 2;
}
static void ask_to_delete(void) {
    check_inside(app->projects.page);
    click(app->projects.one.remove);
}
static nodis_node *open_question(void) {
    nodis_node *n = nodis_window_focused(app->win);
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return n;
}
static int is_question(void) {
    static int laid_out;
    return app->projects.one.changer.agreed && laid_out++ > 2;
}
static void at_question(void) {
    CHECK(strstr(texts(open_question()), "Delete the project " LONG_PROJECT "?") != NULL);
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(open_question()), 0));
    check_inside(open_question());
    press(SDLK_RETURN); /* (Cancel) */
    lab_projects_close(&app->projects, "");
}
static int is_default_offered(void) { return is_laid_out(app->projects.use_default); }
static void at_narrow_list(void) {
    check_inside(app->projects.page);
    close_window();
}

/* the Models page with names that are as long as can be: the list, a model, a version of it, the dialogs and the
 * question; beside the whole side menu, and beside the narrow one */
static lab_model_view *model(void) { return &app->models.one; }
/* The columns fit in a table that is as wide as each of them asks for before it shows, and their titles fit in them,
 * with the arrow of the order. */
static void check_columns(const lab_table *t) {
    const lab_table_kind *k = t->kind;
    double ends = (k->may_select ? 40 : 0) + (!k->has_menu ? 0 : k->button ? 72 : 44), width, height;
    size_t i, j;
    for (i = 0; i < k->column_count; i++) {
        nodis_window_measure_text(app->win, k->columns[i].title, 0, NULL, NULL, 0, &width, &height);
        CHECK(k->columns[i].width >= width + 36);
        if (k->columns[i].width < width + 36)
            fprintf(stderr, "  %s, %s: %g, needs %g\n", k->many, k->columns[i].title, k->columns[i].width, width + 36);
        if (k->columns[i].from == LAB_TABLE_EXTRA) continue;
        width = ends;
        for (j = 0; j < k->column_count; j++)
            if (k->columns[j].from != LAB_TABLE_EXTRA && k->columns[j].from <= k->columns[i].from)
                width += k->columns[j].width;
        CHECK(width <= SDL_max(k->columns[i].from, 416)); /* (none is narrower) */
        if (width > SDL_max(k->columns[i].from, 416))
            fprintf(stderr, "  %s, %s: %g\n", k->many, k->columns[i].title, width);
    }
}
static void show_models(void) {
    size_t i;
    for (i = 0; i < LAB_PROJECT_TABS; i++) check_columns(&app->projects.one.items[i].table);
    check_columns(&app->models.items.table);
    check_columns(&model()->versions.table);
    check_columns(&model()->layers);
    check_columns(&model()->jobs);
    check_columns(&model()->settings);
    lab_app_show(app, LAB_PAGE_MODELS);
}
static int is_model_list(void) {
    static int laid_out; /* (the columns are fitted once the table has its width) */
    return is_laid_out(app->models.known) && lab_table_row(&app->models.items.table, LONG_MODEL) && laid_out++ > 2;
}
static void open_model(void) {
    check_inside(app->models.page);
    lab_models_page_open(&app->models, LONG_MODEL);
}
static int is_shown(const char *name) {
    return !strcmp(model()->name, name) && is_laid_out(model()->known);
}
static int is_model_open(void) { return is_shown(LONG_MODEL); }
static void load_model(void) {
    CHECK(in_window(model()->actions[LAB_MODEL_DELETE_LATEST]));
    check_inside(app->models.page);
    lab_focus(model()->actions[LAB_MODEL_LOAD]);
    press(SDLK_RETURN);
}
static int is_model_loaded(void) { return !strcmp(app->status->loaded, LONG_MODEL) && !model()->changer.waiting; }
static void see_loaded(void) {
    CHECK(says(app->topbar.model, "text", "Model: a-model-with-a-name-so-lon…t-its-versions"));
    CHECK(says(app->topbar.model, "tooltip", LONG_MODEL));
    check_inside(nodis_window_root(app->win));
    lab_sidemenu_collapse(&app->sidemenu, !app->sidemenu.collapsed);
}
static void look(void) {
    check_inside(nodis_window_root(app->win));
    check_page_top();
}
/* each tab in turn, and the dialog of a setting, which is on the last */
static int tabs_seen(void) {
    static int passes;
    int64_t tab = 0;
    if (++passes % 4) return 0;
    look();
    nodis_node_get_int(model()->tabs, "selected", &tab);
    if (passes > 4 * LAB_MODEL_TAB_COUNT && tab == LAB_MODEL_SETTINGS) {
        passes = 0;
        return 1;
    }
    lab_focus(model()->tabs);
    press(tab == LAB_MODEL_SETTINGS ? SDLK_HOME : SDLK_RIGHT);
    return 0;
}
static void edit_setting(void) {
    activate(part_in(&model()->settings, model()->settings.names[0], LAB_TABLE_MENU), SDLK_RETURN);
}
static int asked; /* the dialogs in turn */
static void next_dialog(void) {
    static const lab_model_action all[] = {LAB_MODEL_COPY, LAB_MODEL_GROW, LAB_MODEL_RENAME, LAB_MODEL_REINIT,
                                           LAB_MODEL_DOWNLOAD};
    static lab_model_target target;
    check_inside(nodis_window_root(app->win));
    target.app = app;
    target.may_change = 1;
    lab_held_set(&target.name, LONG_MODEL);
    lab_model_form_open(&target, all[asked++]);
}
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static void at_form_seen(void) {
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(app->form.dialog), 0));
    check_inside(app->form.dialog);
}
static void at_form_open(void) {
    at_form_seen();
    press(SDLK_ESCAPE);
}
static int all_asked(void) {
    static int laid_out;
    if (!app->form.dialog && asked < 5) next_dialog();
    else if (is_form() && laid_out++ % 3 == 2) at_form_open();
    return !app->form.dialog && asked == 5;
}
static void ask_about_model(void) {
    lab_focus(model()->actions[LAB_MODEL_DELETE]);
    press(SDLK_RETURN);
}
static int is_model_question(void) {
    static int laid_out;
    return model()->changer.agreed && laid_out++ > 2;
}
static void at_model_question(void) {
    CHECK(strstr(texts(open_question()), "Delete the model " LONG_MODEL "?") != NULL);
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(open_question()), 0));
    check_inside(open_question());
    press(SDLK_RETURN); /* (Cancel) */
    lab_models_page_open(&app->models, LONG_MODEL "@" LONG_LABEL);
}
static int is_long_version(void) { return is_shown(LONG_MODEL "@" LONG_LABEL); }
static void at_long_version(void) {
    check_inside(app->models.page);
    close_window();
}

/* the list of jobs, each kind of a job, and a plan; then the same beside the narrow side menu */
static const char *const job_ids[] = {"j1", "j2", "j4", "j5"};
enum { JOB_VIEWS = 8 }; /* those, the plan, the jobs, the batches and the jobs of all projects */
static void open_view(int i) {
    lab_jobs_wanted w = {0};
    snprintf(w.model, sizeof w.model, "%s", LONG_MODEL);
    if (i < 4) lab_app_open_job(app, job_ids[i]);
    else if (i == 4) lab_app_open_plan(app, &w);
    else if (i == 5) lab_app_show_top(app, LAB_PAGE_JOBS);
    else lab_focus(nodis_node_parent(app->jobs.tab[0])), press(i == 6 ? SDLK_RIGHT : SDLK_LEFT);
}
static int is_view(int i) {
    const lab_jobs_page *p = &app->jobs;
    const lab_status *s = app->status;
    if (i < 4) return s->job && !strcmp(s->job->job.id, job_ids[i]) && is_laid_out(p->one.known);
    if (i == 7 && is_laid_out(p->scope) && !p->is_everywhere) choose_in(p->scope, "All projects");
    if (i == 7 && !(s->jobs && s->jobs->is_everywhere)) return 0;
    return is_laid_out(i == 4 ? p->plan.known : i != 6 ? p->items.table.view : p->batch_items.table.view);
}
static int all_viewed(void) {
    static int view = -1, laid_out;
    if (view < 2 * JOB_VIEWS && view >= 0 && (!is_view(view % JOB_VIEWS) || laid_out++ < 4)) return 0;
    if (view >= 0 && view < 2 * JOB_VIEWS) look();
    if (view < 2 * JOB_VIEWS) laid_out = 0, view++;
    if (view == JOB_VIEWS) lab_sidemenu_collapse(&app->sidemenu, 1);
    if (view < 2 * JOB_VIEWS) open_view(view % JOB_VIEWS);
    return view == 2 * JOB_VIEWS;
}
static void check_job_columns(void) {
    check_columns(&app->jobs.items.table);
    check_columns(&app->jobs.batch_items.table);
    lab_job_view_open(&app->jobs.one, "j1"); /* (a job's view, too, is made when one is open, and freed when it is left) */
    check_columns(&app->jobs.one.ranks);
    check_columns(&app->jobs.one.epoch_rows);
    lab_job_view_open(&app->jobs.one, "");
    { /* (a plan's view is made when one is open, and freed when it is left) */
        lab_jobs_wanted w;
        memset(&w, 0, sizeof w);
        snprintf(w.model, sizeof w.model, "%s", LONG_MODEL);
        lab_plan_view_open(&app->jobs.plan, &w, "");
        check_columns(&app->jobs.plan.stages);
        lab_plan_view_open(&app->jobs.plan, NULL, "");
    }
    lab_focus(app->jobs.prune);
    press(SDLK_RETURN);
}

/* the New model page with each kind of model: the form of each of its layers, then what is wrong with one; beside the
 * whole side menu, and beside the narrow one */
static lab_newmodel *maker(void) { return &app->new_model; }
static int model_kind = -1, model_layer;
/* the i-th layer of all; NULL: there are fewer */
static nodis_node *layer_row(int i) {
    const lab_layerlist *l = maker()->layers.lists;
    nodis_node *row;
    for (; l < maker()->layers.lists + LAB_LAYERS_AT_COUNT; l++)
        for (row = in_window(l->rows) ? nodis_node_first_child(l->rows) : NULL; row; row = nodis_node_next_sibling(row))
            if (i-- == 0) return row;
    return NULL;
}
static void choose_kind(int k) {
    lab_focus(maker()->kind.control);
    press(SDLK_RETURN);
    press(SDLK_HOME);
    while (k-- > 0) press(SDLK_DOWN);
    press(SDLK_RETURN);
}
/* choose the i-th layer; or, after the last, make a mistake in that one */
static void choose_layer(int i) {
    lab_focus(layer_row(i) ? nodis_node_first_child(layer_row(i)) : maker()->layers.entries[0].control);
    if (layer_row(i)) press(SDLK_RETURN);
    else type_text("x");
}
static void show_maker(void) {
    lab_app_show(app, LAB_PAGE_NEW_MODEL);
    lab_check(nodis_node_set_state(maker()->training, NODIS_STATE_OPEN));
}
static int all_kinds_seen(void) {
    static int laid_out;
    if (model_kind == 2 * LAB_MODEL_KIND_COUNT) return 1;
    if (!maker()->is_known || maker()->timer || laid_out++ < 4) return 0;
    laid_out = 0;
    if (model_kind >= 0) look();
    if (model_kind >= 0 && (!model_layer || layer_row(model_layer - 1))) {
        choose_layer(model_layer++);
        return 0;
    }
    if (model_kind >= 0) CHECK(!maker()->checked.is_valid);
    model_layer = 0;
    if (++model_kind == LAB_MODEL_KIND_COUNT) lab_sidemenu_collapse(&app->sidemenu, 1);
    if (model_kind < 2 * LAB_MODEL_KIND_COUNT) choose_kind(model_kind % LAB_MODEL_KIND_COUNT);
    return 0;
}

/* the dialogs and the menu fit too */
static void open_dialog(void) {
    lab_focus(app->home.new_project); /* (it is lower than the window now) */
    press(SDLK_RETURN);
}
static int is_dialog(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static void at_dialog(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win));
    CHECK(is_in(root, nodis_node_rect(app->form.dialog), 0));
    check_inside(app->form.dialog);
    press(SDLK_ESCAPE);
}
static int is_dialog_gone(void) { return !app->form.dialog; }
static void open_list(void) {
    click(app->topbar.avatar);
    press(SDLK_DOWN);
    press(SDLK_RIGHT);
}
static int is_list(void) { return nodis_node_rect(nodis_node_first_child(app->topbar.profiles)).w > 0; }
static void at_list(void) {
    nodis_node *item;
    for (item = nodis_node_first_child(app->topbar.profiles); item; item = nodis_node_next_sibling(item)) {
        CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(item), 0));
        check_inside(item);
    }
    close_window();
}
static int is_unreached(void) { return not_connected() && app->status->failure == LAB_FAILURE_UNREACHED; }
static int is_refused(void) { return not_connected() && app->status->failure == LAB_FAILURE_REFUSED; }
static int is_wrong(void) { return not_connected() && app->status->failure == LAB_FAILURE_SAVED_PASSWORD; }
static int is_broken(void) { return not_connected() && app->status->failure == LAB_FAILURE_SETTINGS; }
static int is_password(void) { return app->password.dialog && nodis_node_rect(app->password.dialog).w > 0; }
static void at_password(void) {
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(app->password.dialog), 0));
    check_inside(app->password.dialog);
    close_window();
}

/* the tabs of the Server page, with the longest names, and its dialogs; then the tabs beside the narrow side menu */
static lab_server_page *site(void) { return &app->server; }
static void show_server_tab(int i) {
    if (i) lab_focus(site()->tabs), press(SDLK_RIGHT);
    else lab_app_show_top(app, LAB_PAGE_SERVER);
}
static int is_server_tab(int i) {
    static int is_chosen;
    int64_t tab = 0;
    nodis_node_get_int(site()->tabs, "selected", &tab);
    if (!in_window(site()->tabs) || tab != i) return 0;
    if (i == LAB_SERVER_OVERVIEW) is_chosen = 0;
    if (i == LAB_SERVER_STORAGE && !is_chosen && is_laid_out(site()->users.dropdown))
        is_chosen = 1, choose_in(site()->users.dropdown, LONG_PROJECT);
    return i == LAB_SERVER_OVERVIEW || (site()->wanted[0] && !in_window(site()->asking));
}
static int all_tabs_seen(void) {
    static int tab = -1, laid_out;
    if (tab == 2 * LAB_SERVER_TABS) return 1;
    if (tab >= 0 && (!is_server_tab(tab % LAB_SERVER_TABS) || laid_out++ < 4)) return 0;
    if (tab >= 0) look();
    laid_out = 0;
    if (++tab == LAB_SERVER_TABS) lab_sidemenu_collapse(&app->sidemenu, 1);
    if (tab == 2 * LAB_SERVER_TABS) return 1;
    show_server_tab(tab % LAB_SERVER_TABS);
    return 0;
}
static void check_server_columns(void) {
    check_columns(&site()->people.table);
    check_columns(&site()->tokens.table);
    check_columns(&site()->kept.table);
    lab_new_user_open(&site()->forms, &site()->changer);
}
static void show_password_form(void) { lab_new_password_open(&site()->forms, &site()->changer, "boss"); }
static void show_token_form(void) { lab_new_token_open(&site()->forms, &site()->changer); }
static void make_long_token(void) {
    at_form_seen();
    lab_str(app->form.fields[3], "value", LONG_PROJECT);
    lab_focus(app->form.fields[0]);
    type_text(&LONG_PROJECT[2]); /* (that user has a token with the whole of it) */
    press(SDLK_RETURN);
}
static int is_secret(void) {
    static int laid_out;
    return site()->forms.secret && nodis_node_rect(site()->forms.secret).w > 0 && laid_out++ > 2;
}
static void at_secret(void) {
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(site()->forms.secret), 0));
    check_inside(site()->forms.secret);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static void write_long(int port, const char *more) {
    char text[1024];
    snprintf(text, sizeof text,
             "default = " LONG_NAME "\n[" LONG_NAME "]\nhost = " HOST "\nport = %d\ntoken = " TOKEN "\n"
             "[local]\nmode = local\n%s",
             port, more);
    CHECK(write_private(conf, text) == 0);
}
/* the Train page with all of it open, and a line of each list: beside the whole side menu, and beside the narrow one */
static lab_train *trainer(void) { return &app->train; }
static void show_trainer(void) {
    size_t i;
    lab_app_open_train(app, LONG_MODEL);
    for (i = 0; i < COUNT(trainer()->sections); i++)
        lab_check(nodis_node_set_state(trainer()->sections[i], NODIS_STATE_OPEN));
    lab_sourcelist_add(&trainer()->data, "/a/folder/that/is/not/there/with-a-name-so-long-that-it-does-not-fit.csv");
    lab_sourcelist_add(&trainer()->validation, "/a/folder/that/is/not/there/check.csv");
}
static int is_trainer(void) {
    return app->pages.current == LAB_PAGE_TRAIN && trainer()->is_checked && in_window(trainer()->data.all[0]->problem);
}
static void at_trainer(void) {
    look();
    lab_sidemenu_collapse(&app->sidemenu, 1);
}
static int is_trainer_wide(void) {
    static int laid_out;
    return ++laid_out > 4;
}

/* The Run page the same way: numbers with their result under all the options, then the options of data, which are the
 * most, with a long name in the list. */
static lab_run_page *runner(void) { return &app->run; }
static void show_runner(void) { lab_app_open_run(app, LONG_MODEL); }
static void open_all(void) {
    size_t i;
    for (i = 0; i < COUNT(runner()->sections); i++)
        lab_check(nodis_node_set_state(runner()->sections[i], NODIS_STATE_OPEN));
}
static int is_runner(void) {
    static int is_given;
    if (app->pages.current != LAB_PAGE_RUN || !runner()->subject.knows_model || !runner()->is_checked) return 0;
    if (is_given) return !(nodis_node_state(runner()->start) & NODIS_STATE_DISABLED);
    open_all();
    write_in(runner()->given, "0.5 1");
    is_given = 1;
    return 0;
}
static void run_it(void) { activate(runner()->start, SDLK_RETURN); }
static int is_run(void) {
    return !runner()->running && runner()->results.count == 1 && in_window(runner()->results.all[0]->card.title);
}
/* The command is longer than a line: all of its lines show in its box. */
static void type_much(void) {
    write_in(runner()->given, "0.123456789 0.123456789 0.123456789 0.123456789");
}
static int is_much(void) {
    static int laid_out;
    if (!runner()->subject.knows_model || !strstr(runner()->command.line, "predict 0.123456789 0.123456789 ")) return 0;
    return laid_out++ > 3;
}
static double rows_of_command(void) {
    double width, height, row, k = scale();
    nodis_rect box = nodis_node_rect(runner()->command.text);
    const nodis_theme *t = theme;
    nodis_window_measure_text(app->win, "x", t->font_small, NULL, "mono", 0, &width, &row);
    nodis_window_measure_text(app->win, runner()->command.line, t->font_small, NULL, "mono",
                              box.w / k - 2 * (double)t->spacing[2], &width, &height);
    CHECK(fabs(box.h / k - height - 2 * (double)t->spacing[2]) <= 1);
    return height / row;
}
static void at_low_command(void) {
    CHECK(rows_of_command() > 1.9 && nodis_node_parent(runner()->command.box) == runner()->content);
    CHECK(nodis_node_scroll_into_view(runner()->command.text) == NODIS_OK);
}
static int is_command_in_view(void) {
    nodis_rect r = nodis_node_rect(runner()->command.text), view = nodis_node_rect(runner()->scroll);
    return is_in(view, r, 0) || (r.y <= view.y + 1 && r.y + r.h >= view.y + view.h - 1); /* (or it fills it) */
}
static void enlarge(void) {
    look();
    resize_window((int)(1280 * scale()), (int)(760 * scale()));
}
static int is_large(void) {
    static int laid_out;
    return nodis_node_rect(nodis_window_root(app->win)).w == 1280 * scale() && laid_out++ > 3;
}
static void at_large(void) {
    CHECK(rows_of_command() > 0.9 && nodis_node_parent(runner()->command.box) != runner()->content);
    CHECK(is_in_menu(entry(LAB_PAGE_HOME)) && is_in_menu(entry(LAB_PAGE_RUN)));
    look();
    close_window();
}
static void at_result(void) {
    look();
    CHECK(has(runner()->results.all[0]->card.title, LONG_MODEL));
    lab_focus(runner()->ways); /* (around the end is the last one, the test) */
    press(SDLK_LEFT);
}
static int is_about_data(void) {
    static int is_added;
    if (runner()->way != LAB_WAY_TEST || !nodis_node_parent(runner()->data_box)) return 0;
    if (!is_added) lab_sourcelist_add(&runner()->data, "/a/folder/that/is/not/there/with-a-name-that-does-not-fit.csv");
    is_added = 1;
    return runner()->is_checked && nodis_node_rect(runner()->data.all[0]->problem).h > 0;
}
static void at_data(void) {
    look();
    lab_sidemenu_collapse(&app->sidemenu, 1);
}
static int is_runner_wide(void) {
    static int laid_out;
    return ++laid_out > 4;
}

static void with_long_name(void) {
    with_server();
    write_long(gpu.port, "");
}
static void with_long_project(void) {
    const char *const project[] = {"name", LONG_PROJECT, "owner", "sam", NULL};
    with_long_name();
    as_admin(&gpu, "projects.create", project, NULL, 0);
}
static void with_long_model(void) {
    char state[1024];
    char table[1024];
    const char *const create[] = {cli_program, "--project", "music", "new", "2", "3", "1", "--name", LONG_MODEL, NULL};
    const char *const train[] = {cli_program, "--project", "music", "-m", LONG_MODEL, "train", table, "--inputs", "0-1",
                                 "--targets", "2", "--epochs", "1", "--device", "cpu", "--label", LONG_LABEL, NULL};
    with_long_name();
    write_table("a-table.csv", 8, 0);
    in_dir(table, sizeof table, "a-table.csv");
    cli_run(create);
    cli_run(train);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, LONG_NAME " = music\n") == 0);
}
/* boss, an admin, with a user, a token and a project of theirs that have the longest names */
static void with_long_user(void) {
    const char *const user[] = {"name", LONG_PROJECT, NULL};
    const char *const token[] = {cli_program, "--profile", "gpu", "token", "create", LONG_PROJECT, "--user",
                                 LONG_PROJECT, NULL};
    with_server();
    as_admin(&gpu, "users.create", user, NULL, 0);
    write_profile(gpu.port, "user = boss\npassword_command = echo " PASSWORD);
    cli_run(token);
}
static void with_scale(void) {
    display_scale = 2;
    display_height = 712; /* (of 768, without the system's bar) */
    with_long_model();
}
static void with_low_display(void) {
    display_height = 304;
    with_long_model();
}
/* the same with a plan of two stages, j2 and j3, a prediction, j4, and a ranking, j5 */
static void with_long_jobs(void) {
    char a[1024], b[1024];
    const char *const more[][20] = {
        {"-m", LONG_MODEL, "train", a, b, "--inputs", "0-1", "--targets", "2", "--epochs", "1", "--device", "cpu",
         "--stages", "--tag", "a-tag-of-24-characters--", NULL},
        {"batch", "create", LONG_PROJECT LONG_PROJECT, NULL},
        {"-m", LONG_MODEL, "predict", "--data", a, "--inputs", "0-1", "--targets", "2", "--detach",
         "--queue-batch", "b1", NULL},
        {"-m", LONG_MODEL, "show", "importance", "--data", a, "--inputs", "0-1", "--targets", "2", NULL}};
    const char *args[24] = {cli_program, "--project", "music"};
    size_t i, k;
    with_long_model();
    write_table("a-table.csv", 8, 0);
    write_table("b-table.csv", 8, 1);
    in_dir(a, sizeof a, "a-table.csv");
    in_dir(b, sizeof b, "b-table.csv");
    for (i = 0; i < COUNT(more); i++) {
        for (k = 0; more[i][k]; k++) args[3 + k] = more[i][k];
        args[3 + k] = NULL;
        cli_run(args);
    }
}
static void with_wrong_token(void) {
    with_server();
    write_profile(gpu.port, "token = no");
}
static void with_wrong_password(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword = no");
}
static void with_silent_long(void) {
    open_silent_port();
    write_long(silent_port, "");
}
static void with_broken(void) { write_long(1, "token and more of it\n"); }
static void with_nobody(void) { write_long(closed_port(), ""); }
static void with_user(void) {
    with_server();
    write_profile(gpu.port, "user = boss");
}

static const scenario scenarios[] = {
    {"connected", with_long_name, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, look_at_all}, {all_seen, go_home}, {is_expanded, open_dialog},
      {is_dialog, at_dialog}, {is_dialog_gone, open_list}, {is_list, at_list}}},
    {"projects", with_long_project, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_projects}, {is_project_list, open_long}, {is_long_open, use_long},
      {is_long_used, narrow_menu}, {is_narrow, ask_to_delete}, {is_question, at_question},
      {is_default_offered, at_narrow_list}}},
    {"models", with_long_model, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_models}, {is_model_list, open_model}, {is_model_open, load_model},
      {is_model_loaded, look}, {tabs_seen, edit_setting}, {is_form, at_form_open}, {is_dialog_gone, see_loaded},
      {tabs_seen, edit_setting}, {is_form, at_form_open}, {all_asked, ask_about_model},
      {is_model_question, at_model_question}, {is_long_version, at_long_version}}},
    {"jobs", with_long_jobs, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, go_home}, {all_viewed, check_job_columns}, {is_form, at_form_open},
      {is_dialog_gone, close_window}}},
    {"server", with_long_user, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, go_home}, {all_tabs_seen, check_server_columns}, {is_form, at_form_open},
      {is_dialog_gone, show_password_form}, {is_form, at_form_open}, {is_dialog_gone, show_token_form},
      {is_form, make_long_token}, {is_secret, at_secret}}},
    {"newmodel", with_long_name, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_maker}, {all_kinds_seen, close_window}}},
    {"train", with_long_model, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_models}, {is_model_list, show_trainer}, {is_trainer, at_trainer},
      {is_trainer_wide, look}, {is_trainer, close_window}}},
    {"run", with_long_model, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_models}, {is_model_list, show_runner}, {is_runner, run_it},
      {is_run, at_result}, {is_about_data, at_data}, {is_runner_wide, look}, {is_about_data, close_window}}},
#define LOW \
    {{connected, shrink}, {is_least, at_low_menu}, {is_menu_down, open_by_menu}, {is_run_page, leave_by_code}, \
     {is_home_in_menu, show_runner}, {is_runner, type_much}, {is_much, at_low_command}, \
     {is_command_in_view, enlarge}, {is_large, at_large}}
    {"low", with_low_display, LONG_MS, LONG_MS, LOW},
    {"low-scaled", with_scale, LONG_MS, LONG_MS, LOW},
    {"connecting", with_silent_long, LONG_MS, LONG_MS,
     {{connecting, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"unreached", with_nobody, LONG_MS, LONG_MS,
     {{is_unreached, shrink}, {is_least, look_at_all}, {all_seen, show_settings}, {is_form_seen, at_form},
      {is_expanded, at_least_box}, {is_wide, at_wide_box}, {is_between, at_box_between}}},
    {"refused", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_refused, shrink}, {is_least, look_at_all}, {all_seen, go_home}, {is_expanded, add_text},
      {is_text_laid_out, at_three_buttons}}},
    {"wrong-password", with_wrong_password, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_wrong, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"broken", with_broken, LONG_MS, LONG_MS,
     {{is_broken, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"password", with_user, LONG_MS, LONG_MS, {{is_password, shrink}, {is_least, at_password}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
};

int main(int argc, char **argv) { return run_scenario(argc, argv, scenarios, COUNT(scenarios)); }
