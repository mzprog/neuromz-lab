/* models_test.c — the Models page: what it shows is what the neuromz program shows for the same server and user, and
 * what is done there leaves the models as the program's commands do. One scenario of those at the end, as connect_test.
 *
 *   models_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define MANY 1000
#define VERSIONS 100
#define ANN_TOKEN "ann-" TOKEN

static lab_models_page *page(void) { return &app->models; }
static lab_model_view *one(void) { return &app->models.one; }
static nodis_node *body(lab_model_card c) { return one()->cards[c].body; }
static nodis_node *action(lab_model_action a) { return one()->actions[a]; }
static int is_laid_out(const nodis_node *n) { return n && in_window(n) && nodis_node_rect(n).w > 0; }

/* ----------------------------------------------------------- the server */

static void run_in_music(const char *const *more) {
    const char *args[24] = {cli_program, "--profile", "gpu", "--project", "music"};
    size_t i;
    for (i = 5; *more && i < COUNT(args) - 1; i++) args[i] = *more++;
    args[i] = NULL;
    cli_run(args);
}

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
    click(app->sidemenu.entries[LAB_PAGE_MODELS].button);
}
static int is_list(void) { return is_laid_out(page()->panel) && lab_rows_done(&page()->rows) && page()->rows.count; }
static nodis_node *row(const char *name) {
    nodis_node *n = lab_rows_find(&page()->rows, name);
    CHECK(n != NULL);
    return n;
}
static int is_open(const char *name) {
    return !strcmp(one()->name, name) && is_laid_out(one()->cards[LAB_MODEL_ABOUT].panel) &&
           lab_rows_done(&one()->versions) && lab_rows_done(&one()->layers) && lab_rows_done(&one()->jobs);
}
static int is_xor(void) { return is_open("xor"); }
static int is_names(void) { return is_open("names"); }
static void click_xor(void) { click(row("xor")); }

/* a question is open: its texts and its buttons (Nodis's: a panel over all else, with Cancel and OK at its end) */
static int seen;
static int is_asked(void) { return one()->asked != LAB_MODEL_ACTION_COUNT && seen++ > 2; }
static void answer(int yes) {
    seen = 0;
    if (yes) press(SDLK_TAB); /* (Cancel has the focus) */
    press(SDLK_RETURN);
}
static int question_has(const char *want) {
    nodis_node *n = nodis_window_focused(app->win); /* (Cancel) */
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return has(n, want);
}

static int outcome_is(const char *text) {
    const char *shown = "";
    nodis_node_get_string(one()->outcome, "text", &shown);
    return !one()->waiting && one()->asked == LAB_MODEL_ACTION_COUNT && !strcmp(shown, text);
}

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

static void check_row(const char *name, const char *params, int versions) {
    const lab_stored *x = stored(name);
    char want[400], size[48], when[32];
    CHECK(x != NULL);
    if (!x) return;
    lab_format_bytes(x->size, size, sizeof size);
    lab_format_time(x->changed, when, sizeof when);
    snprintf(want, sizeof want, "|%s|%s|%s parameters · %d versions · sam · %s", name, size, params, versions, when);
    CHECK(same_text(texts(row(name)), want));
    snprintf(want, sizeof want, "  %-28s %-7s v%-4lld %-10s %-14s %s", name, "server", x->version, size, "sam", when);
    CHECK(cli_says(want));
}

static void at_list(void) {
    CHECK(app->pages.current == LAB_PAGE_MODELS && in_window(page()->new_model) && !in_window(page()->notice));
    CHECK(same_text(texts(page()->count), "|2 models in the project music"));
    CHECK(nodis_node_child_count(page()->rows.box) == 2);
    cli_in_music("models", "list", NULL, NULL);
    CHECK(cli_says(" (4):")); /* (with the versions) */
    check_row("names", "2,688", 0);
    check_row("xor", "13", 2);
    CHECK(app->topbar.model == NULL);
    lab_rows_focus(&page()->rows, "names");
    press(SDLK_TAB);
    press(SDLK_RETURN);
}
/* Escape is no way back; the button is, which has the focus */
static void go_back(void) {
    CHECK(has_focus(one()->back));
    press(SDLK_SPACE);
}
static void at_list_again(void) {
    CHECK(has_focus(row("xor")) && !one()->name[0]);
    lab_rows_focus(&page()->rows, "names");
    press(SDLK_SPACE);
}
static void on_used(const char *error, void *user) {
    (void)user;
    CHECK(!error);
}
static void use_default(void) {
    static const lab_change change = {LAB_CHANGE_USE, "", "", "", 0, 0};
    lab_backend_change(app->backend, &change, on_used, NULL);
}
static int is_empty(void) {
    return !strcmp(texts(page()->count), "|The project default has no models") && !in_window(page()->panel);
}
static void at_empty(void) {
    CHECK(!one()->name[0] && in_window(page()->list_view));
    close_window();
}

/* --------------------------------------------- steps: a list of a thousand */

static double offset(void) {
    double y = 0;
    nodis_node_get_number(page()->list_view, "offset_y", &y);
    return y;
}
static int written;
static double first_ms; /* as refresh_ms, for rows that are new */
static void start_measuring(void) {
    printf("the first time: %.1f ms\n", longest_pass_ms());
    CHECK(nodis_node_child_count(page()->rows.box) == MANY);
    first_ms = 1e9;
}
static int are_written(void) {
    if (!is_list()) return 0;
    if (written) first_ms = SDL_min(first_ms, longest_pass_ms());
    if (written++ >= 5) return 1;
    lab_rows_clear(&page()->rows);
    lab_rows_show(&page()->rows, app->status->models->count);
    measure_passes();
    return 0;
}
static void at_measured(void) {
    printf("%d models: the longest pass is %.1f ms when the rows are new, %.1f ms at a refresh\n", MANY, first_ms,
           refresh_ms());
    CHECK(first_ms < SMOOTH_MS && refresh_ms() < SMOOTH_MS);
    lab_rows_focus(&page()->rows, "xor");
    press(SDLK_HOME);
}
static int is_at_top(void) { return offset() == 0; }
static void page_down(void) { press(SDLK_PAGEDOWN); }
static int is_a_page_down(void) { return offset() == nodis_node_rect(page()->list_view).h - 24; }
static void press_end(void) { press(SDLK_END); }
static int is_at_end(void) { return offset() > 20000; }
static void press_enter(void) {
    CHECK(has_focus(row("xor"))); /* (scrolling leaves it) */
    press(SDLK_RETURN);
}
static void at_many_versions(void) {
    CHECK(app->status->model->version_count == VERSIONS);
    CHECK(has(one()->cards[LAB_MODEL_VERSIONS].title, "|Saved versions (100)"));
    CHECK(nodis_node_child_count(one()->versions.box) == VERSIONS);
    start_refreshes();
}
static void at_versions_measured(void) {
    printf("%d versions: the longest pass is %.1f ms at a refresh\n", VERSIONS, refresh_ms());
    CHECK(refresh_ms() < SMOOTH_MS);
    click(action(LAB_MODEL_DELETE));
}
static void at_long_question(void) {
    CHECK(question_has("|Delete the model xor?|Its 100 saved versions are deleted too: @"));
    CHECK(question_has(" and 90 more. This cannot be undone.|Cancel|Delete"));
    answer(0);
    close_window();
}

/* --------------------------------------------------- steps: all about one */

/* every layer, and every setting, as `show --full` prints them */
static void check_structure(const char *name) {
    const lab_model *m = app->status->model;
    const char *const show[] = {"-m", name, "show", "--full", NULL};
    char want[300], value[200], count[32];
    size_t i;
    run_in_music(show);
    CHECK(m->layer_count == nodis_node_child_count(one()->layers.box) && m->layer_count > 0);
    for (i = 0; i < m->layer_count; i++) {
        lab_format_count(m->layers[i].params, count, sizeof count);
        snprintf(want, sizeof want, "|%d  %s%s%s", (int)i, m->layers[i].description, count[0] ? "|" : "", count);
        CHECK(has(body(LAB_MODEL_LAYERS), want));
        if (m->layers[i].params)
            snprintf(want, sizeof want, "[layer %d]  %-58s %lld params", (int)i, m->layers[i].description,
                     m->layers[i].params);
        else snprintf(want, sizeof want, "[layer %d]  %s\n", (int)i, m->layers[i].description);
        CHECK(cli_says(want));
    }
    CHECK(m->setting_count >= 24);
    for (i = 0; i < 24; i++) { /* those of training */
        value_in(body(LAB_MODEL_SETTINGS), m->settings[i].name, value, sizeof value);
        snprintf(want, sizeof want, " %-13s %s\n", m->settings[i].name, value);
        CHECK(value[0] && cli_says(want));
    }
    snprintf(want, sizeof want, "parameters   %lld\n", m->about.params);
    CHECK(cli_says(want));
}

static void at_xor(void) {
    const lab_model *m = app->status->model;
    char want[400], size[48], when[32];
    size_t i;
    CHECK(says(one()->title, "text", "xor") && !texts(one()->marks)[0]);
    check_structure("xor");
    CHECK(has(body(LAB_MODEL_ABOUT), "|Parameters|13|"));
    CHECK(has(body(LAB_MODEL_ABOUT), "|Input|2 (2 values per sample)|"));
    CHECK(has(body(LAB_MODEL_ABOUT), "|Outputs|1|Training steps|4|Optimizer state|SGD's velocity"));
    CHECK(cli_says("2 (2 value(s) per sample)") && cli_says("steps        4 "));
    CHECK(has(body(LAB_MODEL_SETTINGS), "|normalize|none"));
    /* the versions, the newest first, each with what its job ended with */
    CHECK(m->version_count == 2 && !strcmp(m->versions[0].name, "xor@second"));
    for (i = 0; i < m->version_count; i++) {
        const lab_stored *x = &m->versions[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->changed, when, sizeof when);
        CHECK(!isnan(x->loss) && !isnan(x->val));
        snprintf(want, sizeof want, "|%s|%s|loss %.6g · val loss %.6g · %s · made by %s", x->name, size, x->loss,
                 x->val, when, x->made_by);
        CHECK(has(body(LAB_MODEL_VERSIONS), want));
        cli_in_music("--json", "jobs", "show", x->made_by);
        CHECK(cli_says(x->name) && cli_has_result("loss", x->loss) && cli_has_result("val_loss", x->val));
    }
    cli_in_music("models", "list", NULL, NULL);
    CHECK(cli_says("  xor@first ") && cli_says("  xor@second "));
    /* the jobs, the oldest first */
    cli_in_music("status", "xor", NULL, NULL);
    CHECK(m->job_count == 2);
    for (i = 0; i < m->job_count; i++) {
        const lab_model_job *j = &m->jobs[i];
        CHECK(cli_says(j->id) && cli_says(j->version) && cli_says(j->dataset));
        snprintf(want, sizeof want, "|%s|succeeded|train · %s · saved %s · done in ", j->id, j->dataset, j->version);
        CHECK(has(body(LAB_MODEL_JOBS), want));
    }
    CHECK(!strcmp(m->jobs[0].version, "@first"));
    click(lab_rows_find(&one()->versions, "xor@second"));
}
static int is_second(void) { return is_open("xor@second"); }
static void at_version(void) {
    CHECK(says(one()->title, "text", "xor@second") && has_focus(one()->back));
    CHECK(!in_window(one()->cards[LAB_MODEL_VERSIONS].panel) && has(body(LAB_MODEL_ABOUT), "|Its last training|loss "));
    check_structure("xor@second");
    /* it stays as it is, but for other models that are made of it */
    CHECK(in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_COPY)) && in_window(action(LAB_MODEL_GROW)));
    CHECK(in_window(action(LAB_MODEL_DOWNLOAD)) && in_window(action(LAB_MODEL_DELETE)));
    CHECK(!in_window(action(LAB_MODEL_RENAME)) && !in_window(action(LAB_MODEL_REINIT)));
    CHECK(!in_window(action(LAB_MODEL_DELETE_LATEST)) && !in_window(one()->settings.view));
    press(SDLK_RETURN); /* back to the model, */
}
static void at_xor_again(void) {
    press(SDLK_RETURN); /* and to the list */
}
static void open_names(void) {
    CHECK(has_focus(row("xor")));
    click(row("names"));
}
static void at_names(void) {
    const nodis_node *about = body(LAB_MODEL_ABOUT);
    check_structure("names");
    CHECK(has(about, "|Input|text: character ids, any number of them, one item per line|"));
    CHECK(has(about, "|Vocabulary|96 characters|In one line|text 8 -> embed 8 -> block 8 -> block 8 -> out 96|"));
    CHECK(cli_says("one item per line") && cli_says("96 characters") &&
          cli_says("text 8 -> embed 8 -> block 8 -> block 8 -> out 96"));
    CHECK(has(body(LAB_MODEL_SETTINGS), "|length|none|temperature|none|end|-|chat-user|-|chat-agent|-"));
    CHECK(has(body(LAB_MODEL_VERSIONS), "|No saved versions") && has(body(LAB_MODEL_JOBS), "|No jobs"));
    CHECK(!in_window(action(LAB_MODEL_DELETE_LATEST)) && has(about, "|Made by|no job|"));
    close_window();
}

/* ------------------------------------------------------ steps: the commands */

/* the program downloads a model into a file of the test's */
static void save_model(const char *model, const char *file) {
    char path[1024];
    const char *const args[] = {"-m", model, "save", path, NULL};
    in_dir(path, sizeof path, file);
    run_in_music(args);
}
static int same_files(const char *a, const char *b) {
    char path[1024];
    size_t na = 0, nb = 0;
    void *pa, *pb;
    int same;
    in_dir(path, sizeof path, a);
    pa = SDL_LoadFile(path, &na);
    in_dir(path, sizeof path, b);
    pb = SDL_LoadFile(path, &nb);
    same = pa && pb && na && na == nb && !memcmp(pa, pb, na);
    SDL_free(pa);
    SDL_free(pb);
    return same;
}
/* Lab's and the program's are the same, to the last bit */
static int same_models(const char *a, const char *b) {
    save_model(a, "a.nmz");
    save_model(b, "b.nmz");
    return same_files("a.nmz", "b.nmz");
}
static int exists(const char *model) {
    char want[100];
    snprintf(want, sizeof want, "  %-28s ", model);
    return strstr(cli_in_music("models", "list", NULL, NULL), want) != NULL;
}

static void load_xor(void) { click(action(LAB_MODEL_LOAD)); }
static int is_loaded(void) { return outcome_is("xor is the loaded model now"); }
static void at_loaded(void) {
    CHECK(app->topbar.model && says(app->topbar.model, "text", "Model: xor") && has(one()->marks, "|loaded"));
    CHECK(!in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_UNLOAD)));
    CHECK(has(row("xor"), "|xor|loaded|"));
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
static int is_copied(void) { return outcome_is("xor is copied as lab-copy"); }
static void at_copied(void) {
    cli_in_music("models", "copy", "xor", "cli-copy");
    CHECK(same_models("lab-copy", "cli-copy") && has(row("lab-copy"), "|13 parameters · 0 versions · sam"));
    click(action(LAB_MODEL_RENAME));
}
static void type_rename(void) {
    CHECK(says(app->form.fields[0], "value", "xor") && !can_send());
    fill(0, "xor-2");
    press(SDLK_RETURN);
}
static int is_renamed(void) { return is_open("xor-2") && outcome_is("xor is renamed to xor-2"); }
static void at_renamed(void) {
    CHECK(says(app->topbar.model, "text", "Model: xor-2") && has(one()->marks, "|loaded"));
    CHECK(exists("xor-2") && exists("xor-2@first") && exists("xor-2@second") && !exists("xor"));
    click(action(LAB_MODEL_REINIT));
}
static void type_seed(void) {
    CHECK(can_send() && has(app->form.dialog, "|xor-2 gets new random weights: what it has learned is lost."));
    type_text("7");
    press(SDLK_RETURN);
}
static int is_reinit(void) { return outcome_is("xor-2 has new random weights"); }
static void set_rate(void) {
    static const char *const same[] = {"-m", "cli-copy", "reinit", "7", NULL};
    run_in_music(same);
    CHECK(same_models("xor-2", "cli-copy"));
    lab_str(one()->settings.key, "value", "lr");
    lab_setform_reset(&one()->settings);
    CHECK(is_wide_enough(one()->settings.value));
    CHECK(says(one()->settings.value, "value", "0.5") && has(one()->settings.hint, "|A number"));
    lab_str(one()->settings.value, "value", "much");
    lab_focus(one()->settings.set);
    press(SDLK_RETURN);
}
static int is_set_refused(void) { return !one()->waiting && strstr(texts(one()->outcome), "lr") != NULL; }
static void set_right(void) {
    CHECK(says(one()->settings.value, "value", "much"));
    lab_str(one()->settings.value, "value", "0.25");
    lab_focus(one()->settings.value);
    press(SDLK_RETURN);
}
static int is_set(void) { return outcome_is("lr is changed"); }
static void at_set(void) {
    static const char *const same[] = {"-m", "cli-copy", "set", "lr", "0.25", NULL};
    run_in_music(same);
    CHECK(same_models("xor-2", "cli-copy") && has(body(LAB_MODEL_SETTINGS), "|lr|0.25|"));
    lab_focus(action(LAB_MODEL_DELETE_LATEST)); /* (it is above what shows) */
    press(SDLK_RETURN);
}
static void at_latest_question(void) {
    CHECK(question_has("|Delete the latest state of xor-2?|xor-2 as it is now is deleted. It goes on from its newest "
                       "saved version, which stays, as all the others. This cannot be undone.|Cancel|Delete"));
    answer(1);
}
static int is_latest_gone(void) {
    return outcome_is("The latest state of xor-2 is deleted: it is what its newest version was");
}
static void at_latest_gone(void) {
    CHECK(same_models("xor-2", "xor-2@second") && exists("xor-2@first"));
    click(lab_rows_find(&one()->versions, "xor-2@first"));
}
static int is_first(void) { return is_open("xor-2@first"); }
static void delete_version(void) { click(action(LAB_MODEL_DELETE)); }
static void at_version_question(void) {
    CHECK(question_has("|Delete the version xor-2@first?|This saved version is deleted. The model and its other "
                       "versions stay. This cannot be undone.|Cancel|Delete"));
    answer(1);
}
static int is_notice(const char *text) { return is_list() && !strcmp(texts(page()->notice), text); }
static int is_version_gone(void) { return is_notice("|xor-2@first is deleted"); }
static void open_last(void) {
    CHECK(!exists("xor-2@first") && exists("xor-2@second") && exists("xor-2") && has(row("xor-2"), "1 version ·"));
    click(row("xor-2"));
}
static int is_last(void) { return is_open("xor-2"); }
static void delete_model(void) { click(action(LAB_MODEL_DELETE)); }
static void refuse(void) {
    CHECK(question_has("|Delete the model xor-2?|Its saved version is deleted too: @second. This cannot be undone.|"
                       "Cancel|Delete"));
    answer(0);
}
static int is_not_asked(void) { return one()->asked == LAB_MODEL_ACTION_COUNT; }
static void delete_again(void) {
    CHECK(exists("xor-2") && !one()->waiting);
    delete_model();
}
static void agree(void) { answer(1); }
static int is_model_gone(void) { return is_notice("|xor-2 is deleted"); }
static void at_model_gone(void) {
    CHECK(!exists("xor-2") && !exists("xor-2@second") && app->topbar.model == NULL);
    close_window();
}

/* ----------------------------------------------------- steps: grow, versions */

static void click_names(void) { click(row("names")); }
static void click_grow(void) { click(action(LAB_MODEL_GROW)); }
static void type_blocks(void) {
    CHECK(can_send());
    fill(0, "0");
}
static int is_wrong(void) { return !can_send() && texts(app->form.note)[0]; }
static void type_right(void) {
    CHECK(has(app->form.note, "|The blocks are a whole number from 1 to 1000"));
    fill(0, "2");
    press(SDLK_TAB);
    type_text("lab-big");
    press(SDLK_RETURN);
}
static int is_made(void) { return outcome_is("lab-big is made: the model with more blocks"); }
static void at_made(void) {
    static const char *const same[] = {"models", "grow", "names", "--add", "2", "--as", "cli-big", NULL};
    run_in_music(same);
    CHECK(same_models("lab-big", "cli-big") && !same_models("lab-big", "names"));
    click_grow();
}
static void type_one(void) { press(SDLK_RETURN); }
static int is_grown(void) { return outcome_is("names has more blocks now"); }
static void at_grown(void) {
    CHECK(has(body(LAB_MODEL_ABOUT), "|text 8 -> embed 8 -> block 8 x3 -> out 96|"));
    lab_models_page_open(page(), "xor");
}
static void click_second(void) { click(lab_rows_find(&one()->versions, "xor@second")); }
static void load_version(void) { click(action(LAB_MODEL_LOAD)); }
static int is_version_loaded(void) { return outcome_is("xor@second is the loaded model now"); }
static void at_version_loaded(void) {
    CHECK(says(app->topbar.model, "text", "Model: xor@second") && has(row("xor"), "|xor|loaded|"));
    CHECK(!strstr(texts(row("names")), "loaded"));
    click(action(LAB_MODEL_UNLOAD));
}
static int is_unloaded(void) { return outcome_is("No model is loaded now"); }
static void at_unloaded(void) {
    CHECK(app->topbar.model == NULL && !texts(one()->marks)[0]);
    /* somebody else deletes what is open */
    cli_in_music("models", "delete", "xor", NULL);
    lab_backend_refresh(app->backend);
}
static int is_gone(void) { return strstr(texts(one()->outcome), "has no model named xor@second") != NULL; }
static void at_gone(void) {
    CHECK(!in_window(one()->cards[LAB_MODEL_ABOUT].panel) && !in_window(action(LAB_MODEL_LOAD)));
    CHECK(nodis_node_child_count(page()->rows.box) == 3);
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
    return is_form_gone() && !strncmp(texts(one()->outcome), "|names is downloaded to ", 24);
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
    lab_model_view_say(one(), "");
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
    lab_model_view_say(one(), "");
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
    lab_model_view_say(one(), "");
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
    CHECK(!app->form.is_waiting && !texts(one()->outcome)[0] && !SDL_GetPathInfo(target, NULL));
    click_download();
}
static void type_nowhere(void) {
    fill_path("no-folder/lab.nmz");
    press(SDLK_RETURN);
}
static int is_not_written(void) { return !app->form.is_waiting && strstr(texts(app->form.note), "cannot be written"); }

/* -------------------------------------------------- steps: what one may do */

static void check_rights(int make, int change, int is_open_xor) {
    CHECK(in_window(action(LAB_MODEL_LOAD)) && in_window(action(LAB_MODEL_DOWNLOAD)));
    CHECK(in_window(action(LAB_MODEL_COPY)) == make && in_window(action(LAB_MODEL_GROW)) == make);
    CHECK(in_window(action(LAB_MODEL_RENAME)) == change && in_window(action(LAB_MODEL_REINIT)) == change);
    CHECK(in_window(action(LAB_MODEL_DELETE)) == change && in_window(one()->settings.view) == change);
    CHECK(in_window(action(LAB_MODEL_DELETE_LATEST)) == (change && is_open_xor));
    CHECK(in_window(page()->new_model) == make);
}
static void at_reader_list(void) {
    CHECK(says(app->topbar.role, "text", "reader · gpu") && !in_window(page()->new_model));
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
    int refused = code != 0 && said && (strstr(said, "forbidden") || strstr(said, "role") || strstr(said, "owner"));
    if (!refused) fprintf(stderr, "  the program says: %s\n", said ? said : "");
    SDL_free(said);
    return refused;
}
static void at_reader_loaded(void) {
    CHECK(program_is_refused("models", "copy", "xor", "mine") && program_is_refused("models", "rename", "xor", "mine"));
    CHECK(program_is_refused("models", "delete", "xor", NULL));
    close_window();
}
static void at_trainer(void) {
    check_rights(1, 0, 1);
    CHECK(program_is_refused("models", "delete", "xor", NULL) && program_is_refused("models", "rename", "xor", "mine"));
    click(action(LAB_MODEL_COPY));
}
static void type_mine(void) {
    type_text("mine");
    press(SDLK_RETURN);
}
static int is_mine_made(void) { return outcome_is("xor is copied as mine"); }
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
static int is_bigger(void) { return outcome_is("bigger is made: the model with more blocks"); }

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
    snprintf(connecting.profile, sizeof connecting.profile, "gpu");
    lab_models_page_show(page(), &connecting);
    lab_models_page_show(page(), app->status);
    CHECK(!strcmp(one()->name, "xor"));
    CHECK(has(page()->message.view, "|Can't reach " HOST "|") && !in_window(one()->view));
    start_server(&gpu);
    click(page()->message.retry);
}

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"list", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_list}, {is_xor, go_back}, {is_list, at_list_again}, {is_names, use_default},
      {is_empty, at_empty}}},
    {"many", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, start_measuring}, {are_written, start_refreshes}, {are_refreshed, at_measured},
      {is_at_top, page_down}, {is_a_page_down, press_end}, {is_at_end, press_enter}, {is_xor, at_many_versions},
      {are_refreshed, at_versions_measured}, {is_asked, at_long_question}}},
    {"details", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, at_xor}, {is_second, at_version}, {is_xor, at_xor_again},
      {is_list, open_names}, {is_names, at_names}}},
    {"commands", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, load_xor}, {is_loaded, at_loaded}, {is_form, type_copy},
      {is_refused, type_other}, {is_copied, at_copied}, {is_form, type_rename}, {is_renamed, at_renamed},
      {is_form, type_seed}, {is_reinit, set_rate}, {is_set_refused, set_right}, {is_set, at_set},
      {is_asked, at_latest_question}, {is_latest_gone, at_latest_gone}, {is_first, delete_version},
      {is_asked, at_version_question}, {is_version_gone, open_last}, {is_last, delete_model}, {is_asked, refuse},
      {is_not_asked, delete_again}, {is_asked, agree}, {is_model_gone, at_model_gone}}},
    {"grow", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_names}, {is_names, click_grow}, {is_form, type_blocks},
      {is_wrong, type_right}, {is_made, at_made}, {is_form, type_one}, {is_grown, at_grown}, {is_xor, click_second},
      {is_second, load_version}, {is_version_loaded, at_version_loaded}, {is_unloaded, at_unloaded},
      {is_gone, at_gone}}},
    {"download", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_names}, {is_names, click_download}, {is_form, type_path},
      {is_downloaded, at_downloaded}, {is_form, type_half}, {is_downloaded, at_half}, {is_form, type_there},
      {is_there, replace}, {is_downloaded, at_replaced}, {is_form, type_stopped}, {is_typed, stop},
      {is_form_gone, at_stopped}, {is_form, type_nowhere}, {is_not_written, close_window}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_reader_list}, {is_xor, at_reader}, {is_loaded, at_reader_loaded}}},
    {"trainer", with_trainer, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, at_trainer}, {is_form, type_mine},
      {is_mine_made, open_mine}, {is_mine, at_mine}, {is_names, grow_new}, {is_form, type_no_name},
      {is_bigger, close_window}}},
    {"lost", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_xor}, {is_xor, lose}, {is_lost, come_back}, {is_xor, close_window}}},
    {"local", with_local, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_local, at_local}, {is_new_model, close_window}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
