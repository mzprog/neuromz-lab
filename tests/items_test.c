/* items_test.c — what is in a project, on its page: the tables of its models, datasets and jobs show what the neuromz
 * program lists, and what is done with one or with several of them leaves the server as the program's commands do. One
 * scenario of those at the end, as connect_test.
 *
 *   items_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define MANY 1000      /* models, and datasets */
#define VERSIONS 117
#define JOBS 1200
#define ANN_TOKEN "ann-" TOKEN
#define SONGS "songs-csv-0448ef7644" /* what the program calls the dataset of songs.csv */

static lab_project_view *one(void) { return &app->projects.one; }
static lab_items *items(lab_item_kind kind) { return &one()->items[kind]; }
static lab_table *table(lab_item_kind kind) { return &items(kind)->table; }
static const lab_details *details(void) { return app->status->details; }

/* ----------------------------------------------------------- the server */

static void new_model(const char *name) {
    const char *const args[] = {"new", "2", "3", "1", "--name", name, NULL};
    run_in_music(args);
}

/* a job; with a label it also saves a version */
static void train(const char *model, const char *label) {
    char table_file[1024];
    const char *const args[] = {"-m", model, "train", table_file, "--inputs", "0-1", "--targets", "2", "--epochs", "2",
                                "--device", "cpu", "--label", label, NULL};
    in_dir(table_file, sizeof table_file, "songs.csv");
    run_in_music(args);
}

static void upload(const char *file, int rows, int first) {
    char path[1024];
    const char *const args[] = {"datasets", "upload", path, NULL};
    write_table(file, rows, first);
    in_dir(path, sizeof path, file);
    run_in_music(args);
}

/* xor with two versions and two jobs, two other models, and two datasets */
static void with_music(void) {
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_table("songs.csv", 40, 0);
    new_model("xor");
    train("xor", "first");
    train("xor", "second");
    new_model("and-10");
    new_model("and-9");
    upload("other.csv", 300, 1);
}

/* the same, and copies: two sets of the same things, for Lab and for the program */
static void with_twins(void) {
    static const char *const names[] = {"a", "b", "c", "old", "kept"};
    char to[64];
    int side;
    size_t i;
    with_music();
    stop_server(&gpu);
    for (side = 0; side < 2; side++) {
        for (i = 0; i < COUNT(names); i++) {
            snprintf(to, sizeof to, "%s-%s", side ? "cli" : "lab", names[i]);
            copy_stored("xor", to);
            copy_dataset(SONGS, to);
            snprintf(to, sizeof to, "%s-%s@first", side ? "cli" : "lab", names[i]);
            if (i > 1) copy_stored("xor@first", to);
        }
    }
    start_server(&gpu);
    write_profile(gpu.port, "token = " TOKEN);
}

/* the same, and lab-kept was split into two parts before round 5e (NAME.p001, as the server cut them then) */
static void with_parts(void) {
    with_twins();
    stop_server(&gpu);
    copy_dataset(SONGS, "lab-kept.p001");
    copy_dataset(SONGS, "lab-kept.p002");
    start_server(&gpu);
    write_profile(gpu.port, "token = " TOKEN);
}

/* thousands in one project */
static void with_thousands(void) {
    char name[64];
    int i;
    with_music();
    stop_server(&gpu);
    for (i = 4; i <= MANY; i++) {
        snprintf(name, sizeof name, "model-%d", i);
        copy_stored("and-9", name);
    }
    for (i = 3; i <= VERSIONS; i++) {
        snprintf(name, sizeof name, "xor@stage%d", i);
        copy_stored("xor@first", name);
    }
    for (i = 3; i <= MANY; i++) {
        snprintf(name, sizeof name, "dataset-%d", i);
        copy_dataset(SONGS, name);
    }
    for (i = 3; i <= JOBS; i++) copy_first_job(i);
    start_server(&gpu);
    write_profile(gpu.port, "token = " TOKEN);
}

/* a job that runs for long, and jobs that wait for it: two for Lab and two for the program, and one more */
static void with_queue(void) {
    static const char *const waiting[] = {"xor", "and-9", "and-10", "xor", "and-9"};
    static const char *const slow[] = {"new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    char table_file[1024];
    const char *args[] = {"-m", "slow", "train", table_file, "--inputs", "0-1", "--targets", "2", "--epochs", "70",
                          "--batch", "4000", "--target-loss", "0", "--device", "cpu", "--detach", NULL};
    size_t i;
    gpu.max_running = 1;
    with_music();
    write_table("long.csv", 8000, 0);
    in_dir(table_file, sizeof table_file, "long.csv");
    run_in_music(slow);
    run_in_music(args);
    in_dir(table_file, sizeof table_file, "songs.csv");
    for (i = 0; i < COUNT(waiting); i++) {
        args[1] = waiting[i];
        run_in_music(args);
    }
}

/* ann is in the project, and one of its models is hers */
static void with_ann(const char *role) {
    const char *const users[] = {"name", "music", "user", "ann", "role", "trainer", NULL};
    const char *const last[] = {"name", "music", "user", "ann", "role", role, NULL};
    static const char *const copy[] = {"--project", "music", "models", "copy", "xor", "anns", NULL};
    const char *args[10] = {cli_program, "--profile", "gpu"};
    size_t i;
    with_music();
    as_admin(&gpu, "projects.grant", users, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
    for (i = 0; i < COUNT(copy); i++) args[3 + i] = copy[i];
    cli_run(args);
    as_admin(&gpu, "projects.grant", last, NULL, 0);
}
static void with_reader(void) { with_ann("reader"); }
static void with_trainer(void) { with_ann("trainer"); }

/* ------------------------------------------------------------------ steps */

static void open_music(void) {
    lab_app_open_project(app, "music");
    CHECK(is_loading(one()->loading, one()->known, "Loading the project"));
}
static int is_open(void) { return is_laid_out(one()->known); }
static void look(void) {}

/* the tab shows, with what is in it laid out */
static int shows(lab_item_kind kind) { return is_laid_out(table(kind)->view); }
static int are_models(void) { return is_open() && shows(LAB_ITEMS_MODELS); }
static int are_datasets(void) { return shows(LAB_ITEMS_DATASETS); }
static int are_jobs(void) { return shows(LAB_ITEMS_JOBS); }
static void next_tab(void) {
    lab_focus(one()->tabs);
    press(SDLK_RIGHT);
}
static void to_jobs(void) {
    next_tab();
    press(SDLK_RIGHT);
}

static nodis_node *row(lab_item_kind kind, const char *name) { return row_in(table(kind), name); }
static nodis_node *part(lab_item_kind kind, const char *name, int column) { return part_in(table(kind), name, column); }
static nodis_node *checkbox(lab_item_kind kind, const char *name) { return part(kind, name, LAB_TABLE_CHECKBOX); }
static nodis_node *link(lab_item_kind kind, const char *name) { return part(kind, name, 0); }
static nodis_node *menu_button(lab_item_kind kind, const char *name) { return part(kind, name, LAB_TABLE_MENU); }
static const char *const twins[] = {"lab-a", "lab-b", "lab-c", NULL};

static const char *rows_of(lab_item_kind kind) { return rows_in(table(kind)); }
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_done(void) { return !app->form.dialog && outcome_is(""); }
static void forget_outcome(void) { lab_str(one()->changer.outcome, "text", ""); }

/* ------------------------------------------------------- steps: the tables */

/* a count as `models list` writes it: 2688, 12.7K, 3.4M */
static void program_count(long long n, char *out, size_t size) {
    if (n <= 0) snprintf(out, size, "-");
    else if (n < 10000) snprintf(out, size, "%lld", n);
    else if (n < 1000000) snprintf(out, size, "%.1fK", n / 1e3);
    else if (n < 1000000000) snprintf(out, size, "%.1fM", n / 1e6);
    else snprintf(out, size, "%.2fB", n / 1e9);
}

/* each model with what `models list` says of it */
static void at_models(void) {
    const lab_details *d = details();
    char size[48], when[32], want[700 + 2 * LAB_NAME_SIZE];
    size_t i;
    CHECK(says(one()->tab[LAB_ITEMS_MODELS], "title", "Models (3)"));
    CHECK(says(one()->tab[LAB_ITEMS_DATASETS], "title", "Datasets (2)"));
    CHECK(says(one()->tab[LAB_ITEMS_JOBS], "title", "Jobs (2)"));
    /* by their names, and the numbers in these as numbers; the versions of xor are under it, and hidden */
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 xor"));
    CHECK(has(table(LAB_ITEMS_MODELS)->total, "|3 models") && !in_window(table(LAB_ITEMS_MODELS)->pager));
    cli_in_music("models", "list", NULL, NULL);
    CHECK(d->model_count == 5);
    for (i = 0; i < d->model_count; i++) {
        const lab_stored *x = &d->models[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->changed, when, sizeof when);
        char params[32], context[24] = "-"; /* (round 6a: the program's Kind, Parameters and Context) */
        program_count(x->params, params, sizeof params);
        if (x->context > 0) snprintf(context, sizeof context, "%lld", x->context);
        snprintf(want, sizeof want, "  %-28s %-7s v%-4lld %-10s %-10s %-10s %-7s %-14s %s", x->name, x->kind,
                 x->version, size, x->model_kind[0] ? x->model_kind : "-", params, context, x->owner, when);
        CHECK(cli_says(want));
        if (x->is_version) continue;
        snprintf(want, sizeof want, "|%s|%s|%s|%s|%s|%s", x->name, x->versions ? "2 versions" : "", size, x->owner,
                 x->made_by, when);
        if (!x->versions) snprintf(want, sizeof want, "|%s|%s|%s|%s", x->name, size, x->owner, when);
        CHECK(has(row(LAB_ITEMS_MODELS, x->name), want));
    }
    activate(part(LAB_ITEMS_MODELS, "xor", 1), SDLK_RETURN); /* "2 versions" */
}
static int are_versions(void) { return is_laid_out(lab_table_row(table(LAB_ITEMS_MODELS), "xor@second")); }
static unsigned long long checked;
static void at_versions(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 xor xor@first xor@second"));
    CHECK(has(table(LAB_ITEMS_MODELS)->total, "|3 models"));
    /* a status changes nothing about it */
    checked = app->status->last_checked;
    lab_backend_refresh(app->backend);
}
static int is_refreshed(void) { return app->status->last_checked != checked; }
static void close_versions(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 xor xor@first xor@second"));
    click(part(LAB_ITEMS_MODELS, "xor", 1));
}
static int no_versions(void) { return !lab_table_row(table(LAB_ITEMS_MODELS), "xor@second"); }

static void at_datasets(void) {
    const lab_details *d = details();
    char size[48], when[32], want[600 + 2 * LAB_NAME_SIZE];
    size_t i;
    cli_in_music("datasets", "list", NULL, NULL);
    CHECK(d->dataset_count == 2);
    for (i = 0; i < d->dataset_count; i++) {
        const lab_stored *x = &d->datasets[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->created, when, sizeof when);
        snprintf(want, sizeof want, "  %-28s %-10s %-10s %-14s %s", x->name, x->kind, size, x->owner, when);
        CHECK(cli_says(want));
        snprintf(want, sizeof want, "|%s|%s|%s|%s|%s", x->name, x->kind, size, x->owner, when);
        CHECK(has(row(LAB_ITEMS_DATASETS, x->name), want));
    }
    click(link(LAB_ITEMS_DATASETS, SONGS)); /* it opens a view */
}
static int is_dataset(void) { return is_asked(); }
static void at_dataset(void) {
    const lab_stored *x = &details()->datasets[strcmp(details()->datasets[0].name, SONGS) != 0];
    char want[600], when[32];
    lab_format_time(x->created, when, sizeof when);
    snprintf(want, sizeof want, "|" SONGS "|Type|csv|Size|246 B|Uploaded by|sam|Created|%s|", when);
    CHECK(question_has(want) && strlen(x->sha256) == 64);
    snprintf(want, sizeof want, "|SHA-256|%s|Close", x->sha256);
    CHECK(question_has(want) && !strncmp(x->sha256, "0448ef7644", 10));
    answer(0);
}
static int is_no_dialog(void) { return has_focus(link(LAB_ITEMS_DATASETS, SONGS)); }
static void at_jobs(void) {
    const lab_details *d = details();
    char want[600], when[32];
    size_t i;
    CHECK(same_text(rows_of(LAB_ITEMS_JOBS), " j2 j1")); /* the newest first */
    cli_in_music("jobs", "list", NULL, NULL);
    for (i = 0; i < d->job_count; i++) {
        const lab_job *j = &d->jobs[i];
        lab_format_time(j->created, when, sizeof when);
        snprintf(want, sizeof want, "  %-7s %-10s %-11s", j->id, "train", "succeeded");
        CHECK(cli_says(want));
        snprintf(want, sizeof want, "|%s|xor|train|succeeded|" SONGS "|sam|%s", j->id, when);
        CHECK(has(row(LAB_ITEMS_JOBS, j->id), want));
    }
    click(link(LAB_ITEMS_JOBS, "j1")); /* its page */
}
static int is_job(void) { return is_laid_out(app->jobs.one.known); }
static void at_job(void) {
    CHECK(app->pages.current == LAB_PAGE_JOBS && says(app->jobs.one.hero.title, "text", "j1"));
    CHECK(has_focus(app->jobs.one.back));
    close_window();
}

/* ------------------------------------------- steps: sorting and searching */

static void by_name(void) { sort_by(table(LAB_ITEMS_MODELS), 0); }
static int is_by_name(void) { return is_sorted_by(table(LAB_ITEMS_MODELS), 0, 1); }
static void at_by_name(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor and-10 and-9"));
    sort_by(table(LAB_ITEMS_MODELS), 1);
}
static int is_by_versions(void) { return is_sorted_by(table(LAB_ITEMS_MODELS), 1, 0); }
static void at_by_versions(void) {
    CHECK(!strcmp(rows_of(LAB_ITEMS_MODELS) + 14, "xor"));
    search_in(table(LAB_ITEMS_MODELS), "AND");
}
static int are_ands(void) { return total_has(table(LAB_ITEMS_MODELS), "|2 of 3 models"); }
static void at_ands(void) {
    CHECK(!strstr(rows_of(LAB_ITEMS_MODELS), "xor"));
    search_in(table(LAB_ITEMS_MODELS), "@second"); /* a version: its model is there for it */
}
static int is_second(void) { return total_has(table(LAB_ITEMS_MODELS), "|1 of 3 models"); }
static void at_second(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor"));
    activate(part(LAB_ITEMS_MODELS, "xor", 1), SDLK_RETURN);
}
static void at_only_second(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor xor@second"));
    search_in(table(LAB_ITEMS_MODELS), "nothing");
}
static int is_nothing(void) { return is_laid_out(table(LAB_ITEMS_MODELS)->none); }
static void at_nothing(void) {
    CHECK(has(table(LAB_ITEMS_MODELS)->none, "|Nothing here has this in it"));
    CHECK(total_has(table(LAB_ITEMS_MODELS), "|0 of 3 models") && !in_window(table(LAB_ITEMS_MODELS)->table));
    next_tab();
}
static void by_size(void) { sort_by(table(LAB_ITEMS_DATASETS), 2); }
static int is_by_size(void) { return is_sorted_by(table(LAB_ITEMS_DATASETS), 2, 0); }
static void at_by_size(void) {
    CHECK(!strncmp(rows_of(LAB_ITEMS_DATASETS), " " SONGS " other", 27));
    search_in(table(LAB_ITEMS_DATASETS), "other");
}
static int is_other(void) { return total_has(table(LAB_ITEMS_DATASETS), "|1 of 2 datasets"); }
static void at_other(void) {
    CHECK(!strstr(rows_of(LAB_ITEMS_DATASETS), SONGS));
    next_tab();
}
static void by_job(void) { sort_by(table(LAB_ITEMS_JOBS), 0); }
static int is_by_job(void) { return is_sorted_by(table(LAB_ITEMS_JOBS), 0, 0); }
static void at_by_job(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_JOBS), " j1 j2"));
    search_in(table(LAB_ITEMS_JOBS), "j2");
}
static int is_j2(void) { return total_has(table(LAB_ITEMS_JOBS), "|1 of 2 jobs"); }
static void at_j2(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_JOBS), " j2"));
    /* opened again, its tables are as the user sorted them (round 4c, item 8); what was searched for is not kept */
    lab_project_view_open(one(), "");
    lab_app_open_project(app, "music");
}
static int are_models_again(void) { return are_models() && total_has(table(LAB_ITEMS_MODELS), "|3 models"); }
static void at_sorted_again(void) {
    CHECK(is_sorted_by(table(LAB_ITEMS_MODELS), 1, 0) && !strcmp(rows_of(LAB_ITEMS_MODELS) + 14, "xor"));
    CHECK(is_sorted_by(table(LAB_ITEMS_DATASETS), 2, 0) && is_sorted_by(table(LAB_ITEMS_JOBS), 0, 0));
    close_window();
}

/* -------------------------------------------------------- steps: the pages */

static double offset(void) {
    double y = 0;
    nodis_node_get_number(one()->scroll, "offset_y", &y);
    return y;
}

static void at_first_page(void) {
    CHECK(details()->model_count == MANY + VERSIONS);
    CHECK(details()->dataset_count == MANY && details()->job_count == JOBS);
    CHECK(says(one()->tab[LAB_ITEMS_MODELS], "title", "Models (1,000)"));
    CHECK(says(one()->tab[LAB_ITEMS_JOBS], "title", "Jobs (1,200)"));
    CHECK(row_count(table(LAB_ITEMS_MODELS)) == 50 && page_is(table(LAB_ITEMS_MODELS), "Page 1 of 20"));
    CHECK(!strncmp(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 model-4 model-5 ", 30));
    CHECK(nodis_node_state(table(LAB_ITEMS_MODELS)->previous) & NODIS_STATE_DISABLED);
    activate(table(LAB_ITEMS_MODELS)->next, SDLK_RETURN);
}
static int is_page_2(void) { return page_is(table(LAB_ITEMS_MODELS), "Page 2 of 20"); }
/* it begins at the head, which is in view */
static void at_page_2(void) {
    nodis_rect head = nodis_node_rect(table(LAB_ITEMS_MODELS)->table), view = nodis_node_rect(one()->scroll);
    CHECK(offset() > 0 && head.y >= view.y - 1 && head.y < view.y + 100);
    CHECK(row_count(table(LAB_ITEMS_MODELS)) == 50 && !strncmp(rows_of(LAB_ITEMS_MODELS), " model-52 model-53 ", 19));
    sort_by(table(LAB_ITEMS_MODELS), 0); /* the last first, from the first page on */
}
static int is_xor_first(void) { return is_by_name() && page_is(table(LAB_ITEMS_MODELS), "Page 1 of 20"); }
static void open_versions(void) {
    CHECK(has(row(LAB_ITEMS_MODELS, "xor"), "|xor|117 versions|"));
    activate(part(LAB_ITEMS_MODELS, "xor", 1), SDLK_RETURN);
}
static int is_more(void) { return page_is(table(LAB_ITEMS_MODELS), "Page 1 of 23"); }
static void at_more(void) {
    CHECK(!strncmp(rows_of(LAB_ITEMS_MODELS), " xor xor@stage117 xor@stage116 ", 31));
    activate(table(LAB_ITEMS_MODELS)->all, SDLK_SPACE);
}
static void select_page(void) { activate(table(LAB_ITEMS_MODELS)->all, SDLK_SPACE); }
static int is_page_selected(void) { return table(LAB_ITEMS_MODELS)->selected.count == 50; }
static void at_page_selected(void) {
    CHECK(has(table(LAB_ITEMS_MODELS)->tools, "|50 selected|Select all 1,117|Clear|"));
    activate(table(LAB_ITEMS_MODELS)->select_all, SDLK_RETURN);
}
static int are_all_selected(void) { return table(LAB_ITEMS_MODELS)->selected.count == MANY + VERSIONS; }
/* one question, with the name of every model: the versions go with theirs */
static void ask_for_all(void) {
    CHECK(!in_window(table(LAB_ITEMS_MODELS)->select_all));
    activate(bulk_button(items(LAB_ITEMS_MODELS), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
static void at_all_asked(void) {
    /* (round 5e) the server's list, its first lines, and how many more: the versions go with their models (a server
     * before 2.3 cannot list them so: the program lists each version, too) */
    CHECK(delete_asked("Delete 1,000 models?") && question_has("This cannot be undone."));
    CHECK(question_has("\nand-9 · ") && question_has("\nmodel-1000 · ") && question_has(has_preview() ? "\n… and 988 more" : "\n… and 1105 more"));
    answer(0);
}
static int is_kept(void) { return !one()->changer.agreed; }
static void at_kept(void) {
    CHECK(are_all_selected() && !one()->changer.waiting);
    activate(table(LAB_ITEMS_MODELS)->clear, SDLK_RETURN);
}
static int is_clear(void) { return !table(LAB_ITEMS_MODELS)->selected.count; }

/* The side menu opens the list of projects, at its top, wherever the page was; also when another one is in front. */
static void to_projects(void) {
    lab_num(one()->scroll, "offset_y", 500);
    click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button);
}
static int is_first_view(void) {
    return app->pages.current == LAB_PAGE_PROJECTS && is_laid_out(app->projects.items.table.view) && !one()->name[0];
}
static void open_again(void) {
    CHECK(!in_window(one()->view));
    open_music();
}
static void go_home(void) { click(app->sidemenu.entries[LAB_PAGE_HOME].button); }
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }

/* -------------------------------------------------- steps: the selection */

static lab_table *models_table(void) { return table(LAB_ITEMS_MODELS); }
/* a click on a row where nothing of its own is: on its size */
static void click_row(const char *name, SDL_Keymod keys) { click_with(part_in(models_table(), name, 2), keys); }

/* in a window that is as high as all of them */
static void open_high(void) {
    resize_window(1280, 1100);
    open_music();
}

/* These are selected, each after a space, as the window shows it: on the page, in the checkboxes and in all. */
static const char *wanted;
static int is_wanted(void) {
    const lab_table *t = models_table();
    size_t k, count = 0;
    for (k = 0; k < t->named; k++) {
        const nodis_node *box = are_rows_shown(t) ? part_in(t, t->names[k], LAB_TABLE_CHECKBOX) : NULL;
        int is_checked = 0;
        if (!box) return 0;
        nodis_node_get_bool(box, "checked", &is_checked);
        if (is_checked != lab_names_has(&t->selected, t->names[k])) return 0;
        count += is_checked != 0;
    }
    return count == t->selected.count && !strcmp(selected_in(t), wanted);
}

/* The checkbox is as large as its box, so the ring of the focus is right around it, and in the middle of its cell. */
static void check_checkbox(void) {
    const nodis_node *box = checkbox(LAB_ITEMS_MODELS, "and-9");
    nodis_rect r = nodis_node_rect(box), cell = nodis_node_rect(nodis_node_parent((nodis_node *)box));
    CHECK(fabs(r.w - r.h) < 1.5 && r.w <= 20);
    CHECK(fabs((r.x - cell.x) - (cell.x + cell.w - r.x - r.w)) < 1.5);
    CHECK(fabs((r.y - cell.y) - (cell.y + cell.h - r.y - r.h)) < 2.5);
}
static void click_one(void) {
    check_checkbox();
    CHECK(!strcmp(rows_of(LAB_ITEMS_MODELS),
                  " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor"));
    click_row("cli-a", SDL_KMOD_NONE);
    wanted = " cli-a";
}
static void click_another(void) { /* only that one */
    click_row("and-10", SDL_KMOD_NONE);
    wanted = " and-10";
}
static void add_one(void) {
    CHECK(has(models_table()->tools, "|1 selected|Clear|") && !in_window(app->models.one.view));
    click_row("cli-b", SDL_KMOD_CTRL);
    wanted = " and-10 cli-b";
}
static void to_a_range(void) { /* from the last one that was clicked */
    click_row("cli-kept", SDL_KMOD_SHIFT);
    wanted = " cli-b cli-c cli-kept";
}
static void take_one_away(void) {
    click_row("cli-c", SDL_KMOD_CTRL);
    wanted = " cli-b cli-kept";
}
static void check_one(void) {
    click(checkbox(LAB_ITEMS_MODELS, "and-9"));
    wanted = " and-9 cli-b cli-kept";
}
static void check_beside(void) { /* in its cell, but not on it */
    nodis_rect r = nodis_node_rect(nodis_node_parent(checkbox(LAB_ITEMS_MODELS, "cli-old")));
    click_at(r.x + 4, r.y + r.h / 2, 1, SDL_KMOD_NONE);
    wanted = " and-9 cli-b cli-kept cli-old";
}
static void refresh_selected(void) { /* a status changes nothing about it */
    checked = app->status->last_checked;
    lab_backend_refresh(app->backend);
}
static int is_as_before(void) { return is_refreshed() && is_wanted(); }
static void press_all(void) {
    press_with(SDLK_A, SDL_KMOD_CTRL); /* (a checkbox had the focus last) */
    wanted = " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
static void click_last(void) {
    int is_all = 0;
    nodis_node_get_bool(models_table()->all, "checked", &is_all);
    CHECK(is_all && has_focus(models_table()->table));
    click_row("xor", SDL_KMOD_NONE);
    wanted = " xor";
}
static void press_space(void) { /* two rows up */
    press(SDLK_UP);
    press(SDLK_UP);
    press(SDLK_SPACE);
    wanted = " lab-kept xor";
}
static void press_space_again(void) {
    CHECK(is_current(models_table(), "lab-kept"));
    press(SDLK_SPACE);
    wanted = " xor";
}
static void press_all_again(void) { /* with the table's own focus */
    press_with(SDLK_A, SDL_KMOD_CTRL);
    wanted = " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
/* what is under another is a row as any */
static void open_group(void) {
    click(part(LAB_ITEMS_MODELS, "xor", 1));
    wanted = " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
static int is_group_open(void) {
    return are_rows_shown(models_table()) && is_wanted() &&
           strstr(rows_of(LAB_ITEMS_MODELS), " xor xor@first xor@second");
}
static void click_under(void) {
    click_row("xor@first", SDL_KMOD_NONE);
    wanted = " xor@first";
}
static void range_under(void) {
    click_row("xor@second", SDL_KMOD_SHIFT);
    wanted = " xor@first xor@second";
}
/* A closed group hides what is under it, which stays selected. */
static void close_group(void) { click(part(LAB_ITEMS_MODELS, "xor", 1)); }
static int is_group_closed(void) {
    return !strstr(rows_of(LAB_ITEMS_MODELS), "xor@") && are_rows_shown(models_table());
}
static void range_of_three(void) {
    CHECK(models_table()->selected.count == 2);
    click_row("lab-a", SDL_KMOD_NONE);
    wanted = " lab-a";
}
static void whole_range(void) {
    click_row("lab-c", SDL_KMOD_SHIFT);
    wanted = " lab-a lab-b lab-c";
}
/* what is done with a range is what the program does with the same */
static void delete_range(void) {
    activate(bulk_button(items(LAB_ITEMS_MODELS), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
/* (round 5e) Lab's own dialog, from what the program's --dry-run lists: each with its size and the space it frees */
static void agree_range(void) {
    CHECK(delete_asked("Delete 3 models?") && question_has("This cannot be undone."));
    CHECK(question_has("\nlab-a · ") && question_has("\nlab-b · ") && question_has("\nlab-c · "));
    CHECK(!has_preview() || question_has(" · with its 1 saved version"));
    answer(1);
}
static void check_twins(const char *kind);
static void at_range_deleted(void) {
    static const char *const args[] = {"models", "delete", "cli-a", "cli-b", "cli-c", "--yes", NULL};
    CHECK(has(one()->changer.outcome, "|3 models are deleted") && !models_table()->selected.count);
    run_in_music(args);
    check_twins("models");
    close_window();
}

/* A page of many: what Ctrl+A and Shift take is on it, and what is added goes with what the others have. */
static int is_page_all(void) { return models_table()->selected.count == 50 && row_count(models_table()) == 50; }
static void press_page(void) {
    lab_focus(models_table()->table);
    press_with(SDLK_A, SDL_KMOD_CTRL);
}
static void turn_page(void) { activate(models_table()->next, SDLK_RETURN); }
static void add_on_page_2(void) {
    CHECK(!selected_in(models_table())[0] && models_table()->selected.count == 50);
    click_row("model-54", SDL_KMOD_CTRL);
}
static int is_one_more(void) { return !strcmp(selected_in(models_table()), " model-54"); }
static void range_on_page_2(void) {
    CHECK(models_table()->selected.count == 51 && has(models_table()->tools, "|51 selected|"));
    click_row("model-57", SDL_KMOD_SHIFT);
}
static int is_range_on_page_2(void) {
    return !strcmp(selected_in(models_table()), " model-54 model-55 model-56 model-57");
}
/* the keys bring the current row into view, and the wheel turns the page */
static double lowest_offset;
static void press_end(void) {
    CHECK(models_table()->selected.count == 4);
    check_fit(models_table()->table); /* (it is higher than the window) */
    CHECK(nodis_node_rect(models_table()->table).h > nodis_node_rect(one()->scroll).h);
    press(SDLK_END);
}
static int is_in_view(const char *name) {
    nodis_rect r = nodis_node_rect(row(LAB_ITEMS_MODELS, name)), view = nodis_node_rect(one()->scroll);
    return is_current(models_table(), name) && r.y >= view.y - 1 && r.y + r.h <= view.y + view.h + 1;
}
static int is_at_end(void) { return is_in_view("model-101"); }
static void press_home(void) {
    lowest_offset = offset();
    check_fit(models_table()->table); /* the page went there, and not the table */
    press(SDLK_HOME);
}
static int is_at_start(void) { return is_in_view("model-52") && offset() < lowest_offset - 1000; }
/* the same with a key while a checkbox in a row has the focus */
static void focus_checkbox(void) { lab_focus(checkbox(LAB_ITEMS_MODELS, "model-52")); }
static int is_on_checkbox(void) { return has_focus(checkbox(LAB_ITEMS_MODELS, "model-52")); }
static void press_end_there(void) { press(SDLK_END); }
static double before_wheel;
static void wheel_down(void) {
    before_wheel = offset();
    turn_wheel(row(LAB_ITEMS_MODELS, "model-54"), -3);
}
static int is_scrolled(void) { return offset() > before_wheel + 100; }

/* ----------------------------------------------------- steps: the header */

/* From the search on, Tab goes to the choice beside it, if there is one, the checkbox in the header, the header and
 * the rows. */
static void tab_from_search(void) {
    lab_table *t = models_table();
    check_columns_shown(t);
    CHECK(nodis_node_parent(t->all) == t->all_cell && nodis_node_parent(t->all_cell) == header_of(t));
    lab_focus(t->search);
    press(SDLK_TAB);
}
static int is_on_all(void) { return has_focus(models_table()->all); }
static void check_all(void) {
    press(SDLK_SPACE);
    wanted = " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
static int is_all_checked(void) {
    int is_checked = 0;
    nodis_node_get_bool(models_table()->all, "checked", &is_checked);
    return is_checked;
}
/* one that is taken out takes the check away, and the mouse gives it back */
static void uncheck_one(void) {
    CHECK(is_all_checked());
    click(checkbox(LAB_ITEMS_MODELS, "cli-a"));
    wanted = " and-9 and-10 cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
static void click_all(void) {
    CHECK(!is_all_checked());
    click(models_table()->all);
    wanted = " and-9 and-10 cli-a cli-b cli-c cli-kept cli-old lab-a lab-b lab-c lab-kept lab-old xor";
}
static void uncheck_all(void) {
    CHECK(is_all_checked() && is_sorted_by(models_table(), 0, 0)); /* (a click on it does not sort) */
    click(models_table()->all);
    wanted = "";
}
/* neither does one beside it */
static void click_beside_all(void) {
    nodis_rect r = nodis_node_rect(models_table()->all_cell);
    CHECK(!is_all_checked());
    click_at(r.x + 4, r.y + r.h / 2, 1, SDL_KMOD_NONE);
}
static int laid_out;
static int is_settled(void) { return ++laid_out % 4 == 0; }
static void tab_to_header(void) {
    CHECK(is_wanted() && is_sorted_by(models_table(), 0, 0));
    lab_focus(models_table()->all);
    press(SDLK_TAB);
}
static int is_on_header(void) { return has_focus(header_of(models_table())); }
/* it begins at the column of the order */
static void sort_down(void) { press(SDLK_RETURN); }
static int is_down(void) { return is_sorted_by(models_table(), 0, 1); }
static void sort_by_next(void) {
    CHECK(is_on_header() && !strncmp(rows_of(LAB_ITEMS_MODELS), " xor lab-old ", 13));
    press(SDLK_RIGHT);
    press(SDLK_RIGHT);
    press(SDLK_SPACE);
}
static int is_by_third(void) { return is_sorted_by(models_table(), 2, 0); }
static void sort_back(void) {
    press(SDLK_LEFT);
    press(SDLK_LEFT);
    press(SDLK_RETURN);
}
static int is_by_first(void) { return is_sorted_by(models_table(), 0, 0); }
/* the column of the checkboxes is none to sort by */
static void sort_by_none(void) {
    press(SDLK_LEFT);
    press(SDLK_RETURN);
}
static void tab_to_rows(void) {
    CHECK(is_on_header() && is_by_first());
    press(SDLK_TAB);
}
static int is_on_rows(void) { return has_focus(models_table()->table); }

/* the columns, as the window gets narrower and wider; one that the user made wider stays so */
static int width_of_title(size_t column) { return (int)nodis_node_rect(title_of(models_table(), column)).w; }
static void make_narrow(void) { resize_window(700, 700); }
static int is_narrow(void) { return nodis_node_rect(models_table()->table).w < 560 && is_settled(); }
static void at_narrow(void) {
    check_columns_shown(models_table());
    CHECK(is_hidden_cell(title_of(models_table(), 3)) && is_hidden_cell(title_of(models_table(), 4)));
    CHECK(is_on_rows() && are_rows_shown(models_table()));
    resize_window(1500, 1100);
}
static int is_wide(void) { return nodis_node_rect(models_table()->table).w > 1000 && is_settled(); }
static int was_wide;
static void at_wide(void) {
    check_columns_shown(models_table());
    CHECK(!is_hidden_cell(title_of(models_table(), 3)) && !is_hidden_cell(title_of(models_table(), 4)));
    was_wide = width_of_title(0);
    lab_check(nodis_table_set_column_width(models_table()->table, 2, 200)); /* (as a drag of the edge of "Versions") */
}
static int is_wider(void) { return width_of_title(1) == 200 && is_settled(); }
static void at_wider(void) { /* the one that grows gave it the room */
    check_fit(models_table()->table);
    CHECK(width_of_title(0) == was_wide - 86);
    resize_window(1280, 1100);
}
static int is_as_wide(void) { return nodis_node_rect(models_table()->table).w < 1100 && is_settled(); }
static void at_as_wide(void) {
    CHECK(width_of_title(1) == 200);
    check_fit(models_table()->table);
    close_window();
}

/* ------------------------------------------------------------- steps: open */

static void open_model(void) { click(link(LAB_ITEMS_MODELS, "xor")); }
static void refuse_use(void) {
    CHECK(question_has("|Use the project music?|") && question_has("|Cancel|Use it and open"));
    answer(0);
}
static void agree(void) { answer(1); }
static int is_model(void) {
    return app->pages.current == LAB_PAGE_MODELS && is_laid_out(app->models.one.known);
}
static void at_model(void) {
    CHECK(says(app->models.one.hero.title, "text", "xor") && !strcmp(app->status->role_project, "music"));
    CHECK(strstr(cli("project", "show", NULL, NULL), "  music  "));
    click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button);
}
static void open_other(void) { /* a double click, anywhere on the row */
    nodis_rect r = nodis_node_rect(row(LAB_ITEMS_MODELS, "and-9"));
    click_at(r.x + r.w / 2, r.y + r.h / 2, 2, SDL_KMOD_NONE);
}
static void at_model_again(void) {
    CHECK(says(app->models.one.hero.title, "text", "and-9"));
    close_window();
}

/* ------------------------------------------------- steps: what is done */

/* The neuromz program, with something that it cannot do; returns what it said. */
static char *cli_fails(const char *const *more) {
    const char *args[24] = {cli_program, "--profile", "gpu", "--project", "music"};
    int code = 0;
    char *text;
    size_t i;
    for (i = 5; *more && i < COUNT(args) - 1; i++) args[i] = *more++;
    args[i] = NULL;
    text = run_program(args, NULL, &code);
    CHECK(code != 0);
    return text;
}

/* The list has the same names for Lab and for the program: "lab-a" is there when "cli-a" is. */
static void check_twins(const char *kind) {
    static const char *const names[] = {"a", "b", "c", "old", "kept", "old@first", "kept@first", "c@first", "new",
                                        "grown"};
    const char *list = cli_in_music(kind, "list", NULL, NULL);
    char lab[64], program[64];
    size_t i;
    for (i = 0; i < COUNT(names); i++) {
        snprintf(lab, sizeof lab, "  lab-%s ", names[i]);
        snprintf(program, sizeof program, "  cli-%s ", names[i]);
        CHECK(!strstr(list, lab) == !strstr(list, program));
    }
}

/* It is gone, and the page does not know it yet. */
static void delete_behind(const char *kind, const char *name) { cli_in_music(kind, "delete", name, "--yes"); }

static void select_models(void) {
    CHECK(!in_window(table(LAB_ITEMS_MODELS)->tools));
    delete_behind("models", "lab-b");
    delete_behind("models", "cli-b");
    select_these(table(LAB_ITEMS_MODELS), twins);
}
static void delete_models(void) {
    CHECK(same_text(bulk_texts(items(LAB_ITEMS_MODELS)), "|Delete latest…|Delete…"));
    activate(bulk_button(items(LAB_ITEMS_MODELS), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
/* (round 5e) One that is not there: the program deletes none of them, and says why; Lab does the same, before it
 * asks. */
static void at_failed(const char *kind, const char *one_name) {
    static const char *const names[] = {"cli-a", "cli-b", "cli-c"};
    const char *const args[] = {kind, "delete", names[0], names[1], names[2], "--yes", NULL};
    char *said = cli_fails(args), want[200];
    snprintf(want, sizeof want, "no %.*s named 'lab-b'", (int)strlen(kind) - 1, kind);
    CHECK(has(one()->changer.outcome, want) && !is_asked());
    CHECK(said && strstr(said, one_name));
    SDL_free(said);
    check_twins(kind);
}
static void at_models_failed(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 cli-a cli-c cli-kept cli-old lab-a lab-c lab-kept lab-old xor"));
    at_failed("models", "cli-b");
    CHECK(table(LAB_ITEMS_MODELS)->selected.count == 2); /* (lab-b is not there; the others stay selected) */
}
static int is_told(void) { return !is_asked(); }
static void menu_old(void) { open_menu(items(LAB_ITEMS_MODELS), "lab-old"); }
static void delete_latest(void) {
    CHECK(same_text(menu_texts(), "|Copy…|Grow…|Rename…|Delete latest…|Delete…"));
    forget_outcome();
    pick("Delete latest…");
}
static void agree_latest(void) {
    CHECK(delete_asked("Delete the latest state of the model lab-old?") && question_has("\n\nlab-old · "));
    answer(1);
}
static void at_latest(void) {
    CHECK(has(one()->changer.outcome, "|lab-old is back at the newest saved version"));
    {
        static const char *const latest[] = {"models", "delete", "--latest", "cli-old", "--yes", NULL};
        run_in_music(latest);
    }
    check_twins("models");
    forget_outcome();
    open_menu(items(LAB_ITEMS_MODELS), "lab-kept");
}
static void copy_kept(void) { pick("Copy…"); }
static void type_copy(void) {
    type_text("lab-new");
    press(SDLK_RETURN);
}
static void at_copied(void) {
    static const char *const args[] = {"models", "copy", "cli-kept", "cli-new", NULL};
    CHECK(has(one()->changer.outcome, "|lab-kept is copied as lab-new"));
    CHECK(lab_table_row(table(LAB_ITEMS_MODELS), "lab-new"));
    run_in_music(args);
    check_twins("models");
    forget_outcome();
    open_menu(items(LAB_ITEMS_MODELS), "lab-new");
}
static void rename_new(void) { pick("Rename…"); }
static void type_name(void) {
    lab_str(app->form.fields[0], "value", "");
    type_text("lab-b");
    press(SDLK_RETURN);
}
static void at_renamed(void) {
    static const char *const args[] = {"models", "rename", "cli-new", "cli-b", NULL};
    CHECK(has(one()->changer.outcome, "|lab-new is renamed to lab-b"));
    run_in_music(args);
    check_twins("models");
    close_window();
}

static void select_datasets(void) {
    delete_behind("datasets", "lab-b");
    delete_behind("datasets", "cli-b");
    select_these(table(LAB_ITEMS_DATASETS), twins);
}
static void delete_datasets(void) {
    CHECK(same_text(bulk_texts(items(LAB_ITEMS_DATASETS)), "|Delete…"));
    activate(bulk_button(items(LAB_ITEMS_DATASETS), LAB_CHANGE_DELETE_DATASET), SDLK_RETURN);
}
static void at_datasets_failed(void) { at_failed("datasets", "cli-b"); }
static void menu_kept(void) { open_menu(items(LAB_ITEMS_DATASETS), "lab-kept"); }
static void derive(void) {
    CHECK(same_text(menu_texts(), "|Derive…|Delete…"));
    forget_outcome();
    pick("Derive…");
}
static void type_derived(void) {
    char path[1024];
    in_dir(path, sizeof path, "columns.csv");
    CHECK(app->form.count == 2);
    write_table("columns.csv", 40, 1);
    lab_str(app->form.fields[0], "value", path);
    lab_focus(app->form.fields[1]);
    type_text("lab-new");
    press(SDLK_RETURN);
}
/* the same content: its SHA-256 says so */
static void at_derived(void) {
    char path[1024];
    const char *const args[] = {"datasets", "derive", "cli-new", "--from", "cli-kept", "--columns-file", path, NULL};
    in_dir(path, sizeof path, "columns.csv");
    CHECK(has(one()->changer.outcome, "|lab-new is made"));
    run_in_music(args);
    check_twins("datasets");
    forget_outcome();
    lab_backend_refresh(app->backend);
}
static const lab_stored *dataset(const char *name) {
    size_t i;
    for (i = 0; i < details()->dataset_count; i++)
        if (!strcmp(details()->datasets[i].name, name)) return &details()->datasets[i];
    return NULL;
}
static int are_both(void) { return dataset("cli-new") && dataset("lab-new"); }
static void at_both(void) {
    CHECK(same_text(dataset("lab-new")->sha256, dataset("cli-new")->sha256));
    CHECK(strcmp(dataset("lab-new")->sha256, dataset("lab-kept")->sha256));
    close_window();
}

/* ---------------------------------- steps: the datasets' deletes (round 5e) */

/* the server's own deletes of datasets: by the start of their names, and all */
static int has_many(void) { return server_has(&gpu, "datasets-delete-many"); }
static void at_delete_actions(void) {
    CHECK(in_window(one()->upload));
    CHECK(in_window(one()->delete_some) == has_many() && in_window(one()->delete_all) == has_many());
    /* one that was split into parts before round 5e: its size, and theirs */
    {
        const nodis_node *kept = part(LAB_ITEMS_DATASETS, "lab-kept", 3), *old = part(LAB_ITEMS_DATASETS, "lab-old", 3);
        CHECK(has_many() == (kept && strstr(texts(kept), "|2, ") != NULL));
        CHECK(!old || !texts(old)[0]);
    }
    open_menu(items(LAB_ITEMS_DATASETS), "lab-kept");
}
static void delete_kept(void) {
    CHECK(same_text(menu_texts(), "|Derive…|Delete…"));
    forget_outcome();
    pick("Delete…");
}
static void agree_kept(void) {
    CHECK(delete_asked("Delete the dataset lab-kept?") && question_has("\n\nlab-kept · "));
    CHECK(question_has("This cannot be undone.") && !strstr(question(), "cannot be deleted now"));
    CHECK(!has_many() || question_has(" · with its parts lab-kept.p001, lab-kept.p002"));
    answer(1);
}
static void at_kept_deleted(void) {
    static const char *const same[] = {"datasets", "delete", "cli-kept", "--yes", NULL};
    CHECK(has(one()->changer.outcome, "|lab-kept is deleted"));
    CHECK(!has_preview() || has(one()->changer.outcome, " freed"));
    run_in_music(same);
    check_twins("datasets");
    CHECK(!has_many() || (!dataset("lab-kept.p001") && !dataset("lab-kept.p002"))); /* (they go with it) */
    if (!has_many()) return; /* (a server before 2.3: the rest is not offered, and its steps pass by) */
    forget_outcome();
    activate(one()->delete_some, SDLK_RETURN);
}
/* the steps of what a server before 2.3 does not offer: they pass by */
static int is_form_or_old(void) { return !has_many() || is_form(); }
static int is_asked_or_old(void) { return !has_many() || is_asked(); }
static int is_done_or_old(void) { return !has_many() || is_done(); }
static void type_star(void) {
    if (!has_many()) return;
    CHECK(has(app->form.dialog, "|Delete datasets by the start of their names|"));
    type_text("lab-*");
}
static int is_star_refused(void) {
    return !has_many() || (is_form() && has(app->form.note, "|Only the start of the names"));
}
static void type_start(void) {
    if (!has_many()) return;
    lab_str(app->form.fields[0], "value", "");
    type_text("lab-");
    press(SDLK_RETURN);
}
static void agree_start(void) {
    if (!has_many()) return;
    CHECK(delete_asked("Delete the datasets whose names start with lab-?"));
    CHECK(question_has("\nlab-a · ") && question_has("\nlab-c · ") && question_has("\nlab-old · "));
    CHECK(!strstr(question(), "\ncli-a · ")); /* (it may be named where a file stays for it) */
    answer(1);
}
static void at_start_deleted(void) {
    static const char *const same[] = {"datasets", "delete", "cli-*", "--yes", NULL};
    if (!has_many()) return;
    CHECK(has(one()->changer.outcome, "|4 datasets are deleted, ") && has(one()->changer.outcome, " freed"));
    run_in_music(same);
    check_twins("datasets");
    CHECK(!dataset("lab-a") && dataset(SONGS));
    forget_outcome();
    activate(one()->delete_all, SDLK_RETURN);
}
static void at_truncate_asked(void) {
    if (!has_many()) return;
    CHECK(delete_asked("Delete all datasets of music?") && question_has("\n" SONGS " · "));
    answer(0); /* (they stay) */
}
static void at_all_kept(void) {
    CHECK(dataset(SONGS) && !one()->changer.waiting && dataset("lab-kept") == NULL);
    close_window();
}

/* While a job waits for one, the server refuses to delete it; the dialog says so and only closes. */
static void at_queue_datasets(void) {
    CHECK(in_window(one()->delete_all) == has_many());
    open_menu(items(LAB_ITEMS_DATASETS), SONGS);
}
static void delete_songs(void) { pick("Delete…"); }
static void at_songs_blocked(void) {
    if (!has_preview()) { /* (a server before 2.3 lists it, and refuses when it is asked to delete it) */
        CHECK(delete_asked("Delete the dataset " SONGS "?"));
        answer(0);
        return;
    }
    CHECK(question_has("|The dataset " SONGS " cannot be deleted now|"));
    CHECK(question_has(SONGS " is used by ") && question_has("jobs (j") && question_has(": the server refuses to delete it"));
    CHECK(!strstr(question(), "|Delete|") && !strstr(question(), "This cannot be undone"));
    answer(0);
}
static int is_closed(void) { return !is_asked() && !one()->changer.waiting; }
static void at_closed(void) {
    CHECK(dataset(SONGS));
    CHECK(!has_preview() || has(one()->changer.outcome, "|The dataset " SONGS " cannot be deleted now"));
    if (has_many()) activate(one()->delete_all, SDLK_RETURN);
}
static void at_all_blocked(void) {
    if (!has_many()) {
        close_window();
        return;
    }
    CHECK(question_has("|All datasets of music cannot be deleted now|"));
    CHECK(question_has("The project has jobs that wait, run or are paused: "));
    answer(0);
    close_window();
}

/* j1 and j2 have ended, j3 runs, j4 to j8 wait */
static int state_is(const char *id, const char *state) {
    size_t i;
    for (i = 0; i < details()->job_count; i++)
        if (!strcmp(details()->jobs[i].id, id))
            return !strcmp(details()->jobs[i].is_paused ? "paused" : details()->jobs[i].state, state);
    return !state[0];
}
static int same_state(const char *id, const char *state) {
    char want[100];
    snprintf(want, sizeof want, "  %-7s %-10s %-11s", id, "train", state);
    return state_is(id, state) && strstr(cli_in_music("jobs", "list", NULL, NULL), want);
}
static void select_jobs(void) {
    static const char *const names[] = {"j1", "j4", "j5", NULL}; /* (j1 has ended: it cannot be paused or cancelled) */
    CHECK(state_is("j3", "running") || state_is("j3", "preparing"));
    CHECK(state_is("j4", "queued") && state_is("j8", "queued"));
    select_these(table(LAB_ITEMS_JOBS), names);
}
static void pause_jobs(void) {
    CHECK(same_text(bulk_texts(items(LAB_ITEMS_JOBS)), "|Cancel…|Pause|Delete…"));
    activate(bulk_button(items(LAB_ITEMS_JOBS), LAB_CHANGE_PAUSE), SDLK_RETURN);
}
/* the oldest first */
static void agree_pause(void) {
    CHECK(question_has("|Pause 3 jobs?|"));
    CHECK(question_has("\nj1  (train, xor, succeeded)\nj4  (train, xor, queued)\nj5"));
    answer(1);
}
static void at_paused(void) {
    static const char *const args[] = {"jobs", "pause", "j1", NULL};
    char *said = cli_fails(args);
    CHECK(has(one()->changer.outcome, "|2 of 3 jobs are paused") && question_has("|Not paused:\nj1: "));
    CHECK(said && strstr(strstr(said, "j1"), "j1"));
    SDL_free(said);
    CHECK(state_is("j4", "paused") && state_is("j5", "paused"));
    cli_in_music("jobs", "pause", "j6", NULL);
    CHECK(cli_says("j6"));
    CHECK(table(LAB_ITEMS_JOBS)->selected.count == 1); /* what failed is still selected */
    answer(0);
}
static void menu_j4(void) {
    forget_outcome();
    open_menu(items(LAB_ITEMS_JOBS), "j4");
}
static void resume_j4(void) {
    CHECK(same_text(menu_texts(), "|Cancel…|Resume|Start first|Start before…"));
    pick("Resume");
}
static void at_resumed(void) {
    CHECK(has(one()->changer.outcome, "|j4 is resumed") && same_state("j4", "queued"));
    forget_outcome();
    open_menu(items(LAB_ITEMS_JOBS), "j8");
}
static void move_j8(void) { pick("Start first"); }
static void at_moved(void) {
    const char *queue = cli_in_music("jobs", "queue", NULL, NULL);
    CHECK(has(one()->changer.outcome, "|j8 is the first in the queue"));
    CHECK(strstr(queue, "j8") && strstr(queue, "j8") < strstr(queue, "j4"));
    forget_outcome();
    open_menu(items(LAB_ITEMS_JOBS), "j7");
}
static void move_j7(void) { pick("Start before…"); }
static void type_j8(void) {
    type_text("j8");
    press(SDLK_RETURN);
}
static void at_before(void) {
    static const char *const names[] = {"j4", "j5", NULL}; /* (j1 is selected) */
    const char *queue = cli_in_music("jobs", "queue", NULL, NULL);
    CHECK(has(one()->changer.outcome, "|j7 starts before j8") && strstr(queue, "j7") < strstr(queue, "j8"));
    forget_outcome();
    select_these(table(LAB_ITEMS_JOBS), names);
}
static void cancel_jobs(void) { activate(bulk_button(items(LAB_ITEMS_JOBS), LAB_CHANGE_CANCEL), SDLK_RETURN); }
static void agree_cancel(void) {
    CHECK(question_has("|Cancel 3 jobs?|") && question_has("|No|Yes, cancel"));
    answer(1);
}
static void at_cancelled(void) {
    CHECK(has(one()->changer.outcome, "|2 of 3 jobs are cancelled") && question_has("|Not cancelled:\nj1: "));
    cli_in_music("jobs", "cancel", "j6", NULL);
    CHECK(same_state("j4", "cancelled") && same_state("j5", "cancelled"));
    answer(0);
}
static void menu_j5(void) {
    forget_outcome();
    open_menu(items(LAB_ITEMS_JOBS), "j5");
}
static void retry_j5(void) {
    CHECK(same_text(menu_texts(), "|Retry|Delete…"));
    pick("Retry");
}
static void at_retried(void) {
    static const char *const names[] = {"j4", NULL};
    CHECK(has(one()->changer.outcome, "|j5 is queued again") && state_is("j5", "paused"));
    forget_outcome();
    select_these(table(LAB_ITEMS_JOBS), names);
}
static void delete_jobs(void) {
    CHECK(same_text(bulk_texts(items(LAB_ITEMS_JOBS)), "|Retry|Delete…"));
    activate(bulk_button(items(LAB_ITEMS_JOBS), LAB_CHANGE_DELETE_JOB), SDLK_RETURN);
}
static void agree_delete(void) {
    CHECK(question_has("|Delete 2 jobs?|"));
    CHECK(question_has("\nj1  (train, xor, succeeded)\nj4  (train, xor, cancelled)|"));
    answer(1);
}
static void at_jobs_deleted(void) {
    CHECK(has(one()->changer.outcome, "|2 jobs are deleted") && state_is("j1", "") && state_is("j4", ""));
    cli_in_music("jobs", "list", NULL, NULL);
    CHECK(!strstr(rows_of(LAB_ITEMS_JOBS), "j1") && !table(LAB_ITEMS_JOBS)->selected.count);
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ------------------------------------------------- steps: what one may do */

/* neither her own things can be changed by a reader */
static void at_reader(void) {
    CHECK(!strcmp(details()->role, "reader") && !in_window(table(LAB_ITEMS_MODELS)->all));
    CHECK(!checkbox(LAB_ITEMS_MODELS, "anns") && !menu_button(LAB_ITEMS_MODELS, "anns"));
    CHECK(!checkbox(LAB_ITEMS_MODELS, "xor") && !menu_button(LAB_ITEMS_MODELS, "xor"));
    CHECK(!in_window(one()->remove) && !in_window(one()->give));
    next_tab();
}
static void at_reader_datasets(void) {
    CHECK(!checkbox(LAB_ITEMS_DATASETS, SONGS) && !menu_button(LAB_ITEMS_DATASETS, SONGS));
    next_tab();
}
static void at_reader_jobs(void) {
    CHECK(!checkbox(LAB_ITEMS_JOBS, "j1") && !menu_button(LAB_ITEMS_JOBS, "j1"));
    close_window();
}
/* a trainer changes her own, and may make others from all */
static void at_trainer(void) {
    CHECK(!strcmp(details()->role, "trainer") && checkbox(LAB_ITEMS_MODELS, "anns"));
    CHECK(!checkbox(LAB_ITEMS_MODELS, "xor"));
    open_menu(items(LAB_ITEMS_MODELS), "xor");
}
static void at_trainer_menu(void) {
    CHECK(same_text(menu_texts(), "|Copy…|Grow…"));
    press(SDLK_ESCAPE);
    select_page();
}
static int is_own_selected(void) { return table(LAB_ITEMS_MODELS)->selected.count == 1; }
static void at_own_selected(void) {
    CHECK(lab_names_has(&table(LAB_ITEMS_MODELS)->selected, "anns"));
    CHECK(same_text(bulk_texts(items(LAB_ITEMS_MODELS)), "|Delete…"));
    to_jobs();
}

/* --------------------------------- steps: how long a pass of the loop takes */

static void sort_models(int i) { (void)i, sort_by(table(LAB_ITEMS_MODELS), 5); }
static void turn_models(int i) {
    activate(i % 2 ? table(LAB_ITEMS_MODELS)->previous : table(LAB_ITEMS_MODELS)->next, SDLK_RETURN);
}
static void search_models(int i) { search_in(table(LAB_ITEMS_MODELS), i % 2 ? "model" : "9"); }
static void select_models_all(int i) {
    lab_str(table(LAB_ITEMS_MODELS)->search, "value", "");
    if (i % 2) activate(table(LAB_ITEMS_MODELS)->clear, SDLK_RETURN);
    else activate(table(LAB_ITEMS_MODELS)->all, SDLK_SPACE);
}
static void go_to_tab(int i) {
    lab_focus(one()->tabs);
    press(i % 2 ? SDLK_LEFT : SDLK_RIGHT);
}
static void scroll(int i) { lab_num(one()->scroll, "offset_y", i % 2 ? 0 : 600); }
static void go_to_page(int i) { lab_app_show(app, i % 2 ? LAB_PAGE_PROJECTS : LAB_PAGE_HOME); }
static void refresh(int i) { (void)i, lab_backend_refresh(app->backend); }
/* (round 5e: the server lists what a delete frees first, and the question comes when it has: what is measured is the
 * click, and the pass that shows the question, which is closed) */
static void ask_all(int i) {
    lab_table *t = table(LAB_ITEMS_MODELS);
    if (!i) activate(t->all, SDLK_SPACE);
    else if (i == 1) activate(t->select_all, SDLK_RETURN);
    else if (one()->changer.agreed) press(SDLK_ESCAPE); /* (the question is open) */
    else if (!one()->changer.waiting) activate(bulk_button(items(LAB_ITEMS_MODELS), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
/* no question comes any more */
static int is_quiet(void) {
    if (one()->changer.agreed) press(SDLK_ESCAPE);
    return !one()->changer.waiting && !one()->changer.agreed;
}

static const act acts[] = {{"sorting", sort_models},     {"another page", turn_models},
            {"searching", search_models}, {"selecting a page", select_models_all},
            {"another tab", go_to_tab},   {"scrolling", scroll},
            {"another page of Lab", go_to_page}, {"a status", refresh},
            {"a question about all", ask_all}};

static int all_acted(void) { return all_done(acts, COUNT(acts)); }

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"tabs", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_models}, {are_versions, at_versions}, {is_refreshed, close_versions},
      {no_versions, next_tab}, {are_datasets, at_datasets}, {is_dataset, at_dataset}, {is_no_dialog, next_tab},
      {are_jobs, at_jobs}, {is_job, at_job}}},
    {"table", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, by_name}, {is_by_name, at_by_name}, {is_by_versions, at_by_versions},
      {are_ands, at_ands}, {is_second, at_second}, {are_versions, at_only_second}, {is_nothing, at_nothing},
      {are_datasets, by_size}, {is_by_size, at_by_size}, {is_other, at_other}, {are_jobs, by_job},
      {is_by_job, at_by_job}, {is_j2, at_j2}, {are_models_again, at_sorted_again}}},
    {"pages", with_thousands, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_first_page}, {is_page_2, at_page_2}, {is_xor_first, open_versions},
      {is_more, at_more},
      {is_page_selected, at_page_selected}, {are_all_selected, ask_for_all}, {is_asked, at_all_asked},
      {is_kept, at_kept}, {is_clear, to_projects}, {is_first_view, open_again}, {are_models, go_home},
      {is_home, to_projects}, {is_first_view, close_window}}},
    {"select", with_twins, LONG_MS, LONG_MS,
     {{connected, open_high}, {are_models, click_one}, {is_wanted, click_another}, {is_wanted, add_one},
      {is_wanted, to_a_range}, {is_wanted, take_one_away}, {is_wanted, check_one}, {is_wanted, check_beside},
      {is_wanted, refresh_selected}, {is_as_before, press_all}, {is_wanted, click_last}, {is_wanted, press_space},
      {is_wanted, press_space_again}, {is_wanted, press_all_again}, {is_wanted, open_group},
      {is_group_open, click_under}, {is_wanted, range_under}, {is_wanted, close_group},
      {is_group_closed, range_of_three}, {is_wanted, whole_range}, {is_wanted, delete_range},
      {is_asked, agree_range}, {is_done, at_range_deleted}}},
    {"header", with_twins, LONG_MS, LONG_MS,
     {{connected, open_high}, {are_models, tab_from_search}, {is_on_all, check_all}, {is_wanted, uncheck_one},
      {is_wanted, click_all}, {is_wanted, uncheck_all}, {is_wanted, click_beside_all}, {is_settled, tab_to_header},
      {is_on_header, sort_down}, {is_down, sort_by_next}, {is_by_third, sort_back}, {is_by_first, sort_by_none},
      {is_settled, tab_to_rows}, {is_on_rows, make_narrow}, {is_narrow, at_narrow}, {is_wide, at_wide},
      {is_wider, at_wider}, {is_as_wide, at_as_wide}}},
    {"select-pages", with_thousands, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, press_page}, {is_page_all, turn_page}, {is_page_2, add_on_page_2},
      {is_one_more, range_on_page_2}, {is_range_on_page_2, press_end}, {is_at_end, press_home},
      {is_at_start, focus_checkbox}, {is_on_checkbox, press_end_there}, {is_at_end, press_home},
      {is_at_start, wheel_down}, {is_scrolled, close_window}}},
    {"open", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, open_model}, {is_asked, refuse_use}, {is_kept, open_model},
      {is_asked, agree}, {is_model, at_model}, {is_first_view, open_again}, {are_models, open_other},
      {is_model, at_model_again}}},
    {"models", with_twins, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, select_models}, {are_selected, delete_models},
      {is_done, at_models_failed}, {is_told, menu_old}, {is_menu, delete_latest},
      {is_asked, agree_latest}, {is_done, at_latest}, {is_menu, copy_kept}, {is_form, type_copy},
      {is_done, at_copied}, {is_menu, rename_new}, {is_form, type_name}, {is_done, at_renamed}}},
    {"datasets", with_twins, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, next_tab}, {are_datasets, select_datasets},
      {are_selected, delete_datasets}, {is_done, at_datasets_failed},
      {is_told, menu_kept}, {is_menu, derive}, {is_form, type_derived}, {is_done, at_derived}, {are_both, at_both}}},
    {"datasets-delete", with_parts, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, next_tab}, {are_datasets, at_delete_actions}, {is_menu, delete_kept},
      {is_asked, agree_kept}, {is_done, at_kept_deleted}, {is_form_or_old, type_star},
      {is_star_refused, type_start}, {is_asked_or_old, agree_start}, {is_done_or_old, at_start_deleted},
      {is_asked_or_old, at_truncate_asked}, {is_closed, at_all_kept}}},
    {"datasets-blocked", with_queue, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, next_tab}, {are_datasets, at_queue_datasets}, {is_menu, delete_songs},
      {is_asked, at_songs_blocked}, {is_closed, at_closed}, {is_asked_or_old, at_all_blocked}}},
    {"jobs", with_queue, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, to_jobs}, {are_jobs, select_jobs}, {are_selected, pause_jobs},
      {is_asked, agree_pause}, {is_done, look}, {is_asked, at_paused}, {is_told, menu_j4}, {is_menu, resume_j4},
      {is_done, at_resumed}, {is_menu, move_j8}, {is_done, at_moved}, {is_menu, move_j7}, {is_form, type_j8},
      {is_done, at_before}, {are_selected, cancel_jobs}, {is_asked, agree_cancel}, {is_done, look},
      {is_asked, at_cancelled}, {is_told, menu_j5}, {is_menu, retry_j5}, {is_done, at_retried},
      {are_selected, delete_jobs}, {is_asked, agree_delete}, {is_done, at_jobs_deleted}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_reader}, {are_datasets, at_reader_datasets},
      {are_jobs, at_reader_jobs}}},
    {"trainer", with_trainer, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_trainer}, {is_menu, at_trainer_menu},
      {is_own_selected, at_own_selected}, {are_jobs, at_reader_jobs}}},
    {"smooth", with_thousands, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, look}, {all_acted, look}, {is_quiet, close_window}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
