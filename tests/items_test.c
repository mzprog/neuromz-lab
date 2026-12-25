/* items_test.c — what is in a project, on its page: the tables of its models, datasets and jobs show what the neuromz
 * program lists, and what is done with one or with several of them leaves the server as the program's commands do. One
 * scenario of those at the end, as connect_test.
 *
 *   items_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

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
static lab_items *items(void) { return &one()->items; }
static lab_table *table(lab_item_kind kind) { return &items()->tabs[kind].table; }
static const lab_details *details(void) { return app->status->details; }

/* ----------------------------------------------------------- the server */

static void run_in_music(const char *const *more) {
    const char *args[24] = {cli_program, "--profile", "gpu", "--project", "music"};
    size_t i;
    for (i = 5; *more && i < COUNT(args) - 1; i++) args[i] = *more++;
    args[i] = NULL;
    cli_run(args);
}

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

static void open_music(void) { lab_app_open_project(app, "music"); }
static int is_open(void) { return is_laid_out(one()->known); }
static void look(void) {}

/* the tab shows, with what is in it laid out */
static int shows(lab_item_kind kind) { return is_laid_out(table(kind)->view); }
static int are_models(void) { return is_open() && shows(LAB_ITEMS_MODELS); }
static int are_datasets(void) { return shows(LAB_ITEMS_DATASETS); }
static int are_jobs(void) { return shows(LAB_ITEMS_JOBS); }
static void next_tab(void) {
    lab_focus(items()->view);
    press(SDLK_RIGHT);
}
static void to_jobs(void) {
    next_tab();
    press(SDLK_RIGHT);
}

static nodis_node *row(lab_item_kind kind, const char *name) {
    nodis_node *n = lab_table_row(table(kind), name);
    CHECK(n != NULL);
    return n;
}
static nodis_node *part(lab_item_kind kind, const char *name, size_t i) {
    nodis_node *n = nodis_node_first_child(row(kind, name));
    while (i--) n = nodis_node_next_sibling(n);
    return n;
}
static nodis_node *checkbox(lab_item_kind kind, const char *name) { return part(kind, name, 0); }
static nodis_node *link(lab_item_kind kind, const char *name) { return part(kind, name, 1); }
static nodis_node *menu_button(lab_item_kind kind, const char *name) {
    return nodis_node_last_child(row(kind, name));
}
/* (with the keyboard: a row may be further down than the window shows) */
static void activate(nodis_node *n, SDL_Keycode key) {
    CHECK(in_window(n));
    lab_focus(n);
    press(key);
}
/* Select these, one after the other: a key goes to what has the focus when it comes. */
static lab_item_kind select_in;
static const char *const *to_select;
static int pressed;
static void select_these(lab_item_kind kind, const char *const *names) {
    select_in = kind;
    to_select = names;
    pressed = 0;
}
static int are_selected(void) {
    if (!*to_select) return 1;
    if (lab_names_has(&table(select_in)->selected, *to_select)) {
        to_select++;
        pressed = 0;
    } else if (!pressed) {
        activate(checkbox(select_in, *to_select), SDLK_SPACE);
        pressed = 1;
    }
    return 0;
}
static const char *const twins[] = {"lab-a", "lab-b", "lab-c", NULL};

/* the names of the rows, each after a space */
static const char *rows_of(lab_item_kind kind) {
    static char all[8192];
    nodis_node *n = nodis_node_first_child(table(kind)->rows);
    size_t used = 0;
    all[0] = '\0';
    for (; n && used < sizeof all; n = nodis_node_next_sibling(n))
        used += (size_t)snprintf(all + used, sizeof all - used, " %s", lab_row_name(n));
    return all;
}

/* what the menu of a row offers, and choosing one of that */
static void open_menu(lab_item_kind kind, const char *name) { activate(menu_button(kind, name), SDLK_RETURN); }
static int is_menu(void) { return (nodis_node_state(items()->menu) & NODIS_STATE_OPEN) != 0; }
static void choose(const char *text) {
    nodis_node *n = nodis_node_first_child(items()->menu);
    press(SDLK_HOME);
    for (; n && strcmp(texts(n) + 1, text); n = nodis_node_next_sibling(n)) press(SDLK_DOWN);
    CHECK(n != NULL);
    press(SDLK_RETURN);
}
/* the buttons for the selected ones, those that are there */
static const char *bulk_of(lab_item_kind kind) {
    static char all[400];
    const char *shown = table(kind)->selected.count ? strstr(texts(table(kind)->tools), "|Clear") : NULL;
    snprintf(all, sizeof all, "%s", shown ? shown + strlen("|Clear") : "");
    return all;
}
static nodis_node *bulk(lab_item_kind kind, lab_change_kind change) {
    const lab_item_action *a = lab_item_actions(kind);
    size_t i = 0;
    while (a[i].change != change) i++;
    CHECK(in_window(items()->tabs[kind].bulk[i]));
    return items()->tabs[kind].bulk[i];
}
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_done(void) { return !app->form.dialog && outcome_is(""); }
static void forget_outcome(void) { lab_str(one()->outcome, "text", ""); }

/* ------------------------------------------------------- steps: the tables */

/* each model with what `models list` says of it */
static void at_models(void) {
    const lab_details *d = details();
    char size[48], when[32], want[600];
    size_t i;
    CHECK(says(items()->tabs[LAB_ITEMS_MODELS].tab, "title", "Models (3)"));
    CHECK(says(items()->tabs[LAB_ITEMS_DATASETS].tab, "title", "Datasets (2)"));
    CHECK(says(items()->tabs[LAB_ITEMS_JOBS].tab, "title", "Jobs (2)"));
    /* by their names, and the numbers in these as numbers; the versions of xor are under it, and hidden */
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 xor"));
    CHECK(has(table(LAB_ITEMS_MODELS)->total, "|3 models") && !in_window(table(LAB_ITEMS_MODELS)->pager));
    cli_in_music("models", "list", NULL, NULL);
    CHECK(d->model_count == 5);
    for (i = 0; i < d->model_count; i++) {
        const lab_stored *x = &d->models[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->changed, when, sizeof when);
        snprintf(want, sizeof want, "  %-28s %-7s v%-4lld %-10s %-14s %s", x->name, x->kind, x->version, size,
                 x->owner, when);
        CHECK(cli_says(want));
        if (x->is_version) continue;
        snprintf(want, sizeof want, "|%s|%s|%s|%s|%s|%s", x->name, x->versions ? "2 versions" : "", size, x->owner,
                 x->made_by, when);
        if (!x->versions) snprintf(want, sizeof want, "|%s|%s|%s|%s", x->name, size, x->owner, when);
        CHECK(has(row(LAB_ITEMS_MODELS, x->name), want));
    }
    activate(part(LAB_ITEMS_MODELS, "xor", 2), SDLK_RETURN); /* "2 versions" */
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
    click(part(LAB_ITEMS_MODELS, "xor", 2));
}
static int no_versions(void) { return !lab_table_row(table(LAB_ITEMS_MODELS), "xor@second"); }

static void at_datasets(void) {
    const lab_details *d = details();
    char size[48], when[32], want[600];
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
        const lab_project_job *j = &d->jobs[i];
        lab_format_time(j->created, when, sizeof when);
        snprintf(want, sizeof want, "  %-7s %-10s %-11s", j->id, "train", "succeeded");
        CHECK(cli_says(want));
        snprintf(want, sizeof want, "|%s|xor|train|succeeded|" SONGS "|sam|%s", j->id, when);
        CHECK(has(row(LAB_ITEMS_JOBS, j->id), want));
    }
    click(part(LAB_ITEMS_JOBS, "j1", 1)); /* it opens nothing */
}
static void at_no_job(void) {
    CHECK(app->pages.current == LAB_PAGE_PROJECTS && !is_asked() && !app->form.dialog);
    close_window();
}

/* ------------------------------------------- steps: sorting and searching */

static void sort_by(lab_item_kind kind, size_t column) { activate(table(kind)->titles[column], SDLK_RETURN); }
static int is_sorted(lab_item_kind kind, size_t column, const char *title) {
    const char *text = "";
    nodis_node_get_string(table(kind)->titles[column], "text", &text);
    return !strcmp(text, title);
}
static void search(lab_item_kind kind, const char *text) {
    lab_str(table(kind)->search, "value", "");
    lab_focus(table(kind)->search);
    type_text(text);
}
static int total_is(lab_item_kind kind, const char *text) { return strstr(texts(table(kind)->total), text) != NULL; }

static void by_name(void) { sort_by(LAB_ITEMS_MODELS, 0); }
static int is_by_name(void) { return is_sorted(LAB_ITEMS_MODELS, 0, "Name ↓"); }
static void at_by_name(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor and-10 and-9"));
    sort_by(LAB_ITEMS_MODELS, 1);
}
static int is_by_versions(void) { return is_sorted(LAB_ITEMS_MODELS, 1, "Versions ↑"); }
static void at_by_versions(void) {
    CHECK(is_sorted(LAB_ITEMS_MODELS, 0, "Name") && !strcmp(rows_of(LAB_ITEMS_MODELS) + 14, "xor"));
    search(LAB_ITEMS_MODELS, "AND");
}
static int are_ands(void) { return total_is(LAB_ITEMS_MODELS, "|2 of 3 models"); }
static void at_ands(void) {
    CHECK(!strstr(rows_of(LAB_ITEMS_MODELS), "xor"));
    search(LAB_ITEMS_MODELS, "@second"); /* a version: its model is there for it */
}
static int is_second(void) { return total_is(LAB_ITEMS_MODELS, "|1 of 3 models"); }
static void at_second(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor"));
    activate(part(LAB_ITEMS_MODELS, "xor", 2), SDLK_RETURN);
}
static void at_only_second(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " xor xor@second"));
    search(LAB_ITEMS_MODELS, "nothing");
}
static int is_nothing(void) { return is_laid_out(table(LAB_ITEMS_MODELS)->none); }
static void at_nothing(void) {
    CHECK(has(table(LAB_ITEMS_MODELS)->none, "|Nothing here has this in it"));
    CHECK(total_is(LAB_ITEMS_MODELS, "|0 of 3 models") && !in_window(table(LAB_ITEMS_MODELS)->panel));
    next_tab();
}
static void by_size(void) { sort_by(LAB_ITEMS_DATASETS, 2); }
static int is_by_size(void) { return is_sorted(LAB_ITEMS_DATASETS, 2, "Size ↑"); }
static void at_by_size(void) {
    CHECK(!strncmp(rows_of(LAB_ITEMS_DATASETS), " " SONGS " other", 27));
    search(LAB_ITEMS_DATASETS, "other");
}
static int is_other(void) { return total_is(LAB_ITEMS_DATASETS, "|1 of 2 datasets"); }
static void at_other(void) {
    CHECK(!strstr(rows_of(LAB_ITEMS_DATASETS), SONGS));
    next_tab();
}
static void by_job(void) { sort_by(LAB_ITEMS_JOBS, 0); }
static int is_by_job(void) { return is_sorted(LAB_ITEMS_JOBS, 0, "Job ↑"); }
static void at_by_job(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_JOBS), " j1 j2"));
    search(LAB_ITEMS_JOBS, "j2");
}
static int is_j2(void) { return total_is(LAB_ITEMS_JOBS, "|1 of 2 jobs"); }
static void at_j2(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_JOBS), " j2"));
    close_window();
}

/* -------------------------------------------------------- steps: the pages */

static double offset(void) {
    double y = 0;
    nodis_node_get_number(one()->scroll, "offset_y", &y);
    return y;
}
static int page_is(lab_item_kind kind, const char *text) {
    const char *shown = "";
    nodis_node_get_string(table(kind)->page_text, "text", &shown);
    return in_window(table(kind)->pager) && !strcmp(shown, text);
}
static size_t row_count(lab_item_kind kind) { return nodis_node_child_count(table(kind)->rows); }

static void at_first_page(void) {
    CHECK(details()->model_count == MANY + VERSIONS);
    CHECK(details()->dataset_count == MANY && details()->job_count == JOBS);
    CHECK(says(items()->tabs[LAB_ITEMS_MODELS].tab, "title", "Models (1,000)"));
    CHECK(says(items()->tabs[LAB_ITEMS_JOBS].tab, "title", "Jobs (1,200)"));
    CHECK(row_count(LAB_ITEMS_MODELS) == 50 && page_is(LAB_ITEMS_MODELS, "Page 1 of 20"));
    CHECK(!strncmp(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 model-4 model-5 ", 30));
    CHECK(nodis_node_state(table(LAB_ITEMS_MODELS)->previous) & NODIS_STATE_DISABLED);
    activate(table(LAB_ITEMS_MODELS)->next, SDLK_RETURN);
}
static int is_page_2(void) { return page_is(LAB_ITEMS_MODELS, "Page 2 of 20"); }
/* it begins at the head, which is in view */
static void at_page_2(void) {
    nodis_rect head = nodis_node_rect(table(LAB_ITEMS_MODELS)->head), view = nodis_node_rect(one()->scroll);
    CHECK(offset() > 0 && head.y >= view.y - 1 && head.y < view.y + 100);
    CHECK(row_count(LAB_ITEMS_MODELS) == 50 && !strncmp(rows_of(LAB_ITEMS_MODELS), " model-52 model-53 ", 19));
    sort_by(LAB_ITEMS_MODELS, 0); /* the last first, from the first page on */
}
static int is_xor_first(void) { return is_by_name() && page_is(LAB_ITEMS_MODELS, "Page 1 of 20"); }
static void open_versions(void) {
    CHECK(has(row(LAB_ITEMS_MODELS, "xor"), "|xor|117 versions|"));
    activate(part(LAB_ITEMS_MODELS, "xor", 2), SDLK_RETURN);
}
static int is_more(void) { return page_is(LAB_ITEMS_MODELS, "Page 1 of 23"); }
static void at_more(void) {
    CHECK(!strncmp(rows_of(LAB_ITEMS_MODELS), " xor xor@stage117 xor@stage116 ", 31));
    /* the side menu opens the page at its top, wherever it was: also when it shows already */
    lab_num(one()->scroll, "offset_y", 500);
    click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button);
}
static int is_top(void) { return offset() == 0; }
static void scroll_again(void) {
    lab_num(one()->scroll, "offset_y", 500);
    click(app->sidemenu.entries[LAB_PAGE_HOME].button);
}
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }
static void go_back(void) {
    CHECK(offset() > 0);
    click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button);
}
static int is_top_again(void) { return app->pages.current == LAB_PAGE_PROJECTS && is_open() && offset() == 0; }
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
    activate(bulk(LAB_ITEMS_MODELS, LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
static void at_all_asked(void) {
    CHECK(question_has("|Delete 1,000 models?|The saved versions of a model are deleted with it. This cannot be"));
    CHECK(question_has("\nand-9\n") && question_has("\nmodel-1000\n"));
    CHECK(question_has("xor  (with 117 saved versions)"));
    answer(0);
}
static int is_kept(void) { return !one()->agreed; }
static void at_kept(void) {
    CHECK(are_all_selected() && !one()->waiting);
    activate(table(LAB_ITEMS_MODELS)->clear, SDLK_RETURN);
}
static int is_clear(void) { return !table(LAB_ITEMS_MODELS)->selected.count; }

/* ------------------------------------------------------------- steps: open */

static void open_model(void) { click(link(LAB_ITEMS_MODELS, "xor")); }
static void refuse_use(void) {
    CHECK(question_has("|Use the project music?|") && question_has("|Cancel|Use it and open"));
    answer(0);
}
static void agree(void) { answer(1); }
static int is_model(void) {
    return app->pages.current == LAB_PAGE_MODELS && is_laid_out(app->models.one.view) &&
           is_laid_out(app->models.one.cards[0].panel);
}
static void at_model(void) {
    CHECK(says(app->models.one.title, "text", "xor") && !strcmp(app->status->role_project, "music"));
    CHECK(strstr(cli("project", "show", NULL, NULL), "  music  "));
    click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button);
}
static void open_other(void) { click(row(LAB_ITEMS_MODELS, "and-9")); } /* anywhere on the row */
static void at_model_again(void) {
    CHECK(says(app->models.one.title, "text", "and-9"));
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
static void delete_behind(const char *kind, const char *name) { cli_in_music(kind, "delete", name, NULL); }

static void select_models(void) {
    CHECK(!in_window(table(LAB_ITEMS_MODELS)->tools));
    delete_behind("models", "lab-b");
    delete_behind("models", "cli-b");
    select_these(LAB_ITEMS_MODELS, twins);
}
static void delete_models(void) {
    CHECK(same_text(bulk_of(LAB_ITEMS_MODELS), "|Delete latest…|Delete…"));
    activate(bulk(LAB_ITEMS_MODELS, LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
static void agree_models(void) {
    CHECK(question_has("|Delete 3 models?|") && question_has("\nlab-a\nlab-b\nlab-c  (with 1 saved version)|"));
    answer(1);
}
static void at_failed(const char *kind, const char *one_name) {
    static const char *const names[] = {"cli-a", "cli-b", "cli-c"};
    const char *const args[] = {kind, "delete", names[0], names[1], names[2], NULL};
    char *said = cli_fails(args), want[200];
    snprintf(want, sizeof want, "|2 of 3 %s are deleted", kind);
    CHECK(has(one()->outcome, want));
    CHECK(question_has("|Not deleted:\nlab-b: no ") && said && strstr(said, one_name));
    SDL_free(said);
    check_twins(kind);
    answer(0);
}
static void at_models_failed(void) {
    CHECK(same_text(rows_of(LAB_ITEMS_MODELS), " and-9 and-10 cli-a cli-c cli-kept cli-old lab-kept lab-old xor"));
    at_failed("models", "cli-b");
    CHECK(!table(LAB_ITEMS_MODELS)->selected.count); /* (it is not there) */
}
static int is_told(void) { return !is_asked(); }
static void menu_old(void) { open_menu(LAB_ITEMS_MODELS, "lab-old"); }
static void delete_latest(void) {
    CHECK(same_text(texts(items()->menu), "|Copy…|Grow…|Rename…|Delete latest…|Delete…"));
    forget_outcome();
    choose("Delete latest…");
}
static void agree_latest(void) {
    CHECK(question_has("|Delete the latest state of the model lab-old?|A model goes on from its newest saved version"));
    answer(1);
}
static void at_latest(void) {
    CHECK(has(one()->outcome, "|lab-old is back at the newest saved version"));
    cli_in_music("models", "delete", "--latest", "cli-old");
    check_twins("models");
    forget_outcome();
    open_menu(LAB_ITEMS_MODELS, "lab-kept");
}
static void copy_kept(void) { choose("Copy…"); }
static void type_copy(void) {
    type_text("lab-new");
    press(SDLK_RETURN);
}
static void at_copied(void) {
    static const char *const args[] = {"models", "copy", "cli-kept", "cli-new", NULL};
    CHECK(has(one()->outcome, "|lab-kept is copied as lab-new") && lab_table_row(table(LAB_ITEMS_MODELS), "lab-new"));
    run_in_music(args);
    check_twins("models");
    forget_outcome();
    open_menu(LAB_ITEMS_MODELS, "lab-new");
}
static void rename_new(void) { choose("Rename…"); }
static void type_name(void) {
    lab_str(app->form.fields[0], "value", "");
    type_text("lab-b");
    press(SDLK_RETURN);
}
static void at_renamed(void) {
    static const char *const args[] = {"models", "rename", "cli-new", "cli-b", NULL};
    CHECK(has(one()->outcome, "|lab-new is renamed to lab-b"));
    run_in_music(args);
    check_twins("models");
    close_window();
}

static void select_datasets(void) {
    delete_behind("datasets", "lab-b");
    delete_behind("datasets", "cli-b");
    select_these(LAB_ITEMS_DATASETS, twins);
}
static void delete_datasets(void) {
    CHECK(same_text(bulk_of(LAB_ITEMS_DATASETS), "|Delete…"));
    activate(bulk(LAB_ITEMS_DATASETS, LAB_CHANGE_DELETE_DATASET), SDLK_RETURN);
}
static void agree_datasets(void) {
    CHECK(question_has("|Delete 3 datasets?|") && question_has("\nlab-a\nlab-b\nlab-c|"));
    answer(1);
}
static void at_datasets_failed(void) { at_failed("datasets", "cli-b"); }
static void menu_kept(void) { open_menu(LAB_ITEMS_DATASETS, "lab-kept"); }
static void derive(void) {
    CHECK(same_text(texts(items()->menu), "|Derive…|Delete…"));
    forget_outcome();
    choose("Derive…");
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
    CHECK(has(one()->outcome, "|lab-new is made"));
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
    select_these(LAB_ITEMS_JOBS, names);
}
static void pause_jobs(void) {
    CHECK(same_text(bulk_of(LAB_ITEMS_JOBS), "|Cancel…|Pause|Delete…"));
    activate(bulk(LAB_ITEMS_JOBS, LAB_CHANGE_PAUSE), SDLK_RETURN);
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
    CHECK(has(one()->outcome, "|2 of 3 jobs are paused") && question_has("|Not paused:\nj1: "));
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
    open_menu(LAB_ITEMS_JOBS, "j4");
}
static void resume_j4(void) {
    CHECK(same_text(texts(items()->menu), "|Cancel…|Resume|Start first|Start before…"));
    choose("Resume");
}
static void at_resumed(void) {
    CHECK(has(one()->outcome, "|j4 is resumed") && same_state("j4", "queued"));
    forget_outcome();
    open_menu(LAB_ITEMS_JOBS, "j8");
}
static void move_j8(void) { choose("Start first"); }
static void at_moved(void) {
    const char *queue = cli_in_music("jobs", "queue", NULL, NULL);
    CHECK(has(one()->outcome, "|j8 is the first in the queue"));
    CHECK(strstr(queue, "j8") && strstr(queue, "j8") < strstr(queue, "j4"));
    forget_outcome();
    open_menu(LAB_ITEMS_JOBS, "j7");
}
static void move_j7(void) { choose("Start before…"); }
static void type_j8(void) {
    type_text("j8");
    press(SDLK_RETURN);
}
static void at_before(void) {
    static const char *const names[] = {"j4", "j5", NULL}; /* (j1 is selected) */
    const char *queue = cli_in_music("jobs", "queue", NULL, NULL);
    CHECK(has(one()->outcome, "|j7 starts before j8") && strstr(queue, "j7") < strstr(queue, "j8"));
    forget_outcome();
    select_these(LAB_ITEMS_JOBS, names);
}
static void cancel_jobs(void) { activate(bulk(LAB_ITEMS_JOBS, LAB_CHANGE_CANCEL), SDLK_RETURN); }
static void agree_cancel(void) {
    CHECK(question_has("|Cancel 3 jobs?|") && question_has("|No|Yes, cancel"));
    answer(1);
}
static void at_cancelled(void) {
    CHECK(has(one()->outcome, "|2 of 3 jobs are cancelled") && question_has("|Not cancelled:\nj1: "));
    cli_in_music("jobs", "cancel", "j6", NULL);
    CHECK(same_state("j4", "cancelled") && same_state("j5", "cancelled"));
    answer(0);
}
static void menu_j5(void) {
    forget_outcome();
    open_menu(LAB_ITEMS_JOBS, "j5");
}
static void retry_j5(void) {
    CHECK(same_text(texts(items()->menu), "|Retry|Delete…"));
    choose("Retry");
}
static void at_retried(void) {
    static const char *const names[] = {"j4", NULL};
    CHECK(has(one()->outcome, "|j5 is queued again") && state_is("j5", "paused"));
    forget_outcome();
    select_these(LAB_ITEMS_JOBS, names);
}
static void delete_jobs(void) {
    CHECK(same_text(bulk_of(LAB_ITEMS_JOBS), "|Retry|Delete…"));
    activate(bulk(LAB_ITEMS_JOBS, LAB_CHANGE_DELETE_JOB), SDLK_RETURN);
}
static void agree_delete(void) {
    CHECK(question_has("|Delete 2 jobs?|"));
    CHECK(question_has("\nj1  (train, xor, succeeded)\nj4  (train, xor, cancelled)|"));
    answer(1);
}
static void at_jobs_deleted(void) {
    CHECK(has(one()->outcome, "|2 jobs are deleted") && state_is("j1", "") && state_is("j4", ""));
    cli_in_music("jobs", "list", NULL, NULL);
    CHECK(!strstr(rows_of(LAB_ITEMS_JOBS), "j1") && !table(LAB_ITEMS_JOBS)->selected.count);
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ------------------------------------------------- steps: what one may do */

static int is_empty(const nodis_node *n) { return !strcmp(nodis_node_tag(n), "none"); }
/* neither her own things can be changed by a reader */
static void at_reader(void) {
    CHECK(!strcmp(details()->role, "reader") && !in_window(table(LAB_ITEMS_MODELS)->all));
    CHECK(is_empty(checkbox(LAB_ITEMS_MODELS, "anns")) && is_empty(menu_button(LAB_ITEMS_MODELS, "anns")));
    CHECK(is_empty(checkbox(LAB_ITEMS_MODELS, "xor")) && is_empty(menu_button(LAB_ITEMS_MODELS, "xor")));
    CHECK(!in_window(one()->remove) && !in_window(one()->form));
    next_tab();
}
static void at_reader_datasets(void) {
    CHECK(is_empty(checkbox(LAB_ITEMS_DATASETS, SONGS)) && is_empty(menu_button(LAB_ITEMS_DATASETS, SONGS)));
    next_tab();
}
static void at_reader_jobs(void) {
    CHECK(is_empty(checkbox(LAB_ITEMS_JOBS, "j1")) && is_empty(menu_button(LAB_ITEMS_JOBS, "j1")));
    close_window();
}
/* a trainer changes her own, and may make others from all */
static void at_trainer(void) {
    CHECK(!strcmp(details()->role, "trainer") && !is_empty(checkbox(LAB_ITEMS_MODELS, "anns")));
    CHECK(is_empty(checkbox(LAB_ITEMS_MODELS, "xor")));
    open_menu(LAB_ITEMS_MODELS, "xor");
}
static void at_trainer_menu(void) {
    CHECK(same_text(texts(items()->menu), "|Copy…|Grow…"));
    press(SDLK_ESCAPE);
    select_page();
}
static int is_own_selected(void) { return table(LAB_ITEMS_MODELS)->selected.count == 1; }
static void at_own_selected(void) {
    CHECK(lab_names_has(&table(LAB_ITEMS_MODELS)->selected, "anns"));
    CHECK(same_text(bulk_of(LAB_ITEMS_MODELS), "|Delete…"));
    to_jobs();
}

/* --------------------------------- steps: how long a pass of the loop takes */

/* Each is done a few times, there and back; what the computer does besides makes a pass longer now and then. */
static void sort_models(int i) { (void)i, sort_by(LAB_ITEMS_MODELS, 5); }
static void turn_models(int i) {
    activate(i % 2 ? table(LAB_ITEMS_MODELS)->previous : table(LAB_ITEMS_MODELS)->next, SDLK_RETURN);
}
static void search_models(int i) { search(LAB_ITEMS_MODELS, i % 2 ? "model" : "9"); }
static void select_models_all(int i) {
    lab_str(table(LAB_ITEMS_MODELS)->search, "value", "");
    if (i % 2) activate(table(LAB_ITEMS_MODELS)->clear, SDLK_RETURN);
    else activate(table(LAB_ITEMS_MODELS)->all, SDLK_SPACE);
}
static void go_to_tab(int i) {
    lab_focus(items()->view);
    press(i % 2 ? SDLK_LEFT : SDLK_RIGHT);
}
static void scroll(int i) { lab_num(one()->scroll, "offset_y", i % 2 ? 0 : 600); }
static void go_to_page(int i) {
    lab_app_show_top(app, i % 2 ? LAB_PAGE_PROJECTS : LAB_PAGE_HOME);
}
static void refresh(int i) { (void)i, lab_backend_refresh(app->backend); }
static void ask_all(int i) {
    lab_table *t = table(LAB_ITEMS_MODELS);
    if (!i) activate(t->all, SDLK_SPACE);
    else if (i == 1) activate(t->select_all, SDLK_RETURN);
    else if (i % 2) press(SDLK_ESCAPE);
    else activate(bulk(LAB_ITEMS_MODELS, LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}

static const struct {
    const char *what;
    void (*act)(int i);
} acts[] = {{"sorting", sort_models},     {"another page", turn_models},
            {"searching", search_models}, {"selecting a page", select_models_all},
            {"another tab", go_to_tab},   {"scrolling", scroll},
            {"the side menu", go_to_page}, {"a status", refresh},
            {"a question about all", ask_all}};

#define TIMES 8
#define PASSES 25 /* until it is over */
/* All of them were done; the two halves of one (there, and back) are measured apart. */
static int all_acted(void) {
    static size_t act;
    static int i, waited;
    static double least[2] = {1e9, 1e9};
    if (waited) {
        if (++waited < PASSES) return 0;
        least[i % 2] = SDL_min(least[i % 2], longest_pass_ms());
        i++;
    }
    if (i == TIMES) {
        printf("  %-22s %5.1f ms, and back %5.1f ms\n", acts[act].what, least[0], least[1]);
        CHECK(least[0] < SMOOTH_MS && least[1] < SMOOTH_MS);
        least[0] = least[1] = 1e9;
        i = 0;
        act++;
    }
    waited = 1;
    if (act == COUNT(acts)) return 1;
    acts[act].act(i);
    measure_passes();
    return 0;
}

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"tabs", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_models}, {are_versions, at_versions}, {is_refreshed, close_versions},
      {no_versions, next_tab}, {are_datasets, at_datasets}, {is_dataset, at_dataset}, {is_no_dialog, next_tab},
      {are_jobs, at_jobs}, {are_jobs, at_no_job}}},
    {"table", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, by_name}, {is_by_name, at_by_name}, {is_by_versions, at_by_versions},
      {are_ands, at_ands}, {is_second, at_second}, {are_versions, at_only_second}, {is_nothing, at_nothing},
      {are_datasets, by_size}, {is_by_size, at_by_size}, {is_other, at_other}, {are_jobs, by_job},
      {is_by_job, at_by_job}, {is_j2, at_j2}}},
    {"pages", with_thousands, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, at_first_page}, {is_page_2, at_page_2}, {is_xor_first, open_versions},
      {is_more, at_more}, {is_top, scroll_again}, {is_home, go_back}, {is_top_again, select_page},
      {is_page_selected, at_page_selected}, {are_all_selected, ask_for_all}, {is_asked, at_all_asked},
      {is_kept, at_kept}, {is_clear, close_window}}},
    {"open", with_music, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, open_model}, {is_asked, refuse_use}, {is_kept, open_model},
      {is_asked, agree}, {is_model, at_model}, {are_models, open_other}, {is_model, at_model_again}}},
    {"models", with_twins, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, select_models}, {are_selected, delete_models}, {is_asked, agree_models},
      {is_done, look}, {is_asked, at_models_failed}, {is_told, menu_old}, {is_menu, delete_latest},
      {is_asked, agree_latest}, {is_done, at_latest}, {is_menu, copy_kept}, {is_form, type_copy},
      {is_done, at_copied}, {is_menu, rename_new}, {is_form, type_name}, {is_done, at_renamed}}},
    {"datasets", with_twins, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_models, next_tab}, {are_datasets, select_datasets},
      {are_selected, delete_datasets}, {is_asked, agree_datasets}, {is_done, look}, {is_asked, at_datasets_failed},
      {is_told, menu_kept}, {is_menu, derive}, {is_form, type_derived}, {is_done, at_derived}, {are_both, at_both}}},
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
     {{connected, open_music}, {are_models, look}, {all_acted, close_window}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
