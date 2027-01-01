/* models_test.c — the Models page: what it shows is what the neuromz program shows for the same server and user, and
 * what is done there leaves the models as the program's commands do. One scenario of those at the end, as connect_test.
 *
 *   models_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "results.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define MANY 1000
#define VERSIONS 100
#define ANN_TOKEN "ann-" TOKEN

static lab_models_page *page(void) { return &app->models; }
static lab_model_view *one(void) { return &app->models.one; }
static lab_table *list(void) { return &page()->items.table; }
static nodis_node *action(lab_model_action a) { return one()->actions[a]; }

/* ----------------------------------------------------------- the server */

static void train(const char *model, const char *label) {
    char table[1024];
    const char *const args[] = {"-m", model, "train", table, "--inputs", "0-1", "--targets", "2", "--epochs", "2",
                                "--val", "0.25", "--device", "cpu", "--label", label, NULL};
    in_dir(table, sizeof table, "songs.csv");
    run_in_music(args);
}

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

/* A network that was trained twice, with a version of each; a text model with Transformer blocks; both of sam's. ann
 * is there too, in no project but the default one. */
static void with_music(void) {
    static const char *const xor[] = {"new", "2", "3", "1", "--name", "xor", NULL};
    static const char *const names[] = {"new", "text", "8", "8:embed", "8", "8", "96:out", "--vocab", "ascii",
                                        "--items", "--name", "names", NULL};
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_table("songs.csv", 40, 0);
    run_in_music(xor);
    train("xor", "first");
    train("xor", "second");
    run_in_music(names);
    work_in_music("token = " TOKEN);
}

/* the same, and copies of xor and of its first version: one set for Lab, and one for the program */
static void with_twins(void) {
    static const char *const names[] = {"a", "b", "c", "old"};
    static const char *const sides[] = {"lab", "cli"};
    char to[64];
    size_t i, side;
    with_music();
    stop_server(&gpu);
    for (side = 0; side < 2; side++) {
        for (i = 0; i < COUNT(names); i++) {
            snprintf(to, sizeof to, "%s-%s", sides[side], names[i]);
            copy_stored("xor", to);
            snprintf(to, sizeof to, "%s-%s@first", sides[side], names[i]);
            if (i > 1) copy_stored("xor@first", to);
        }
    }
    start_server(&gpu);
    work_in_music("token = " TOKEN);
}

/* ann's role there */
static void with_ann(const char *role) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", role, NULL};
    with_music();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
}
static void with_reader(void) { with_ann("reader"); }
static void with_trainer(void) { with_ann("trainer"); }

/* a thousand models, and one of them with a hundred versions */
static void with_many(void) {
    char name[64];
    int i;
    with_music();
    stop_server(&gpu);
    for (i = 2; i < MANY; i++) {
        snprintf(name, sizeof name, "model-%04d", i);
        copy_stored("names", name);
    }
    for (i = 2; i < VERSIONS; i++) {
        snprintf(name, sizeof name, "xor@stage%d", i + 1);
        copy_stored("xor@first", name);
    }
    start_server(&gpu);
    work_in_music("token = " TOKEN);
}

/* ------------------------------------------------------------------ steps */

static void go_to_page(void) {
    measure_passes();
    CHECK(nodis_node_parent(page()->loading) && !nodis_node_parent(page()->known)); /* (nobody has asked yet) */
    click(app->sidemenu.entries[LAB_PAGE_MODELS].button);
}
static int is_list(void) { return is_laid_out(list()->view) && !one()->name[0] && list()->count; }
static nodis_node *row(const char *name) { return row_in(list(), name); }
static nodis_node *link(const char *name) { return part_in(list(), name, 0); }
/* all about it is there (round 5e: what the list of models tells shows first, and the rest comes after) */
static int is_whole(void) { return !app->status || !app->status->model || !app->status->model->is_partial; }
static int is_open(const char *name) { return !strcmp(one()->name, name) && is_laid_out(one()->known) && is_whole(); }
static int is_xor(void) { return is_open("xor"); }
static int is_names(void) { return is_open("names"); }
static void click_xor(void) { activate(link("xor"), SDLK_RETURN); }

static int said(const char *text) { return outcome_of(&one()->changer, text); }

/* To another tab, with the keyboard; it shows. */
static lab_table *table_of(lab_model_tab tab) {
    return tab == LAB_MODEL_LAYERS     ? &one()->layers
           : tab == LAB_MODEL_VERSIONS ? &one()->versions.table
           : tab == LAB_MODEL_JOBS     ? &one()->jobs
                                       : &one()->settings;
}
static void to_tab(lab_model_tab tab) {
    nodis_node *n = one()->tab[tab];
    int i = 0;
    while ((n = nodis_node_prev_sibling(n)) != NULL) i++;
    lab_check(nodis_node_set_int(one()->tabs, "selected", i ? i - 1 : 1));
    lab_focus(one()->tabs);
    press(i ? SDLK_RIGHT : SDLK_LEFT);
}
static int is_tab(lab_model_tab tab) { return is_laid_out(table_of(tab)->view) && table_of(tab)->count; }
static void to_versions(void) { to_tab(LAB_MODEL_VERSIONS); }
static void to_model_jobs(void) { to_tab(LAB_MODEL_JOBS); }
static void to_settings(void) { to_tab(LAB_MODEL_SETTINGS); }
static int are_versions(void) { return is_tab(LAB_MODEL_VERSIONS); }
static int are_model_jobs(void) { return is_tab(LAB_MODEL_JOBS); }
static int are_settings(void) { return is_tab(LAB_MODEL_SETTINGS); }

static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.send).w > 0; }
static int is_form_gone(void) { return !app->form.dialog; }
/* type into the i-th field, over what it has */
static void fill(size_t i, const char *text) {
    CHECK(is_wide_enough(app->form.fields[i]));
    lab_str(app->form.fields[i], "value", "");
    lab_focus(app->form.fields[i]);
    type_text(text);
}
static int can_send(void) { return !(nodis_node_state(app->form.send) & NODIS_STATE_DISABLED); }

/* ------------------------------------------------------- steps: the list */

static const lab_stored *stored(const char *name) {
    const lab_models *m = app->status->models;
    size_t i;
    for (i = 0; m && i < m->count; i++)
        if (!strcmp(m->all[i].name, name)) return &m->all[i];
    return NULL;
}

/* its size with all its versions */
static long long total_of(const char *name) {
    const lab_models *m = app->status->models;
    long long total = 0;
    size_t i, n = strlen(name);
    for (i = 0; i < m->count; i++)
        if (!strncmp(m->all[i].name, name, n) && (!m->all[i].name[n] || m->all[i].name[n] == '@'))
            total += m->all[i].size;
    return total;
}

/* a count as `models list` writes it: 2688, 12.7K, 3.4M */
static void program_count(long long n, char *out, size_t size) {
    if (n <= 0) snprintf(out, size, "-");
    else if (n < 10000) snprintf(out, size, "%lld", n);
    else if (n < 1000000) snprintf(out, size, "%.1fK", n / 1e3);
    else if (n < 1000000000) snprintf(out, size, "%.1fM", n / 1e6);
    else snprintf(out, size, "%.2fB", n / 1e9);
}

static void check_row(const char *name, const char *params, const char *versions, const char *made_by) {
    const lab_stored *x = stored(name);
    char want[500], size[48], total[48], when[32], kind[40], context[32] = "|-", count[32];
    CHECK(x != NULL);
    if (!x) return;
    lab_format_bytes(x->size, size, sizeof size);
    lab_format_bytes(total_of(name), total, sizeof total);
    lab_format_time(x->changed, when, sizeof when);
    /* (round 6a: Kind and Context: a row has the cells of all columns, however wide the table is, and "-" from a
     * server that does not say them) */
    snprintf(kind, sizeof kind, "|%s", x->model_kind[0] ? x->model_kind : "-");
    if (x->context > 0) snprintf(context, sizeof context, "|%lld", x->context);
    snprintf(want, sizeof want, "|%s%s|%s%s%s|%s|%s|sam%s|%s", name, kind, params, context, versions, size, total,
             made_by, when);
    CHECK(has(row(name), want));
    program_count(x->params, count, sizeof count);
    snprintf(want, sizeof want, "  %-28s %-7s v%-4lld %-10s %-10s %-10s %-7s %-14s %s", name, "server", x->version,
             size, kind + 1, count, context + 1, "sam", when);
    CHECK(cli_says(want));
}

/* the line between what stays at the top and what scrolls under it */
static void check_line(const nodis_node *top, const nodis_node *under) {
    nodis_rect a = nodis_node_rect(top), b = nodis_node_rect(under);
    nodis_color line = {0};
    double width = 0;
    CHECK(nodis_node_get_number(top, "border_bottom", &width) == NODIS_OK && width == 1);
    CHECK(nodis_node_get_color(top, "border_color", &line) == NODIS_OK);
    CHECK(!memcmp(&line, &nodis_window_theme(app->win)->border, sizeof line));
    CHECK(fabs(a.y + a.h - b.y) < 0.01 && fabs(a.w - b.w) < 0.01 && fabs(a.x - b.x) < 0.01);
}

static void at_list(void) {
    CHECK(app->pages.current == LAB_PAGE_MODELS && in_window(page()->new_model));
    CHECK(same_text(texts(page()->head), "|Models|Import…|Upload…|New model"));
    CHECK(has(page()->about, "|The models of the project music"));
    check_line(page()->head, page()->list_view);
    CHECK(same_text(rows_in(list()), " names xor") && total_has(list(), "|2 models"));
    cli_in_music("models", "list", NULL, NULL);
    CHECK(cli_says(" (4):")); /* (with the versions) */
    check_row("names", "2,688", "", "");
    check_row("xor", "13", "|2 versions", "|j2");
    CHECK(app->topbar.model == NULL);
    activate(link("names"), SDLK_RETURN);
}
/* the title is the model's name; Escape is no way back, "Models" above it is, and has the focus */
static void go_back(void) {
    CHECK(says(one()->hero.title, "text", "names") && same_text(texts(one()->way), "|Models|›|names"));
    CHECK(!in_window(page()->head) && in_window(one()->back));
    check_line(nodis_node_parent(one()->way), one()->scroll);
    CHECK(has_focus(one()->back));
    press(SDLK_SPACE);
}
static void at_list_again(void) {
    CHECK(is_current(list(), "names") && in_window(page()->head));
    press(SDLK_RETURN);
}
static void on_used(const char *error, void *user) {
    (void)user;
    CHECK(!error);
}
static void use_default(void) {
    static const lab_change change = {LAB_CHANGE_USE, "", "", "", 0, 0, NULL};
    lab_backend_change(app->backend, &change, on_used, NULL);
}
static int is_empty(void) {
    return !strcmp(texts(page()->about), "|The models of the project default") && is_laid_out(list()->none);
}
static void at_empty(void) {
    CHECK(!one()->name[0] && in_window(page()->list_view) && has(list()->none, "|No models"));
    close_window();
}

/* ------------------------------------------- steps: sorting and searching */

static void by_params(void) { sort_by(list(), 2); } /* (round 6a: after Name and Kind) */
static int is_by_params(void) { return is_sorted_by(list(), 2, 0); }
static void at_by_params(void) {
    CHECK(!strncmp(rows_in(list()), " cli-a", 6) && strstr(rows_in(list()), " xor names"));
    sort_by(list(), 6);
}
static int is_by_total(void) { return is_sorted_by(list(), 6, 0); }
static void again(void) {
    CHECK(strstr(rows_in(list()), " xor names")); /* (two versions; the text) */
    sort_by(list(), 6);
}
static int is_by_total_down(void) { return is_sorted_by(list(), 6, 1); }
static void at_by_total(void) {
    CHECK(!strncmp(rows_in(list()), " names xor ", 11));
    search_in(list(), "LAB-");
}
static int is_found(void) { return total_has(list(), "|4 of 10 models"); }
static void at_found(void) {
    CHECK(!strstr(rows_in(list()), "cli-") && strstr(rows_in(list()), " lab-old"));
    activate(part_in(list(), "lab-old", 4), SDLK_RETURN); /* "1 version" (round 6a: after Kind, Parameters, Context) */
}
static int is_version_there(void) { return is_laid_out(lab_table_row(list(), "lab-old@first")); }
static void at_version_there(void) {
    CHECK(strstr(rows_in(list()), " lab-old lab-old@first"));
    activate(link("lab-old@first"), SDLK_RETURN);
}
static int is_old_first(void) { return is_open("lab-old@first"); }

/* --------------------------------------- steps: what is done from the list */

static lab_items *models(void) { return &page()->items; }
static int is_done(void) { return !app->form.dialog && outcome_of(&page()->changer, ""); }
static int is_outcome(const char *text) { return outcome_of(&page()->changer, text); }
static void forget_outcome(void) { lab_str(page()->changer.outcome, "text", ""); }
static void menu_old(void) { open_menu(models(), "lab-old"); }
static void load_old(void) {
    CHECK(same_text(menu_texts(), "|Load|Copy…|Grow…|Rename…|Reinitialize…|Download…|Delete latest…|Delete…"));
    pick("Load");
}
static void at_old_loaded(void) {
    CHECK(is_outcome("lab-old is the loaded model now") && has(row("lab-old"), "|lab-old · loaded|"));
    CHECK(says(app->topbar.model, "text", "Model: lab-old"));
    forget_outcome();
    menu_old();
}
static void unload_old(void) {
    CHECK(has(models()->menu, "|Unload|Copy…"));
    pick("Unload");
}
static void at_old_unloaded(void) {
    CHECK(is_outcome("lab-old is not loaded any more") && app->topbar.model == NULL);
    forget_outcome();
    menu_old();
}
static void reinit_old(void) { pick("Reinitialize…"); }
static void type_seven(void) {
    type_text("7");
    press(SDLK_RETURN);
}
static void at_old_reinit(void) {
    static const char *const same[] = {"-m", "cli-old", "reinit", "7", NULL};
    run_in_music(same);
    CHECK(is_outcome("lab-old has new random weights") && same_models("lab-old", "cli-old"));
    CHECK(!same_models("lab-old", "xor"));
    forget_outcome();
    menu_old();
}
static void download_old(void) { pick("Download…"); }
static void fill_path(const char *file);
static void type_old_path(void) {
    fill_path("old.nmz");
    press(SDLK_RETURN);
}
static void at_old_downloaded(void) {
    save_model("lab-old", "cli-old.nmz");
    CHECK(is_outcome("lab-old is downloaded to ") && same_files("old.nmz", "cli-old.nmz"));
    forget_outcome();
    activate(part_in(list(), "lab-old", 4), SDLK_RETURN);
}
static void menu_version(void) { open_menu(models(), "lab-old@first"); }
static const char *const with_versions[] = {"lab-c", "lab-old", NULL};
static void at_version_menu(void) {
    CHECK(same_text(menu_texts(), "|Load|Copy…|Grow…|Download…|Delete…"));
    press(SDLK_ESCAPE);
    select_these(list(), with_versions);
}
static void latest_of_both(void) {
    CHECK(same_text(bulk_texts(models()), "|Delete latest…|Delete…"));
    activate(bulk_button(models(), LAB_CHANGE_DELETE_LATEST), SDLK_RETURN);
}
static void agree_both(void) {
    CHECK(question_has("|Delete the latest state of 2 models?|"));
        CHECK(question_has("\nlab-c") && question_has("\nlab-old"));
    answer(1);
}
static void at_both_latest(void) {
    static const char *const same[] = {"models", "delete", "--latest", "cli-c", "cli-old", "--yes", NULL};
    run_in_music(same);
    CHECK(is_outcome("2 models are back at the newest saved version") && !list()->selected.count);
    CHECK(same_models("lab-old", "cli-old") && same_models("lab-c", "cli-c") && same_models("lab-c", "xor@first"));
    forget_outcome();
    cli_in_music("models", "delete", "lab-b", "--yes"); /* it is gone, and the page does not know it yet */
    cli_in_music("models", "delete", "cli-b", "--yes");
}
static const char *const three[] = {"lab-a", "lab-b", "lab-old", NULL};
static const char *const two[] = {"lab-a", "lab-old", NULL};
static void select_three(void) {
    at_both_latest();
    select_these(list(), three);
}
static void delete_three(void) { activate(bulk_button(models(), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN); }
static int exists(const char *model);
/* (round 5e) one of them is not there: the program deletes none of them and says why, and Lab, before it asks */
static void at_none_deleted(void) {
    static const char *const names[] = {"a", "b", "c", "c@first", "old", "old@first"};
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", "models", "delete", "cli-a",
                                "cli-b", "cli-old", "--yes", NULL};
    int code = 0;
    char *text = run_program(args, NULL, &code), lab[40], program[40];
    size_t i;
    CHECK(code != 0 && text && strstr(text, "cli-b") && strstr(text, "nothing deleted"));
    SDL_free(text);
    CHECK(has(page()->changer.outcome, "no model named 'lab-b'") && !is_asked());
    for (i = 0; i < COUNT(names); i++) {
        snprintf(lab, sizeof lab, "lab-%s", names[i]);
        snprintf(program, sizeof program, "cli-%s", names[i]);
        CHECK(exists(lab) == exists(program));
    }
    CHECK(exists("lab-a") && exists("lab-old@first"));
    forget_outcome();
    select_these(list(), two);
}
static void delete_two(void) { activate(bulk_button(models(), LAB_CHANGE_DELETE_MODEL), SDLK_RETURN); }
static void agree_two(void) {
    CHECK(delete_asked("Delete 2 models?") && question_has("This cannot be undone."));
    CHECK(question_has("\nlab-a · ") && question_has("\nlab-old · "));
    CHECK(!has_preview() || question_has(" · with its 1 saved version"));
    answer(1);
}
static void at_two(void) {
    static const char *const names[] = {"a", "b", "c", "c@first", "old", "old@first"};
    static const char *const same[] = {"models", "delete", "cli-a", "cli-old", "--yes", NULL};
    char lab[40], program[40];
    size_t i;
    run_in_music(same);
    CHECK(is_outcome(has_preview() ? "2 models are deleted, " : "2 models are deleted"));
    CHECK(!has_preview() || has(page()->changer.outcome, " freed"));
    for (i = 0; i < COUNT(names); i++) {
        snprintf(lab, sizeof lab, "lab-%s", names[i]);
        snprintf(program, sizeof program, "cli-%s", names[i]);
        CHECK(exists(lab) == exists(program));
    }
    CHECK(exists("lab-c") && !exists("lab-a") && !exists("lab-old@first"));
    close_window();
}

/* --------------------------------------------- steps: a list of a thousand */

static double offset_of(const nodis_node *scroll) {
    double y = 0;
    nodis_node_get_number(scroll, "offset_y", &y);
    return y;
}
static void at_many(void) {
    printf("the first time: %.1f ms\n", longest_pass_ms());
    CHECK(total_has(list(), "|1,000 models") && page_is(list(), "Page 1 of 20"));
    CHECK(row_count(list()) == 50 && !strncmp(rows_in(list()), " model-0002 model-0003 ", 23));
    lab_num(page()->list_view, "offset_y", 0);
}

static void sort_list(int i) { (void)i, sort_by(list(), 6); }
static void turn_list(int i) { activate(i % 2 ? list()->previous : list()->next, SDLK_RETURN); }
static void search_list(int i) { search_in(list(), i % 2 ? "model" : "9"); }
static void select_list(int i) {
    lab_str(list()->search, "value", "");
    if (i % 2) activate(list()->clear, SDLK_RETURN);
    else activate(list()->all, SDLK_SPACE);
}
static void scroll_list(int i) { lab_num(page()->list_view, "offset_y", i % 2 ? 0 : 600); }
static void menu_page(int i) { lab_app_show_top(app, i % 2 ? LAB_PAGE_MODELS : LAB_PAGE_HOME); }
static void refresh(int i) { (void)i, lab_backend_refresh(app->backend); }
static void open_and_close(int i) {
    if (i % 2) lab_models_page_close(page(), "");
    else lab_models_page_open(page(), "xor");
}
static int list_acted(void) {
    static const act acts[] = {{"sorting", sort_list},     {"another page", turn_list}, {"searching", search_list},
                               {"selecting", select_list}, {"scrolling", scroll_list},  {"the side menu", menu_page},
                               {"a status", refresh},      {"a model, and back", open_and_close}};
    return all_done(acts, COUNT(acts));
}
static void at_many_versions(void);
static Uint64 opened_at; /* (ms) */
static void open_xor(void) {
    opened_at = SDL_GetTicks();
    lab_models_page_open(page(), "xor");
    CHECK(is_loading(one()->loading, one()->known, "Loading the model"));
}
/* (round 5e) It shows at once what the list of models tells: the hero, its versions and their sizes; and that the rest
 * is on its way. (Before, the page showed nothing until its structure and its jobs were read too.) */
static int is_xor_painted(void) { return !strcmp(one()->name, "xor") && is_laid_out(one()->known); }
static void at_xor_painted(void) {
    printf("the model page's first paint: %llu ms after it was opened (%s)\n",
           (unsigned long long)(SDL_GetTicks() - opened_at), is_whole() ? "all of it" : "what the list tells");
    CHECK(says(one()->hero.title, "text", "xor") && says(one()->tab[LAB_MODEL_VERSIONS], "title", "Versions (100)"));
    CHECK(is_whole() != in_window(one()->filling));
    CHECK(is_whole() || (has(one()->filling, "|Loading its layers, settings and jobs") &&
                         says(one()->tab[LAB_MODEL_LAYERS], "title", "Layers") && !in_window(action(LAB_MODEL_GROW))));
}
static void at_xor_whole(void) {
    printf("the model page whole: %llu ms after it was opened\n", (unsigned long long)(SDL_GetTicks() - opened_at));
    CHECK(!in_window(one()->filling));
    at_many_versions();
}

static void at_many_versions(void) {
    CHECK(app->status->model->version_count == VERSIONS);
    CHECK(says(one()->tab[LAB_MODEL_VERSIONS], "title", "Versions (100)"));
    CHECK(has(one()->hero.facts, " with its 100 versions)"));
    to_versions();
}
static void at_first_versions(void) {
    CHECK(row_count(&one()->versions.table) == 50);
    CHECK(page_is(&one()->versions.table, "Page 1 of 2") && total_has(&one()->versions.table, "|100 saved versions"));
}
static void sort_versions(int i) { (void)i, sort_by(&one()->versions.table, 0); }
static void turn_versions(int i) {
    activate(i % 2 ? one()->versions.table.previous : one()->versions.table.next, SDLK_RETURN);
}
static void search_versions(int i) { search_in(&one()->versions.table, i % 2 ? "" : "stage9"); }
static void turn_tabs(int i) {
    lab_focus(one()->tabs);
    press(i % 2 ? SDLK_LEFT : SDLK_RIGHT);
}
static void scroll_model(int i) { lab_num(one()->scroll, "offset_y", i % 2 ? 0 : 600); }
static int model_acted(void) {
    static const act acts[] = {{"sorting versions", sort_versions}, {"their other page", turn_versions},
                               {"searching them", search_versions}, {"another tab", turn_tabs},
                               {"scrolling", scroll_model},         {"a status", refresh}};
    return all_done(acts, COUNT(acts));
}
static void ask_to_delete(void) { activate(action(LAB_MODEL_DELETE), SDLK_RETURN); }
static void at_long_question(void) {
    CHECK(delete_asked("Delete the model xor?") && question_has("\n\nxor · ") && question_has("|Cancel|Delete"));
    CHECK(!has_preview() || question_has(" · with its 100 saved versions|"));
    answer(0);
}
static int is_not_asked(void) { return !one()->changer.agreed; }

/* What takes time shows that it goes on at once, where the user is, until it ends (round 4c, item 2): two versions at
 * the end of the page, the page scrolled down to them, deleted. */
static char far[2][LAB_TABLE_NAME];
static const char *far_names[3];
static void pick_far(void) {
    const lab_table *t = &one()->versions.table;
    CHECK(t->named == 50);
    snprintf(far[0], sizeof far[0], "%s", t->names[t->named - 2]);
    snprintf(far[1], sizeof far[1], "%s", t->names[t->named - 1]);
    far_names[0] = far[0], far_names[1] = far[1], far_names[2] = NULL;
    select_these(&one()->versions.table, far_names);
}
static void delete_far(void) {
    lab_num(one()->scroll, "offset_y", 100000); /* (at the end of the page, where they are) */
    activate(bulk_button(&one()->versions, LAB_CHANGE_DELETE_MODEL), SDLK_RETURN);
}
static void agree_far(void) {
    CHECK(question_has("|Delete 2 saved versions?|"));
    answer(1);
}
static int is_answered(void) { return !one()->changer.agreed; }
static void at_answered(void) { /* at once, in the bar at the bottom, which shows wherever the page is scrolled to */
    CHECK(one()->changer.waiting && in_window(app->statusbar.work) && is_seen(app->statusbar.bar));
    CHECK(has(app->statusbar.work, "|Working on 2 saved versions…") && in_window(one()->versions.busy));
    CHECK(says(one()->versions.busy, "text", "Working on 2 saved versions…")); /* (and where it was asked for) */
}
static int are_far_gone(void) {
    return !one()->changer.waiting && lab_table_find(&one()->versions.table, far[0]) == one()->versions.table.count;
}
static void at_far_gone(void) {
    CHECK(!in_window(app->statusbar.work) && !in_window(one()->versions.busy));
    CHECK(total_has(&one()->versions.table, "|98 saved versions"));
    close_window();
}

/* The side menu opens the list, at its first page and its top, whatever the page showed; also from another page. */
static void leave_by_menu(void) {
    lab_num(one()->scroll, "offset_y", 300);
    click(app->sidemenu.entries[LAB_PAGE_MODELS].button);
}
static int is_first_view(void) {
    return app->pages.current == LAB_PAGE_MODELS && is_list() && page_is(list(), "Page 1 of 20") &&
           offset_of(page()->list_view) == 0;
}
static void at_first_view(void) {
    CHECK(in_window(page()->head) && !in_window(one()->view));
    activate(list()->next, SDLK_RETURN);
}
static int is_page_two(void) { return page_is(list(), "Page 2 of 20"); }
static void scroll_and_leave(void) {
    lab_num(page()->list_view, "offset_y", 500);
    click(app->sidemenu.entries[LAB_PAGE_MODELS].button);
}
static void open_version(void) { lab_models_page_open(page(), "xor@first"); }
static int is_first_version(void) { return is_open("xor@first"); }
static void go_home(void) { click(app->sidemenu.entries[LAB_PAGE_HOME].button); }
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }

/* --------------------------------------------------- steps: all about one */

/* every layer as `show --full` prints it, on the first tab */
static void check_layers(const char *name) {
    const lab_model *m = app->status->model;
    const char *const show[] = {"-m", name, "show", "--full", NULL};
    char want[300], count[32], number[16];
    size_t i;
    run_in_music(show);
    CHECK(m->layer_count == row_count(&one()->layers) && m->layer_count > 0);
    for (i = 0; i < m->layer_count; i++) {
        lab_format_count(m->layers[i].params, count, sizeof count);
        snprintf(number, sizeof number, "%d", (int)i);
        snprintf(want, sizeof want, "|%s|%s|%s", number, m->layers[i].description, count);
        CHECK(same_text(texts(row_in(&one()->layers, number)), want));
        if (m->layers[i].params)
            snprintf(want, sizeof want, "[layer %d]  %-58s %lld params", (int)i, m->layers[i].description,
                     m->layers[i].params);
        else snprintf(want, sizeof want, "[layer %d]  %s\n", (int)i, m->layers[i].description);
        CHECK(cli_says(want));
    }
    snprintf(want, sizeof want, "parameters   %lld\n", m->about.params);
    CHECK(cli_says(want));
}

/* every setting, each with a button if it may be changed */
static void check_settings(const char *name, int may_change) {
    const lab_model *m = app->status->model;
    const char *const show[] = {"-m", name, "show", "--full", NULL};
    char value[200], want[300];
    size_t i;
    run_in_music(show);
    CHECK(m->setting_count >= 24 && row_count(&one()->settings) == m->setting_count);
    for (i = 0; i < 24; i++) { /* those of training */
        nodis_node *n = row_in(&one()->settings, m->settings[i].name),
                   *edit = part_in(&one()->settings, m->settings[i].name, LAB_TABLE_MENU);
        value_in(n, m->settings[i].name, value, sizeof value);
        snprintf(want, sizeof want, " %-13s %s\n", m->settings[i].name, value);
        CHECK(value[0] && cli_says(want));
        CHECK(may_change ? edit && says(edit, "text", "Edit") : !edit);
    }
}

static void at_xor(void) {
    const lab_model *m = app->status->model;
    const lab_stored *x = &m->about;
    char want[600], size[48], total[48], when[32], kind[48];
    CHECK(says(one()->hero.title, "text", "xor") && !texts(one()->hero.marks)[0]);
    lab_format_bytes(x->size, size, sizeof size);
    lab_format_bytes(total_of("xor"), total, sizeof total);
    lab_format_time(x->changed, when, sizeof when);
    /* (round 6a, model-summary: its kind first, as the server says it) */
    snprintf(kind, sizeof kind, "%s%s", x->model_kind, x->model_kind[0] ? " model · " : "");
    CHECK(!server_has(&gpu, "model-summary") || !strcmp(x->model_kind, "regression"));
    snprintf(want, sizeof want, "|%s13 parameters · %s (%s with its 2 versions) · loss %.6g · val loss %.6g · made by j2"
                                " · owner sam · changed %s", kind, size, total, x->loss, x->val, when);
    if (isnan(x->loss)) snprintf(want, sizeof want, "|%s13 parameters · %s (%s with its 2 versions) · made by j2 · owner "
                                                    "sam · changed %s", kind, size, total, when);
    CHECK(same_text(texts(one()->hero.facts), want));
    CHECK(m->layer_count == 4 && says(one()->tab[LAB_MODEL_LAYERS], "title", "Layers (4)"));
    CHECK(says(one()->tab[LAB_MODEL_VERSIONS], "title", "Versions (2)"));
    CHECK(says(one()->tab[LAB_MODEL_JOBS], "title", "Jobs (2)"));
    check_layers("xor");
    CHECK(!(nodis_node_state(one()->details) & NODIS_STATE_OPEN)); /* (closed at first) */
    CHECK(has(one()->lines, "|Input|2 (2 values per sample)|"));
    CHECK(has(one()->lines, "|Outputs|1|Training steps|4|Optimizer state|SGD's velocity"));
    CHECK(has(one()->lines, "|Kept|on the server|Changes|"));
    CHECK(cli_says("2 (2 value(s) per sample)") && cli_says("steps        4 "));
    to_versions();
}
/* the newest first, each with what its job ended with */
static void at_versions(void) {
    const lab_model *m = app->status->model;
    char want[600], size[48], when[32];
    size_t i;
    CHECK(m->version_count == 2 && same_text(rows_in(&one()->versions.table), " xor@second xor@first"));
    for (i = 0; i < m->version_count; i++) {
        const lab_stored *x = &m->versions[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->changed, when, sizeof when);
        CHECK(!isnan(x->loss) && !isnan(x->val));
        snprintf(want, sizeof want, "|%s%s|%.6g|%.6g|%s|sam|%s|%s", x->name, x->is_weights_only ? " · weights only" : "",
                 x->loss, x->val, size, x->made_by, when);
        CHECK(has(row_in(&one()->versions.table, x->name), want));
        cli_in_music("--json", "jobs", "show", x->made_by);
        CHECK(cli_says(x->name) && cli_has_result("loss", x->loss) && cli_has_result("val_loss", x->val));
    }
    cli_in_music("models", "list", NULL, NULL);
    CHECK(cli_says("  xor@first ") && cli_says("  xor@second "));
    to_model_jobs();
}
/* the newest first */
static void at_model_jobs(void) {
    const lab_model *m = app->status->model;
    char want[400], when[32];
    size_t i;
    cli_in_music("status", "xor", NULL, NULL);
    CHECK(m->job_count == 2 && same_text(rows_in(&one()->jobs), " j2 j1"));
    for (i = 0; i < m->job_count; i++) {
        const lab_job *j = &m->jobs[i];
        lab_format_time(j->created, when, sizeof when);
        CHECK(cli_says(j->id) && cli_says(j->version) && cli_says(j->dataset));
        snprintf(want, sizeof want, "|%s|train|succeeded|done in ", j->id);
        CHECK(has(row_in(&one()->jobs, j->id), want) && has(row_in(&one()->jobs, j->id), when));
        CHECK(has(row_in(&one()->jobs, j->id), j->version) && has(row_in(&one()->jobs, j->id), j->dataset));
    }
    CHECK(!strcmp(m->jobs[0].version, "xor@second") && m->jobs[0].created >= m->jobs[1].created); /* (round 6a: whole) */
    sort_by(&one()->jobs, 0); /* by their numbers */
}
static int is_by_job(void) { return is_sorted_by(&one()->jobs, 0, 0); }
static void at_by_job(void) {
    CHECK(same_text(rows_in(&one()->jobs), " j1 j2"));
    to_settings();
}
static void at_settings(void) {
    check_settings("xor", 1);
    CHECK(has(row_in(&one()->settings, "normalize"), "|normalize|none|Edit"));
    to_versions();
}
static void click_second_version(void) { activate(part_in(&one()->versions.table, "xor@second", 0), SDLK_RETURN); }
static int is_second(void) { return is_open("xor@second"); }
static void at_version(void) {
    CHECK(says(one()->hero.title, "text", "xor@second") && has_focus(one()->back));
    CHECK(same_text(texts(one()->way), "|Models|›|xor|›|@second"));
    CHECK(!in_window(one()->tab[LAB_MODEL_VERSIONS]) && has(one()->hero.facts, " · loss ") &&
          !strstr(texts(one()->hero.facts), "with its"));
    check_layers("xor@second");
    /* it stays as it is, but for other models that are made of it */
    CHECK(in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_COPY)) && in_window(action(LAB_MODEL_GROW)));
    CHECK(in_window(action(LAB_MODEL_DOWNLOAD)) && in_window(action(LAB_MODEL_DELETE)));
    CHECK(!in_window(action(LAB_MODEL_RENAME)) && !in_window(action(LAB_MODEL_REINIT)));
    CHECK(!in_window(action(LAB_MODEL_DELETE_LATEST)));
    to_settings();
}
static void at_version_settings(void) {
    check_settings("xor@second", 0);
    activate(one()->to_model, SDLK_RETURN); /* back to the model, */
}
static void at_xor_again(void) {
    CHECK(same_text(texts(one()->way), "|Models|›|xor") && in_window(one()->tab[LAB_MODEL_VERSIONS]));
    CHECK(has_focus(one()->back));
    CHECK(is_sorted_by(&one()->jobs, 0, 0)); /* (opened again, as the user sorted it: round 4c, item 8) */
    press(SDLK_RETURN); /* and to the list */
}
static void open_names(void) {
    CHECK(is_current(list(), "xor"));
    activate(link("names"), SDLK_RETURN);
}
static void at_names(void) {
    check_layers("names");
    CHECK(has(one()->lines, "|Input|text: character ids, any number of them, one item per line|"));
    CHECK(has(one()->lines,
              "|Vocabulary|96 characters|In one line|text 8 -> embed 8 -> block 8 -> block 8 -> out 96|"));
    CHECK(cli_says("one item per line") && cli_says("96 characters") &&
          cli_says("text 8 -> embed 8 -> block 8 -> block 8 -> out 96"));
    CHECK(!in_window(action(LAB_MODEL_DELETE_LATEST)) && has(one()->hero.facts, " · made by no job · "));
    CHECK(!strstr(texts(one()->hero.facts), "with its"));
        CHECK(says(one()->tab[LAB_MODEL_VERSIONS], "title", "Versions (0)"));
    to_settings();
}
static void at_names_settings(void) {
    static const char *const rows[] = {"length|none", "temperature|none", "end|-", "chat-user|-", "chat-agent|-"};
    size_t i;
    for (i = 0; i < COUNT(rows); i++) CHECK(has(one()->settings.table, rows[i]));
    to_versions();
}
static int is_no_version(void) { return is_laid_out(one()->versions.table.none); }
static void at_no_version(void) {
    CHECK(has(one()->versions.table.none, "|No saved versions"));
    to_model_jobs();
}
static int is_no_job(void) { return is_laid_out(one()->jobs.none); }
static void at_no_job(void) {
    CHECK(has(one()->jobs.none, "|No jobs"));
    close_window();
}

/* ------------------------------------------------------ steps: the commands */

static int exists(const char *model) {
    char want[100];
    snprintf(want, sizeof want, "  %-28s ", model);
    return strstr(cli_in_music("models", "list", NULL, NULL), want) != NULL;
}

static void load_xor(void) { click(action(LAB_MODEL_LOAD)); }
static int is_loaded(void) { return said("xor is the loaded model now"); }
static void at_loaded(void) {
    CHECK(app->topbar.model && says(app->topbar.model, "text", "Model: xor") && has(one()->hero.marks, "|loaded"));
    CHECK(!in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_UNLOAD)));
    click(action(LAB_MODEL_COPY));
}
static void type_copy(void) {
    CHECK(has_focus(app->form.fields[0]) && !can_send());
    type_text("names");
    press(SDLK_RETURN);
}
static int is_refused(void) { return is_form() && !app->form.is_waiting && strstr(texts(app->form.note), "names"); }
static void type_other(void) { /* (one of this name is there, and nobody said that it goes) */
    CHECK(has(app->form.note, "exists"));
    fill(0, "lab-copy");
    press(SDLK_RETURN);
}
static int is_copied(void) { return said("xor is copied as lab-copy"); }
static void at_copied(void) {
    cli_in_music("models", "copy", "xor", "cli-copy");
    CHECK(same_models("lab-copy", "cli-copy") && stored("lab-copy") && !stored("lab-copy")->versions);
    click(action(LAB_MODEL_RENAME));
}
static void type_rename(void) {
    CHECK(says(app->form.fields[0], "value", "xor") && !can_send());
    fill(0, "xor-2");
    press(SDLK_RETURN);
}
static int is_renamed(void) { return is_open("xor-2") && said("xor is renamed to xor-2"); }
static void at_renamed(void) {
    CHECK(says(app->topbar.model, "text", "Model: xor-2") && has(one()->hero.marks, "|loaded"));
    CHECK(exists("xor-2") && exists("xor-2@first") && exists("xor-2@second") && !exists("xor"));
    click(action(LAB_MODEL_REINIT));
}
static void type_seed(void) {
    CHECK(can_send() && has(app->form.dialog, "|xor-2 gets new random weights: what it has learned is lost."));
    type_text("7");
    press(SDLK_RETURN);
}
static int is_reinit(void) { return said("xor-2 has new random weights"); }
static void set_rate(void) {
    static const char *const same[] = {"-m", "cli-copy", "reinit", "7", NULL};
    run_in_music(same);
    CHECK(same_models("xor-2", "cli-copy"));
    to_settings();
}
static void edit_rate(void) { activate(part_in(&one()->settings, "lr", LAB_TABLE_MENU), SDLK_RETURN); }
static void type_wrong_rate(void) {
    CHECK(has(app->form.dialog, "|Edit lr|") && has(app->form.dialog, "|A number|"));
    CHECK(says(app->form.fields[0], "value", "0.5") && has_focus(app->form.fields[0]) && can_send());
    fill(0, "much");
    press(SDLK_RETURN);
}
/* the dialog says why, and stays */
static int is_set_refused(void) { return is_form() && !app->form.is_waiting && strstr(texts(app->form.note), "lr"); }
static void set_right(void) {
    const char *const same[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", "cli-copy", "set",
                                "lr", "much", NULL};
    int code = 0;
    char *text = run_program(same, NULL, &code);
    CHECK(code != 0 && text && strstr(text, "lr"));
    SDL_free(text);
    CHECK(says(app->form.fields[0], "value", "much") && has(row_in(&one()->settings, "lr"), "|lr|0.5|Edit"));
    fill(0, "0.25");
    press(SDLK_RETURN);
}
static int is_set(void) { return is_form_gone() && said("lr is changed"); }
static void at_set(void) {
    static const char *const same[] = {"-m", "cli-copy", "set", "lr", "0.25", NULL};
    run_in_music(same);
    CHECK(same_models("xor-2", "cli-copy") && has(row_in(&one()->settings, "lr"), "|lr|0.25|Edit"));
    CHECK(are_settings()); /* (it is still this tab) */
    activate(part_in(&one()->settings, "optimizer", LAB_TABLE_MENU), SDLK_RETURN);
}
static void type_optimizer(void) {
    CHECK(has(app->form.dialog, "|Edit optimizer|") && has(app->form.dialog, "|sgd, adam or adamw|"));
    fill(0, "adam");
    press(SDLK_RETURN);
}
static int is_optimizer(void) { return is_form_gone() && said("optimizer is changed"); }
static void at_optimizer(void) {
    static const char *const same[] = {"-m", "cli-copy", "set", "optimizer", "adam", NULL};
    run_in_music(same);
    CHECK(same_models("xor-2", "cli-copy"));
    activate(action(LAB_MODEL_DELETE_LATEST), SDLK_RETURN);
}
static void at_latest_question(void) {
    CHECK(delete_asked("Delete the latest state of xor-2?") && question_has(" This cannot be undone.\n\nxor-2 · "));
    CHECK(question_has("|Cancel|Delete"));
    /* what it frees, or why that is nothing: the server's words */
    CHECK(!has_preview() || strstr(question(), " · the current state only: it goes on from xor-2@second, which stays|") ||
          question_has(" · frees 0 B: it is a copy of its newest version now"));
    answer(1);
}
static int is_latest_gone(void) { return said("The latest state of xor-2 is deleted: it goes on from xor-2@"); }
/* (round 6a, 1d) It goes on from the version that the server names, which Lab says. A round-4a server gives each record
 * of a renamed model the time of its own write: on a slow disk the second can change between two of them, and @first
 * is then the newest (once in five runs of the suite). A server since round 5c gives them one time, and then it is
 * @second, as it is with delete-preview (round 5e). */
static void at_latest_gone(void) {
#define GONE "The latest state of xor-2 is deleted: it goes on from "
    const char *from = said(GONE "xor-2@first, its newest version") ? "xor-2@first" : "xor-2@second";
    CHECK(said(GONE "xor-2@first, its newest version") || said(GONE "xor-2@second, its newest version"));
#undef GONE
    CHECK(!has_preview() || !strcmp(from, "xor-2@second"));
    if (strcmp(from, "xor-2@second")) fprintf(stderr, "  (the server took %s for the newest version)\n", from);
    CHECK(same_models("xor-2", from) && exists("xor-2@first") && exists("xor-2@second"));
    to_versions();
}
static void menu_first(void) {
    open_menu(&one()->versions, "xor-2@first");
}
static void see_first(void) {
    CHECK(same_text(menu_texts(), "|Load|Copy…|Grow…|Download…|Delete…"));
    press(SDLK_ESCAPE);
    activate(part_in(&one()->versions.table, "xor-2@first", 0), SDLK_RETURN);
}
static int is_first(void) { return is_open("xor-2@first"); }
static void delete_version(void) { click(action(LAB_MODEL_DELETE)); }
static void at_version_question(void) {
    CHECK(delete_asked("Delete the version xor-2@first?") && question_has("\n\nxor-2@first · "));
    CHECK(question_has("|Cancel|Delete"));
    answer(1);
}
static int is_notice(const char *text) { return is_list() && outcome_of(&page()->changer, text); }
static int is_version_gone(void) { return is_notice("xor-2@first is deleted"); }
static void open_last(void) {
    CHECK(!exists("xor-2@first") && exists("xor-2@second") && exists("xor-2") && has(row("xor-2"), "|1 version|"));
    activate(link("xor-2"), SDLK_RETURN);
}
static int is_last(void) { return is_open("xor-2"); }
static void delete_model(void) { click(action(LAB_MODEL_DELETE)); }
static void refuse(void) {
    CHECK(delete_asked("Delete the model xor-2?") && question_has("\n\nxor-2 · ") && question_has("|Cancel|Delete"));
    CHECK(!has_preview() || question_has(" · with its 1 saved version|"));
    answer(0);
}
static void delete_again(void) {
    CHECK(exists("xor-2") && !one()->changer.waiting);
    delete_model();
}
static void agree(void) { answer(1); }
static int is_model_gone(void) { return is_notice("xor-2 is deleted"); }
static void at_model_gone(void) {
    CHECK(!exists("xor-2") && !exists("xor-2@second") && app->topbar.model == NULL);
    close_window();
}

/* ------------------------------------- steps: weights only, its data (round 5e) */

/* An older version keeps its weights only, as the program lists it; a model's datasets go with "Delete its data…". */
static int has_many(void) { return server_has(&gpu, "datasets-delete-many"); }
static void open_first(void) { lab_models_page_open(page(), "xor@first"); }
static int is_first_open(void) { return is_open("xor@first"); }
static void at_first_weights(void) {
    const char *list = cli_in_music("models", "list", NULL, NULL), *line = strstr(list, "  xor@first ");
    int is_weights_only = line && strstr(line, "weights only") && strstr(line, "weights only") < strchr(line, '\n');
    CHECK(line != NULL);
    CHECK(has(one()->hero.marks, "|weights only") == !!is_weights_only);
    CHECK(has(one()->lines, "|Optimizer's state|not kept: ") == !!is_weights_only);
    CHECK(is_weights_only == server_has(&gpu, "weights-only-versions")); /* (the newest keeps it, by default) */
    CHECK(!in_window(action(LAB_MODEL_DELETE_DATA))); /* (of a model, not of one of its versions) */
    lab_models_page_open(page(), "xor");
}
static void at_xor_data(void) {
    CHECK(!has(one()->hero.marks, "|weights only"));
    CHECK(in_window(action(LAB_MODEL_DELETE_DATA)) == has_many());
    if (has_many()) click(action(LAB_MODEL_DELETE_DATA)); /* (a server before 2.3 cannot: it is not offered) */
}
static int is_asked_or_old(void) { return !has_many() || is_asked(); }
static void agree_data(void) {
    if (!has_many()) return;
    CHECK(delete_asked("Delete the data of xor?") && question_has("\n\nsongs-csv-") && question_has(" · it trained xor"));
    answer(1);
}
static int is_data_deleted(void) { return !has_many() || said("The data of xor is deleted"); }
static void at_data_deleted(void) {
    if (!has_many()) {
        close_window();
        return;
    }
    CHECK(has(one()->changer.outcome, " freed") && !strstr(cli_in_music("datasets", "list", NULL, NULL), "songs-csv-"));
    CHECK(is_xor()); /* (the model stays) */
    close_window();
}

/* ----------------------------------------------------- steps: grow, versions */

static void click_names(void) { activate(link("names"), SDLK_RETURN); }
static void click_grow(void) { click(action(LAB_MODEL_GROW)); }
static void type_blocks(void) {
    CHECK(can_send());
    fill(0, "0");
}
static int is_wrong(void) { return !can_send() && texts(app->form.note)[0]; }
/* the dialog tells what the model becomes, as the program's `models grow` says it */
static char grow_hint[1200];
static int is_measured(void) { return is_form() && strstr(texts(app->form.note), "It becomes "); }
static void type_many(void) {
    CHECK(has(app->form.note, "|The blocks are a whole number, 1 or more"));
    fill(0, "1001"); /* (no bound: the library tells what it becomes) */
}
static int is_many(void) { return is_form() && has(app->form.note, "|It becomes ") && !is_wrong(); }
static void type_right(void) {
    const char *note = texts(app->form.note);
    CHECK(strstr(note, "It becomes ") && strstr(note, " parameters · ") && strstr(note, " of weights (now "));
    fill(0, "2");
}
static int is_two(void) {
    return is_form() && strstr(texts(app->form.note), "It becomes ") && !is_wrong() && !strcmp(lab_form_value(&app->form, 0), "2");
}
static void name_big(void) {
    snprintf(grow_hint, sizeof grow_hint, "%s", texts(app->form.note));
    press(SDLK_TAB);
    type_text("lab-big");
    press(SDLK_RETURN);
}
static int is_made(void) { return said("lab-big is made: the model with more blocks"); }
static void at_made(void) {
    const char *const same[] = {cli_program, "--profile", "gpu", "--project", "music", "models", "grow", "names",
                                "--add", "2", "--as", "cli-big", NULL};
    const char *text = cli_run(same), *count = strrchr(text, '(');
    char want[200];
    CHECK(count && strstr(count, " parameters)"));
    if (count) {
        snprintf(want, sizeof want, "It becomes %.*s parameters ·", (int)strcspn(count + 1, " "), count + 1);
        CHECK(strstr(grow_hint, want) != NULL);
        if (!strstr(grow_hint, want)) fprintf(stderr, "  the dialog said: %s\n  the program: %s\n", grow_hint, text);
    }
    CHECK(same_models("lab-big", "cli-big") && !same_models("lab-big", "names"));
    click_grow();
}
static void type_one(void) { press(SDLK_RETURN); }
static int is_grown(void) { return said("names has more blocks now"); }
static void at_grown(void) {
    CHECK(has(one()->lines, "|text 8 -> embed 8 -> block 8 x3 -> out 96|"));
    lab_models_page_open(page(), "xor");
}
static void load_version(void) { click(action(LAB_MODEL_LOAD)); }
static int is_version_loaded(void) { return said("xor@second is the loaded model now"); }
static void at_version_loaded(void) {
    CHECK(says(app->topbar.model, "text", "Model: xor@second"));
    click(action(LAB_MODEL_UNLOAD));
}
static int is_unloaded(void) { return said("No model is loaded now"); }
static void at_unloaded(void) {
    CHECK(app->topbar.model == NULL && !texts(one()->hero.marks)[0]);
    /* somebody else deletes what is open */
    cli_in_music("models", "delete", "xor", "--yes");
    lab_backend_refresh(app->backend);
}
static int is_gone(void) { return strstr(texts(one()->changer.outcome), "no model named 'xor@second'") != NULL; }
static void at_gone(void) {
    CHECK(!in_window(one()->known) && !in_window(action(LAB_MODEL_LOAD)));
    click(one()->back);
}
static void at_without_xor(void) {
    CHECK(same_text(rows_in(list()), " cli-big lab-big names"));
    close_window();
}

/* ------------------------------------------------------- steps: a download */

static char target[1024];
static void click_download(void) { click(action(LAB_MODEL_DOWNLOAD)); }
static void write_part(const char *file, const void *bytes, size_t n) {
    char path[1024];
    in_dir(path, sizeof path, file);
    CHECK(SDL_SaveFile(path, bytes, n));
}
static void fill_path(const char *file) {
    CHECK(is_wide_enough(app->form.fields[0]));
    in_dir(target, sizeof target, file);
    lab_str(app->form.fields[0], "value", "");
    lab_focus(app->form.fields[0]);
    type_text(target);
}
/* a part of another file is there: it starts again */
static void type_path(void) {
    const char *path = "";
    nodis_node_get_string(app->form.fields[0], "value", &path);
    CHECK(strstr(path, "names.nmz") != NULL);
    CHECK(has(app->form.dialog, "|Download to send elsewhere|Only for sending the model elsewhere: Lab works with it "
                                "on the server"));
    write_part("lab.nmz.part", "this is no model", 16);
    fill_path("lab.nmz");
    press(SDLK_RETURN);
}
static int is_downloaded(void) {
    return is_form_gone() && !strncmp(texts(one()->changer.outcome), "|names is downloaded to ", 24);
}
static void at_downloaded(void) {
    char path[1024], *all;
    size_t n = 0;
    save_model("names", "cli.nmz");
    CHECK(same_files("lab.nmz", "cli.nmz"));
    in_dir(path, sizeof path, "lab.nmz.part");
    CHECK(!SDL_GetPathInfo(path, NULL));
    /* half of the right one: it goes on */
    in_dir(path, sizeof path, "cli.nmz");
    all = SDL_LoadFile(path, &n);
    write_part("half.nmz.part", all, n / 2);
    SDL_free(all);
    click_download();
}
static void type_half(void) {
    lab_str(one()->changer.outcome, "text", "");
    fill_path("half.nmz");
    press(SDLK_RETURN);
}
static void at_half(void) {
    CHECK(same_files("half.nmz", "cli.nmz"));
    click_download();
}
static void type_there(void) { fill_path("half.nmz"); }
static int is_there(void) { return !can_send() && !strcmp(texts(app->form.note), "|This file is there already"); }
static void replace(void) {
    lab_str(one()->changer.outcome, "text", "");
    lab_focus(app->form.fields[1]);
    press(SDLK_SPACE);
    press(SDLK_TAB);
    press(SDLK_SPACE);
    press(SDLK_TAB);
    press(SDLK_TAB);
    press(SDLK_RETURN); /* (after Cancel) */
}
static void at_replaced(void) {
    char path[1024];
    const char *const args[] = {"-m", "names", "save", path, "--no-optimizer", NULL};
    in_dir(path, sizeof path, "small.nmz");
    run_in_music(args);
    CHECK(same_files("half.nmz", "small.nmz"));
    click_download();
}
/* it is stopped at once */
static void type_stopped(void) {
    lab_str(one()->changer.outcome, "text", "");
    fill_path("stopped.nmz");
}
static int is_typed(void) {
    const char *path = "";
    nodis_node_get_string(app->form.fields[0], "value", &path);
    return !strcmp(path, target);
}
static void stop(void) {
    click(app->form.send);
    click(app->form.cancel);
}
static void at_stopped(void) {
    CHECK(!app->form.is_waiting && !texts(one()->changer.outcome)[0] && !SDL_GetPathInfo(target, NULL));
    click_download();
}
static void type_nowhere(void) {
    fill_path("no-folder/lab.nmz");
    press(SDLK_RETURN);
}
/* (in the words of the program's `save`: the command layer's) */
static int is_not_written(void) {
    return !app->form.is_waiting && strstr(texts(app->form.note), "cannot write ") &&
           strstr(texts(app->form.note), "no-folder/lab.nmz.part");
}

/* -------------------------------------------------- steps: what one may do */

static void check_rights(int make, int change, int is_open_xor) {
    CHECK(in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_DOWNLOAD)));
    CHECK(in_window(action(LAB_MODEL_COPY)) == make && in_window(action(LAB_MODEL_GROW)) == make);
    CHECK(in_window(action(LAB_MODEL_RENAME)) == change && in_window(action(LAB_MODEL_REINIT)) == change);
    CHECK(in_window(action(LAB_MODEL_DELETE)) == change);
    CHECK(in_window(action(LAB_MODEL_DELETE_LATEST)) == (change && is_open_xor));
}
/* The side menu opens the list again: sorted as it was, and nothing is searched for. */
static int is_xor_only(void) { return total_has(list(), "|1 of 2 models"); }
static void sort_by_name(void) { sort_by(list(), 0); }
static int is_sorted(void) { return is_sorted_by(list(), 0, 1); }
static void look_for_xor(void) { search_in(list(), "xor"); }
static void leave_list(void) {
    CHECK(is_sorted_by(list(), 0, 1));
    click(app->sidemenu.entries[LAB_PAGE_HOME].button);
}
static int is_left(void) { return app->pages.current == LAB_PAGE_HOME; }
static void enter_list(void) { click(app->sidemenu.entries[LAB_PAGE_MODELS].button); }
static int is_whole_list(void) { return is_list() && total_has(list(), "|2 models"); }
static void at_whole_list(void) {
    CHECK(says(list()->search, "value", "") && is_sorted_by(list(), 0, 1));
    CHECK(same_text(rows_in(list()), " xor names"));
    close_window();
}

static void at_reader_list(void) {
    CHECK(says(app->topbar.role, "text", "reader · gpu") && !in_window(page()->new_model));
    CHECK(!in_window(list()->all) && !part_in(list(), "xor", LAB_TABLE_CHECKBOX));
    open_menu(models(), "xor");
}
static void at_reader_menu(void) {
    CHECK(same_text(menu_texts(), "|Load|Download…"));
    press(SDLK_ESCAPE);
    click_xor();
}
static void at_reader(void) {
    check_rights(0, 0, 1);
    click(action(LAB_MODEL_LOAD)); /* (a reader works with it, too) */
}
/* what is not offered the server would refuse, indeed */
static int program_is_refused(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", a, b, c, d, NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    int refused = code != 0 && said && (strstr(said, "forbidden") || strstr(said, "role") || strstr(said, "owner") ||
                                        strstr(said, "belongs to") || strstr(said, "this needs a")); /* (6a's words) */
    if (!refused) fprintf(stderr, "  the program says: %s\n", said ? said : "");
    SDL_free(said);
    return refused;
}
static void at_reader_loaded(void) {
    CHECK(program_is_refused("models", "copy", "xor", "mine") && program_is_refused("models", "rename", "xor", "mine"));
    CHECK(program_is_refused("models", "delete", "xor", "--yes"));
    to_settings();
}
static void at_reader_settings(void) {
    check_settings("xor", 0);
    close_window();
}
static void at_trainer_list(void) {
    CHECK(in_window(page()->new_model) && !in_window(list()->all));
    open_menu(models(), "xor");
}
static void at_trainer_menu(void) {
    CHECK(same_text(menu_texts(), "|Load|Copy…|Grow…|Download…"));
    press(SDLK_ESCAPE);
    click_xor();
}
static void at_trainer(void) {
    check_rights(1, 0, 1);
    CHECK(program_is_refused("models", "delete", "xor", "--yes") && program_is_refused("models", "rename", "xor", "mine"));
    click(action(LAB_MODEL_COPY));
}
static void type_mine(void) {
    type_text("mine");
    press(SDLK_RETURN);
}
static int is_mine_made(void) { return said("xor is copied as mine"); }
static void open_mine(void) { lab_models_page_open(page(), "mine"); }
static int is_mine(void) { return is_open("mine"); }
static void at_mine(void) {
    check_rights(1, 1, 0); /* (her own) */
    lab_models_page_open(page(), "names");
}
static void grow_new(void) { click(action(LAB_MODEL_GROW)); }
static void type_no_name(void) {
    CHECK(!can_send() && says(app->form.fields[1], "placeholder", "Name of the new model")); /* (not in its place) */
    fill(1, "bigger");
    press(SDLK_RETURN);
}
static int is_bigger(void) { return said("bigger is made: the model with more blocks"); }

/* ------------------------------------------------- steps: this computer */

static int is_local(void) { return connected() && app->status->local && is_laid_out(page()->message.view); }
static void at_local(void) {
    const char *const args[] = {cli_program, "models", "list", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 1 && said && strstr(said, "is a neuromz-server's command; this is local mode"));
    SDL_free(said);
    CHECK(has(page()->message.view, "|Models on this computer are files|Without a server there is no list of models"));
    CHECK(in_window(page()->new_model) && !in_window(page()->message.retry) && !in_window(page()->list_view));
    click(page()->new_model);
}
static int is_new_model(void) { return app->pages.current == LAB_PAGE_NEW_MODEL; }

/* the connection is lost while a model is open, and comes back: it is still open */
static void lose(void) {
    stop_server(&gpu);
    lab_backend_refresh(app->backend);
}
static int is_lost(void) { return not_connected() && is_laid_out(page()->message.retry); }
static void come_back(void) {
    lab_status connecting = {0}; /* what Lab knows then; the window may show it, or be too late for it */
    connecting.connection = LAB_CONNECTION_CONNECTING;
    connecting.profile = "gpu"; /* (a fixed word: not held, and let go of as none) */
    lab_models_page_show(page(), &connecting);
    lab_models_page_show(page(), app->status);
    CHECK(!strcmp(one()->name, "xor"));
    CHECK(has(page()->message.view, "|Can't reach " HOST "|") && !in_window(one()->view));
    start_server(&gpu);
    click(page()->message.retry);
}

/* -------------------------------------------------------------- scenarios */

/* ------------------------------------- steps: a file dialog that cannot open */

/* (a driver that SDL does not have: no dialog can open on the desktop) */
static void upload_without_dialog(void) {
    CHECK(SDL_SetHint(SDL_HINT_FILE_DIALOG_DRIVER, "none-for-the-test"));
    click(page()->upload);
}
static void browse(void) {
    CHECK(app->form.browse[0] && in_window(app->form.browse[0]));
    click(app->form.browse[0]);
}
static int is_refused_dialog(void) { return is_form() && texts(app->form.note)[0]; }
/* in Lab's own words (round 4c, item 13) */
static void at_refused_dialog(void) {
    CHECK(says(app->form.note, "text", lab_no_file_dialog()) && !has(app->form.note, "SDL") &&
          !has(app->form.note, "driver"));
    close_window();
}

/* ------------------------------------- (round 6a) steps: a text model's units */

/* a text that a BPE vocabulary is learned from */
static void write_rain(void) {
    static const char line[] = "The rain in Spain fell %d times, %d times in the plain. \xc3\xa9t\xc3\xa9\n";
    char path[1024], *text = SDL_malloc(200 * (sizeof line + 8)), *to = text;
    int i;
    for (i = 0; i < 200; i++) to += sprintf(to, line, i * 7 % 200, i * i % 97);
    in_dir(path, sizeof path, "rain.txt");
    CHECK(write_private(path, text) == 0);
    SDL_free(text);
}

static char rain[1024], words_file[1024], removed_text[256];
#define RAIN_TEXT "The rain in Spain"

/* sam's BPE model `words`, not trained yet, beside the others */
static void with_words(void) {
    const char *const words[] = {"new", "text", "16", "16:embed", "16", "300:out", "--vocab", rain, "--bpe", "300",
                                 "--seed", "3", "--name", "words", NULL};
    with_music();
    write_rain();
    in_dir(rain, sizeof rain, "rain.txt");
    run_in_music(words);
}
/* the same as a file of this computer */
static void with_local_words(void) {
    const char *args[] = {cli_program, "--profile", "local", "-o", words_file, "new", "text", "16", "16:embed", "16",
                          "300:out", "--vocab", rain, "--bpe", "300", "--seed", "3", NULL};
    with_local();
    write_rain();
    in_dir(rain, sizeof rain, "rain.txt");
    in_dir(words_file, sizeof words_file, "words.nmz");
    cli_run(args);
}
/* the program's own words about it, here or in music */
static void ask_program(const char *a, const char *b, const char *c) {
    if (app->status->local) {
        const char *const args[] = {cli_program, "--profile", "local", "-m", words_file, a, b, c, NULL};
        cli_run(args);
    } else {
        const char *const args[] = {"-m", "words", a, b, c, NULL};
        run_in_music(args);
    }
}

/* (round 6a, model-summary) the kind of each model, and the context of a text model; "-" for none */
static void check_kinds(void) {
    const lab_details *d = app->status->details;
    size_t i, k, shown = 0;
    if (!server_has(&gpu, "model-summary")) return;
    for (k = 0; k < list()->kind->column_count; k++)
        if (!strcmp(list()->kind->columns[k].title, "Kind") || !strcmp(list()->kind->columns[k].title, "Context"))
            shown += !list()->is_hidden[k];
    CHECK(shown == 2);
    for (i = 0; d && i < d->model_count; i++) {
        if (!strcmp(d->models[i].name, "words"))
            CHECK(!strcmp(d->models[i].model_kind, "text") && d->models[i].context == 16);
        if (!strcmp(d->models[i].name, "xor")) CHECK(d->models[i].model_kind[0] && d->models[i].context == 0);
    }
}
static void open_words(void) {
    char folder[1024];
    if (!app->status->local) check_kinds();
    in_dir(folder, sizeof folder, ".");
    if (app->status->local) lab_app_open_file(app, folder, "words");
    else lab_models_page_open(page(), "words");
}
static int is_words(void) { return is_open("words"); }
static int has_tab(lab_model_tab tab) { return nodis_node_parent(one()->tab[tab]) != NULL; }
/* (an older server: neither tab is there, and the steps after this one only go by) */
static int without_units;
static void at_words(void) {
    without_units = !app->status->local && !server_has(&gpu, "tokenize");
    if (without_units) {
        CHECK(!has_tab(LAB_MODEL_TOKENIZE) && !has_tab(LAB_MODEL_VOCABULARY));
        return;
    }
    CHECK(has_tab(LAB_MODEL_TOKENIZE) && has_tab(LAB_MODEL_VOCABULARY));
    if (!app->status->local && server_has(&gpu, "model-summary"))
        CHECK(has(one()->hero.facts, "text model · context "));
    to_tab(LAB_MODEL_TOKENIZE);
}
static int is_units_tab(void) { return without_units || is_laid_out(one()->units.text); }
static void cut_text(void) {
    if (without_units) return;
    write_in(one()->units.text, RAIN_TEXT);
    click(one()->units.cut);
}
static int is_cut(void) { return without_units || (!one()->units.is_cutting && one()->units.found.count > 0); }
/* each unit as `tokenize` prints it */
static void at_cut(void) {
    if (without_units) return;
    const lab_vocab_view *x = &one()->units;
    char want[400];
    size_t i;
    ask_program("tokenize", RAIN_TEXT, NULL);
    snprintf(want, sizeof want, ": %zu token%s", x->found.count, x->found.count == 1 ? "" : "s");
    CHECK(cli_says(want) && row_count(&x->units) == x->found.count);
    CHECK(has(x->summary, want + 2));
    for (i = 0; i < x->found.count; i++) {
        snprintf(want, sizeof want, "  %6zu  %7lld  %s\n", i + 1, x->found.all[i].id, x->found.all[i].text);
        CHECK(cli_says(want));
    }
    to_tab(LAB_MODEL_VOCABULARY);
}
static int is_vocabulary(void) {
    if (without_units) return 1;
    return one()->units.is_read && !one()->units.is_reading && is_laid_out(one()->units.vocabulary.view);
}
static const char *to_remove[2];
static char remove_id[32];
/* all of its tokens, as `show vocab --full` has them; the last one learned is selected (removing one that others are
 * built on removes those too, and the dry run lists them all) */
static void at_vocabulary(void) {
    if (without_units) return;
    const lab_vocab_view *x = &one()->units;
    char want[400];
    size_t i, learned = x->all.count;
    ask_program("show", "vocab", "--full");
    snprintf(want, sizeof want, " %zu tokens", x->all.count);
    CHECK(x->all.count == 300 && cli_says(want) && x->is_editable);
    CHECK(has(x->facts, "|Tokens|300") && has(x->refusal, "Select tokens to remove them"));
    for (i = 0; i < x->all.count; i++) {
        snprintf(want, sizeof want, "  %7lld  %s", x->all.all[i].id, x->all.all[i].text);
        CHECK(cli_says(want));
        if (x->all.all[i].what[0] == '=') learned = i; /* (the last learned: no other is built on it) */
    }
    CHECK(learned < x->all.count);
    snprintf(remove_id, sizeof remove_id, "%lld", x->all.all[learned].id);
    snprintf(removed_text, sizeof removed_text, "%s", x->all.all[learned].text);
    to_remove[0] = remove_id;
    choose_in(one()->units.vocabulary.choice, "Learned"); /* (those after the bytes: the first page has it) */
    lab_table_sort_by(&one()->units.vocabulary, 0, 1); /* (by its id, down: the last learned is in sight on top) */
}
static int is_learned_listed(void) {
    return without_units || lab_table_row(&one()->units.vocabulary, remove_id) != NULL;
}
static void select_learned(void) {
    if (without_units) return;
    select_these(&one()->units.vocabulary, to_remove);
}
/* (the table's tools are above it, and stay in sight while its rows scroll: nothing is scrolled back to them) */
static void at_selected(void) {
    if (without_units) return;
    const lab_vocab_view *x = &one()->units;
    double rows = 0;
    CHECK(x->vocabulary.selected.count == 1 && !(nodis_node_state(x->remove) & NODIS_STATE_DISABLED));
    CHECK(nodis_node_get_number(x->vocabulary.table, "max_height", &rows) == NODIS_OK && rows > 0);
}
static int is_remove_shown(void) {
    if (without_units) return 1;
    nodis_rect r = nodis_node_rect(one()->units.remove), all = nodis_node_rect(nodis_window_root(app->win));
    return in_window(one()->units.remove) && r.y >= 0 && r.h > 0 && r.y + r.h <= all.h;
}
static void remove_selected(void) {
    if (without_units) return;
    click(one()->units.remove);
}
/* what goes is listed first, as the program's dry run says it */
static void at_removal_question(void) {
    if (without_units) return;
    char want[300];
    snprintf(want, sizeof want, "%s (%s)", removed_text, remove_id);
    CHECK(question_has("Remove 1 token?") && question_has(want));
    press(SDLK_TAB); /* (Cancel has the focus) */
    press(SDLK_RETURN);
}
static int is_removed(void) { return without_units || (said("1 token removed") && one()->units.is_read); }
static void at_removed(void) {
    if (without_units) {
        close_window();
        return;
    }
    char want[300];
    CHECK(said(app->status->local ? "1 token removed, 1 new one in their places: the vocabulary has 300 tokens, and "
                                    "the file is saved"
                                  : "1 token removed, 1 new one in their places: the vocabulary has 300 tokens; the "
                                    "model is a new version on the server"));
    ask_program("show", "vocab", "--full");
    snprintf(want, sizeof want, "1 token removed so far: %s", removed_text);
    CHECK(cli_says(want) && one()->units.all.count == 300);
    close_window();
}

/* ---------------------------- (round 6a) steps: a text model's next units */

/* the program's own `predict TEXT --top N` (top NULL: none, as an older server is asked) */
static void ask_program_top(const char *text, const char *top) {
    if (app->status->local) {
        const char *const args[] = {cli_program, "--profile", "local", "-m", words_file, "predict", text, "--top", top,
                                    NULL};
        cli_run(args);
    } else {
        const char *const args[] = {"-m", "words", "predict", text, top ? "--top" : NULL, top, NULL};
        run_in_music(args);
    }
}
/* ann only reads in music: models.predict needs no more */
static void with_reader_words(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_words();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
}
static int with_count; /* how many are listed can be told: here, and on a server with count-options */
static void at_predict_tab(void) {
    CHECK(has_tab(LAB_MODEL_PREDICT));
    CHECK(!app->status->local || has_tab(LAB_MODEL_TOKENIZE)); /* (the order: Tokenize, Predict, Vocabulary) */
    if (has_tab(LAB_MODEL_TOKENIZE))
        CHECK(nodis_node_next_sibling(one()->tab[LAB_MODEL_TOKENIZE]) == one()->tab[LAB_MODEL_PREDICT]);
    if (has_tab(LAB_MODEL_VOCABULARY)) /* (round 6b: Build between them, where the server can) */
        CHECK(nodis_node_next_sibling(one()->tab[LAB_MODEL_PREDICT]) ==
              one()->tab[has_tab(LAB_MODEL_BUILD) ? LAB_MODEL_BUILD : LAB_MODEL_VOCABULARY]);
    with_count = app->status->local || server_has(&gpu, "count-options");
    to_tab(LAB_MODEL_PREDICT);
}
static int is_predict_tab(void) { return is_laid_out(one()->units.guess_text); }
/* (a key goes to what has the focus when it comes: the text first, then the count) */
static void type_guess_text(void) {
    const lab_vocab_view *x = &one()->units;
    CHECK((nodis_node_parent(x->count_row) != NULL) == with_count);
    if (with_count) CHECK(says(x->count, "value", "10"));
    write_in(x->guess_text, RAIN_TEXT);
    if (!with_count) click(x->guess); /* (with none to tell, the text is asked about as it is) */
}
static int is_guess_typed(void) { return !with_count || says(one()->units.guess_text, "value", RAIN_TEXT); }
/* a count that is not one is refused in Lab's words */
static void type_wrong_count(void) {
    if (!with_count) return;
    write_in(one()->units.count, "0");
    click(one()->units.guess);
}
static int is_count_refused(void) { return !with_count || said("How many of the most likely to list is a whole"); }
static void predict_three(void) {
    if (!with_count) return;
    CHECK(!one()->units.is_guessing && one()->units.next_count == 0);
    write_in(one()->units.count, "3");
    click(one()->units.guess);
}
static int is_predicted(void) { return !one()->units.is_guessing && one()->units.next_count > 0; }
/* each as the program lists it, with its probability */
static void at_predicted(void) {
    const lab_vocab_view *x = &one()->units;
    size_t want = with_count ? 3 : 10, i;
    char line[400];
    CHECK(x->next_count == want && row_count(&x->nexts) == want);
    snprintf(line, sizeof line, "The %zu most likely next tokens", want);
    CHECK(says(x->guess_summary, "text", line));
    ask_program_top(RAIN_TEXT, with_count ? "3" : NULL);
    snprintf(line, sizeof line, "The %zu most likely next tokens after \"" RAIN_TEXT "\":", want);
    CHECK(cli_says(line));
    for (i = 0; i < x->next_count; i++) {
        snprintf(line, sizeof line, "  %4zu  %s", i + 1, x->next[i].text);
        CHECK(cli_says(line));
        snprintf(line, sizeof line, " %6.2f%%\n", 100.0 * x->next[i].p);
        CHECK(cli_says(line));
        CHECK(i == 0 || x->next[i].p <= x->next[i - 1].p);
    }
    close_window();
}

/* ---------------------- (round 6b) steps: a text built one unit at a time */

#define CHARS_PICKS "1\n2\n1\n0\n"  /* the choices of a character model's text, as the program reads them */
#define WORDS_PICKS "2\n1\n3\n0\n"  /* and of a BPE model's: the second one, the first, the third */

static lab_build_view *build(void) { return &one()->build; }
static char chars_file[1024];
static const char *build_model = "words"; /* (the character model: "names" there, chars.nmz here) */
static const char *build_prime = RAIN_TEXT;
static const char *build_top = "3";
static const char *picks = WORDS_PICKS;
static lab_text first_list;          /* the first list as the program prints it */
static int without_build;            /* an older server: the tab is not there, and the steps after go by */

/* sam's character model here, of names one in each line (it ends a text with a line break) */
static void with_local_chars(void) {
    const char *args[] = {cli_program, "--profile", "local", "-o", chars_file, "new", "text", "8", "8:embed", "8", "8",
                          "96:out", "--vocab", "ascii", "--items", "--seed", "3", NULL};
    with_local();
    in_dir(chars_file, sizeof chars_file, "chars.nmz");
    cli_run(args);
    build_model = "chars";
    build_prime = "";
    build_top = "4";
    picks = CHARS_PICKS;
}
/* ann, who only reads in music, with its character model `names` */
static void with_reader_names(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_music();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
    build_model = "names";
    build_prime = "";
    build_top = "4";
    picks = CHARS_PICKS;
}
/* (round 6c) a text to begin with that has `\n` in it: Lab reads it as the program does, a line break */
#define ESCAPED_PRIME "The rain\\nin Spain"
static void with_escaped_words(void) {
    with_reader_words();
    build_prime = ESCAPED_PRIME;
}
static void with_local_escaped_words(void) {
    with_local_words();
    build_prime = ESCAPED_PRIME;
}
static void open_build_model(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, ".");
    if (app->status->local) lab_app_open_file(app, folder, build_model);
    else lab_models_page_open(page(), build_model);
}
static int is_build_model(void) { return is_open(build_model); }

/* the program's own `generate TEXT --top N` with the same choices; its output is cli_says' */
static void ask_program_build(const char *top, const char *input) {
    char file[1024];
    if (app->status->local) {
        const char *const args[] = {cli_program, "--profile", "local", "-m", file, "generate", build_prime, "--top",
                                    top, NULL};
        in_dir(file, sizeof file, !strcmp(build_model, "chars") ? "chars.nmz" : "words.nmz");
        cli_run_input(args, input);
    } else {
        const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", build_model,
                                    "generate", build_prime, "--top", top, NULL};
        cli_run_input(args, input);
    }
}

/* the text so far and the list, as the program prints them at each step */
static void list_as_printed(lab_text *out) {
    const lab_build_view *x = build();
    size_t i;
    out->n = 0;
    lab_text_say(out, "The text so far%s", x->text.n ? ": " : ": (nothing yet)");
    lab_text_add(out, lab_text_of(&x->text), x->text.n);
    lab_text_say(out, "\n");
    for (i = 0; i < x->next_count; i++) {
        const char *label = x->next[i].label, *p;
        int w = 0;
        for (p = label; *p; p++) w += ((unsigned char)*p & 0xC0) != 0x80;
        lab_text_say(out, "  %4zu. %s%*s %6.2f%%\n", i + 1, label, w < 16 ? 16 - w : 0, "", 100.0 * x->next[i].p);
    }
}

static void at_build_tab(void) {
    without_build = !app->status->local && !server_has(&gpu, "predict-ids");
    without_units = without_build; /* (the steps in the Vocabulary tab are there only to change the model meanwhile) */
    if (without_build) { /* (an older server: the tab is not offered, and Predict is as before) */
        CHECK(!has_tab(LAB_MODEL_BUILD) && has_tab(LAB_MODEL_PREDICT));
        return;
    }
    CHECK(has_tab(LAB_MODEL_BUILD) && has_tab(LAB_MODEL_PREDICT));
    CHECK(nodis_node_next_sibling(one()->tab[LAB_MODEL_PREDICT]) == one()->tab[LAB_MODEL_BUILD]);
    if (has_tab(LAB_MODEL_VOCABULARY))
        CHECK(nodis_node_next_sibling(one()->tab[LAB_MODEL_BUILD]) == one()->tab[LAB_MODEL_VOCABULARY]);
    to_tab(LAB_MODEL_BUILD);
}
static int is_build_tab(void) { return without_build || is_laid_out(build()->prime); }
/* a count that is not one is refused in Lab's words; nothing is asked */
static void type_wrong_build_count(void) {
    if (without_build) return;
    CHECK(says(build()->count, "value", "10") && !build()->is_building);
    CHECK(!in_window(build()->nexts.view) && !in_window(build()->so_far));
    CHECK(nodis_node_state(build()->end) & NODIS_STATE_DISABLED);
    write_in(build()->count, "0");
    click(build()->start);
}
static int is_build_count_refused(void) {
    return without_build || said("How many candidates to list is a whole number, 1 or more");
}
static void type_prime(void) {
    if (without_build) return;
    CHECK(!build()->is_building && !build()->is_waiting);
    write_in(build()->prime, build_prime);
}
static int is_prime_typed(void) { return without_build || says(build()->prime, "value", build_prime); }
static void start_build(void) {
    if (without_build) return;
    write_in(build()->count, build_top);
    click(build()->start);
}
static int is_listed(void) {
    return without_build || (build()->is_building && !build()->is_waiting && build()->next_count > 0 &&
                              are_rows_shown(&build()->nexts));
}
static int picked; /* of the choices */
/* the n-th of the choices: its row is clicked */
static void pick_next(void) {
    const char *at = picks;
    int k;
    char name[32];
    if (without_build) return;
    for (k = 0; k < picked; k++) at = strchr(at, '\n') + 1;
    snprintf(name, sizeof name, "%.*s", (int)strcspn(at, "\n"), at);
    picked++;
    activate(part_in(&build()->nexts, name, 0), SDLK_RETURN);
}
/* each as the program lists it, likeliest first; the first one is chosen */
static void at_first_list(void) {
    if (without_build) return;
    const lab_build_view *x = build();
    size_t want = (size_t)atoi(build_top), i;
    char line[200];
    CHECK(x->next_count == want && row_count(&x->nexts) == want && x->chosen == 0);
    snprintf(line, sizeof line, "The %zu most likely next %s", want, x->tokens ? "tokens" : "characters");
    CHECK(says(x->summary, "text", line));
    CHECK(x->tokens == !strcmp(build_model, "words"));
    CHECK(!(nodis_node_state(x->end) & NODIS_STATE_DISABLED) && in_window(x->so_far_title));
    CHECK(has(x->so_far_title, x->text.n ? "The text so far" : "The text so far: nothing yet"));
    for (i = 0; i < x->next_count; i++) { /* (a row: its number and what it adds, which a click adds) */
        char name[32];
        snprintf(name, sizeof name, "%zu", i + 1);
        snprintf(line, sizeof line, "%zu. %s", i + 1, x->next[i].label);
        CHECK(has(part_in(&x->nexts, name, 0), line));
        snprintf(line, sizeof line, "%.2f%%", 100.0 * x->next[i].p);
        CHECK(has(row_in(&x->nexts, name), line));
        CHECK(i == 0 || x->next[i].p <= x->next[i - 1].p);
    }
    list_as_printed(&first_list);
    picked = 0;
    pick_next();
}
/* the text so far begins with the line break, not with a backslash and an n; the rest as the program has it */
static void at_escaped_list(void) {
    if (!without_build) {
        const lab_build_view *x = build();
        const char *text = lab_text_of(&x->text);
        CHECK(x->text.n >= strlen("The rain\nin Spain") && !strncmp(text, "The rain\nin Spain", 18));
        CHECK(!strstr(text, "\\n"));
    }
    at_first_list();
}
static int is_chosen(long long n) {
    return without_build || (build()->chosen == n && !build()->is_waiting && build()->is_building);
}
static int is_one_chosen(void) { return is_chosen(1); }
static int is_two_chosen(void) { return is_chosen(2); }
static int is_three_chosen(void) { return is_chosen(3); }
/* the same text and list as the program's with the same choices; then the list again with five */
static void at_three_chosen(void) {
    if (without_build) return;
    const lab_build_view *x = build();
    lab_text want = {0};
    char line[200];
    snprintf(line, sizeof line, "The text so far: 3 %s chosen, the last %s", x->tokens ? "tokens" : "characters",
             lab_text_of(&x->last));
    CHECK(has(x->so_far_title, line) && x->last.n);
    ask_program_build(build_top, picks);
    CHECK(cli_says(lab_text_of(&first_list)));
    list_as_printed(&want);
    CHECK(cli_says(lab_text_of(&want)));
    lab_text_free(&want);
    lab_text_say(&want, "(3 %s chosen):\n", x->tokens ? "tokens" : "characters");
    lab_text_add(&want, lab_text_of(&x->text), x->text.n);
    lab_text_say(&want, "\n");
    CHECK(cli_says(lab_text_of(&want)));
    lab_text_free(&want);
    write_in(build()->count, "5");
    press(SDLK_RETURN);
}
static int is_relisted(void) { return without_build || (is_three_chosen() && build()->next_count == 5); }
/* the count: five of them for the same text, as the program lists them */
static void at_relisted(void) {
    if (without_build) return;
    lab_text want = {0};
    CHECK(row_count(&build()->nexts) == 5 && build()->chosen == 3);
    ask_program_build("5", picks);
    list_as_printed(&want);
    CHECK(cli_says(lab_text_of(&want)));
    lab_text_free(&want);
    click(build()->end);
}
static int is_build_ended(void) { return without_build || (build()->is_ended && in_window(build()->copy)); }
/* the whole text, to copy, and how many were chosen */
static void at_build_ended(void) {
    if (without_build) return;
    const lab_build_view *x = build();
    char line[200];
    snprintf(line, sizeof line, "The text (3 %s chosen):", x->tokens ? "tokens" : "characters");
    CHECK(says(x->so_far_title, "text", line));
    CHECK(!x->is_building && !in_window(x->nexts.view) && in_window(x->so_far));
    CHECK(nodis_node_state(x->end) & NODIS_STATE_DISABLED);
    click(x->copy);
}
static int is_build_copied(void) { return without_build || said("The text is copied"); }
static void at_build_copied(void) {
    if (!without_build) {
        char *text = SDL_GetClipboardText(), *want = lab_clean_text(lab_text_of(&build()->text));
        /* (as it shows: a byte that is no whole character, as an untrained model's byte tokens are, is U+FFFD) */
        CHECK(text && want && !strcmp(text, want));
        SDL_free(text);
        free(want);
    }
    lab_text_free(&first_list);
    close_window();
}

/* --- a change of the model while it is built: the layer refuses the next choice, and it is begun again */

static void to_vocabulary(void) {
    if (without_build) return;
    CHECK(build()->chosen == 1);
    to_tab(LAB_MODEL_VOCABULARY);
}
static void agree_removal(void) {
    if (without_build) return;
    CHECK(question_has("Remove 1 token?"));
    press(SDLK_TAB); /* (Cancel has the focus) */
    press(SDLK_RETURN);
}
static int is_token_removed(void) { return without_build || (said("1 token removed") && one()->units.is_read); }
static void back_to_build(void) {
    if (without_build) return;
    to_tab(LAB_MODEL_BUILD);
}
static int is_build_back(void) { return without_build || are_rows_shown(&build()->nexts); }
#define BEGIN_AGAIN "the session's model is no longer the one this text began with: begin it again"
static void pick_after_change(void) {
    if (without_build) return;
    CHECK(build()->is_building && build()->chosen == 1);
    activate(part_in(&build()->nexts, "1", 0), SDLK_RETURN);
}
/* the model changes on the server by another session, the program's: the server's revision tells the layer */
static void reinit_by_program(void) {
    const char *const args[] = {"-m", "words", "reinit", "7", NULL};
    if (without_build) return;
    CHECK(build()->is_building && build()->chosen == 1);
    run_in_music(args);
    activate(part_in(&build()->nexts, "1", 0), SDLK_RETURN);
}
static int is_after_change(void) { return without_build || (!build()->is_waiting && (said(BEGIN_AGAIN) || build()->chosen == 2)); }
static void at_after_change(void) {
    if (without_build) return;
    CHECK(said(BEGIN_AGAIN)); /* (the layer's words, as they are: here and on a server) */
    CHECK(!build()->is_building && build()->chosen == 1 && !in_window(build()->nexts.view));
    CHECK(in_window(build()->so_far) && !(nodis_node_state(build()->start) & NODIS_STATE_DISABLED));
    click(build()->start); /* (again, with the model as it is now) */
}
static int is_begun_again(void) { return without_build || (is_listed() && build()->chosen == 0); }

/* --- the tabs of a text model through a profile that is not the default one (round 6a asked the default's server) */

static void with_other_default(void) {
    char text[1024];
    with_words();
    snprintf(text, sizeof text,
             "default = dead\n[dead]\nhost = " HOST "\nport = %d\ntoken = " TOKEN "\n[gpu]\nhost = " HOST
             "\nport = %d\ntoken = " TOKEN "\n[local]\nmode = local\n",
             closed_port(), gpu.port);
    CHECK(write_private(conf, text) == 0);
}
static void to_gpu(void) {
    CHECK(!strcmp(lab_or_none(app->status->profile), "dead"));
    lab_app_switch(app, "gpu");
}
static int on_gpu(void) { return connected() && !strcmp(lab_or_none(app->status->profile), "gpu"); }
static void to_predict(void) {
    if (without_units) return;
    to_tab(LAB_MODEL_PREDICT);
}
static void predict_rain(void) {
    if (without_units) return;
    write_in(one()->units.guess_text, RAIN_TEXT);
}
static int is_rain_typed(void) { return without_units || says(one()->units.guess_text, "value", RAIN_TEXT); }
static void predict_ten(void) {
    if (without_units) return;
    click(one()->units.guess);
}
static int is_predict_shown(void) { return without_units || is_predict_tab(); }
static int is_predicted_ten(void) { return without_units || is_predicted(); }
static void at_predicted_ten(void) {
    if (without_units) return;
    CHECK(one()->units.next_count == 10); /* (the count's 10, or an older server's own 10) */
    to_tab(LAB_MODEL_VOCABULARY);
}
static void at_vocabulary_read(void) {
    if (!without_units) CHECK(one()->units.all.count == 300 && has(one()->units.facts, "|Tokens|300"));
    close_window();
}

static int units_selected(void) { return without_units || are_selected(); }
static int units_asked(void) { return without_units || is_asked(); }

static const scenario scenarios[] = {
    {"list", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_list}, {is_names, go_back}, {is_list, at_list_again},
      {is_names, use_default}, {is_empty, at_empty}}},
    {"table", with_twins, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, by_params}, {is_by_params, at_by_params}, {is_by_total, again},
      {is_by_total_down, at_by_total}, {is_found, at_found}, {is_version_there, at_version_there},
      {is_old_first, close_window}}},
    {"actions", with_twins, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, menu_old}, {is_menu, load_old}, {is_done, at_old_loaded},
      {is_menu, unload_old}, {is_done, at_old_unloaded}, {is_menu, reinit_old}, {is_form, type_seven},
      {is_done, at_old_reinit}, {is_menu, download_old}, {is_form, type_old_path}, {is_done, at_old_downloaded},
      {is_version_there, menu_version}, {is_menu, at_version_menu}, {are_selected, latest_of_both},
      {is_asked, agree_both}, {is_done, select_three}, {are_selected, delete_three}, {is_done, at_none_deleted},
      {are_selected, delete_two}, {is_asked, agree_two}, {is_done, at_two}}},
    {"many", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_many}, {list_acted, open_xor}, {is_xor_painted, at_xor_painted}, {is_xor, at_xor_whole},
      {are_versions, at_first_versions}, {model_acted, ask_to_delete}, {is_asked, at_long_question},
      {is_not_asked, close_window}}},
    {"busy", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_xor}, {is_xor, to_versions}, {are_versions, pick_far},
      {are_selected, delete_far}, {is_asked, agree_far}, {is_answered, at_answered}, {are_far_gone, at_far_gone}}},
    {"menu", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_xor}, {is_xor, leave_by_menu}, {is_first_view, at_first_view},
      {is_page_two, scroll_and_leave}, {is_first_view, open_version}, {is_first_version, go_home},
      {is_home, leave_by_menu}, {is_first_view, close_window}}},
    {"details", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, at_xor}, {are_versions, at_versions},
      {are_model_jobs, at_model_jobs}, {is_by_job, at_by_job}, {are_settings, at_settings},
      {are_versions, click_second_version}, {is_second, at_version}, {are_settings, at_version_settings},
      {is_xor, at_xor_again}, {is_list, open_names}, {is_names, at_names}, {are_settings, at_names_settings},
      {is_no_version, at_no_version}, {is_no_job, at_no_job}}},
    {"data", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_first}, {is_first_open, at_first_weights}, {is_xor, at_xor_data},
      {is_asked_or_old, agree_data}, {is_data_deleted, at_data_deleted}}},
    {"commands", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, load_xor}, {is_loaded, at_loaded}, {is_form, type_copy},
      {is_refused, type_other}, {is_copied, at_copied}, {is_form, type_rename}, {is_renamed, at_renamed},
      {is_form, type_seed}, {is_reinit, set_rate}, {are_settings, edit_rate}, {is_form, type_wrong_rate},
      {is_set_refused, set_right}, {is_set, at_set}, {is_form, type_optimizer}, {is_optimizer, at_optimizer},
      {is_asked, at_latest_question}, {is_latest_gone, at_latest_gone}, {are_versions, menu_first},
      {is_menu, see_first}, {is_first, delete_version}, {is_asked, at_version_question}, {is_version_gone, open_last},
      {is_last, delete_model}, {is_asked, refuse}, {is_not_asked, delete_again}, {is_asked, agree},
      {is_model_gone, at_model_gone}}},
    {"grow", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_names}, {is_names, click_grow}, {is_measured, type_blocks},
      {is_wrong, type_many}, {is_many, type_right}, {is_two, name_big}, {is_made, at_made}, {is_form, type_one}, {is_grown, at_grown}, {is_xor, to_versions},
      {are_versions, click_second_version}, {is_second, load_version}, {is_version_loaded, at_version_loaded},
      {is_unloaded, at_unloaded}, {is_gone, at_gone}, {is_list, at_without_xor}}},
    {"download", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_names}, {is_names, click_download}, {is_form, type_path},
      {is_downloaded, at_downloaded}, {is_form, type_half}, {is_downloaded, at_half}, {is_form, type_there},
      {is_there, replace}, {is_downloaded, at_replaced}, {is_form, type_stopped}, {is_typed, stop},
      {is_form_gone, at_stopped}, {is_form, type_nowhere}, {is_not_written, close_window}}},
    {"again", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, sort_by_name}, {is_sorted, look_for_xor}, {is_xor_only, leave_list},
      {is_left, enter_list}, {is_whole_list, at_whole_list}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_reader_list}, {is_menu, at_reader_menu}, {is_xor, at_reader},
      {is_loaded, at_reader_loaded}, {are_settings, at_reader_settings}}},
    {"trainer", with_trainer, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_trainer_list}, {is_menu, at_trainer_menu}, {is_xor, at_trainer},
      {is_form, type_mine},
      {is_mine_made, open_mine}, {is_mine, at_mine}, {is_names, grow_new}, {is_form, type_no_name},
      {is_bigger, close_window}}},
    {"no-dialog", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, upload_without_dialog}, {is_form, browse}, {is_refused_dialog, at_refused_dialog}}},
    {"lost", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, lose}, {is_lost, come_back}, {is_xor, close_window}}},
    {"local", with_local, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_local, at_local}, {is_new_model, close_window}}},
    {"units", with_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_words}, {is_units_tab, cut_text},
      {is_cut, at_cut}, {is_vocabulary, at_vocabulary}, {is_learned_listed, select_learned},
      {units_selected, at_selected}, {is_remove_shown, remove_selected},
      {units_asked, at_removal_question}, {is_removed, at_removed}}},
    {"predict", with_reader_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_predict_tab}, {is_predict_tab, type_guess_text},
      {is_guess_typed, type_wrong_count},
      {is_count_refused, predict_three}, {is_predicted, at_predicted}}},
    {"predict-local", with_local_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_predict_tab}, {is_predict_tab, type_guess_text},
      {is_guess_typed, type_wrong_count},
      {is_count_refused, predict_three}, {is_predicted, at_predicted}}},
    {"build", with_reader_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_build_tab}, {is_build_tab, type_wrong_build_count},
      {is_build_count_refused, type_prime}, {is_prime_typed, start_build}, {is_listed, at_first_list},
      {is_one_chosen, pick_next}, {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen},
      {is_relisted, at_relisted}, {is_build_ended, at_build_ended}, {is_build_copied, at_build_copied}}},
    {"build-local", with_local_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_build_tab}, {is_build_tab, type_wrong_build_count},
      {is_build_count_refused, type_prime}, {is_prime_typed, start_build}, {is_listed, at_first_list},
      {is_one_chosen, pick_next}, {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen},
      {is_relisted, at_relisted}, {is_build_ended, at_build_ended}, {is_build_copied, at_build_copied}}},
    {"build-escaped", with_escaped_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_build_tab}, {is_build_tab, type_prime},
      {is_prime_typed, start_build}, {is_listed, at_escaped_list}, {is_one_chosen, pick_next},
      {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen}, {is_relisted, close_window}}},
    {"build-escaped-local", with_local_escaped_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_build_tab}, {is_build_tab, type_prime},
      {is_prime_typed, start_build}, {is_listed, at_escaped_list}, {is_one_chosen, pick_next},
      {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen}, {is_relisted, close_window}}},
    {"build-chars", with_reader_names, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_build_model}, {is_build_model, at_build_tab},
      {is_build_tab, type_wrong_build_count}, {is_build_count_refused, start_build}, {is_listed, at_first_list},
      {is_one_chosen, pick_next}, {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen},
      {is_relisted, at_relisted}, {is_build_ended, at_build_ended}, {is_build_copied, at_build_copied}}},
    {"build-chars-local", with_local_chars, LONG_MS, LONG_MS,
     {{connected, open_build_model}, {is_build_model, at_build_tab}, {is_build_tab, type_wrong_build_count},
      {is_build_count_refused, start_build}, {is_listed, at_first_list},
      {is_one_chosen, pick_next}, {is_two_chosen, pick_next}, {is_three_chosen, at_three_chosen},
      {is_relisted, at_relisted}, {is_build_ended, at_build_ended}, {is_build_copied, at_build_copied}}},
    {"build-changed", with_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_build_tab}, {is_build_tab, type_prime},
      {is_prime_typed, start_build}, {is_listed, at_first_list}, {is_one_chosen, to_vocabulary},
      {is_vocabulary, at_vocabulary}, {is_learned_listed, select_learned}, {units_selected, at_selected},
      {is_remove_shown, remove_selected}, {units_asked, agree_removal}, {is_token_removed, back_to_build},
      {is_build_back, pick_after_change}, {is_after_change, at_after_change}, {is_begun_again, close_window}}},
    {"build-changed-elsewhere", with_words, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_words}, {is_words, at_build_tab}, {is_build_tab, type_prime},
      {is_prime_typed, start_build}, {is_listed, at_first_list}, {is_one_chosen, reinit_by_program},
      {is_after_change, at_after_change}, {is_begun_again, close_window}}},
    {"build-changed-local", with_local_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_build_tab}, {is_build_tab, type_prime},
      {is_prime_typed, start_build}, {is_listed, at_first_list}, {is_one_chosen, to_vocabulary},
      {is_vocabulary, at_vocabulary}, {is_learned_listed, select_learned}, {units_selected, at_selected},
      {is_remove_shown, remove_selected}, {units_asked, agree_removal}, {is_token_removed, back_to_build},
      {is_build_back, pick_after_change}, {is_after_change, at_after_change}, {is_begun_again, close_window}}},
    {"units-profile", with_other_default, LONG_MS, LONG_MS,
     {{not_connected, to_gpu}, {on_gpu, go_to_page}, {is_list, open_words}, {is_words, at_words},
      {is_units_tab, cut_text}, {is_cut, to_predict}, {is_predict_shown, predict_rain}, {is_rain_typed, predict_ten},
      {is_predicted_ten, at_predicted_ten}, {is_vocabulary, at_vocabulary_read}}},
    {"units-local", with_local_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_words}, {is_units_tab, cut_text}, {is_cut, at_cut},
      {is_vocabulary, at_vocabulary}, {is_learned_listed, select_learned},
      {units_selected, at_selected}, {is_remove_shown, remove_selected}, {units_asked, at_removal_question},
      {is_removed, at_removed}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
