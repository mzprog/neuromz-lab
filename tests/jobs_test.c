/* jobs_test.c — the Jobs page: the list, one job and the monitor of a plan show what the neuromz program shows for the
 * same server and user, and what is done there leaves the jobs as the program's commands do. One scenario of those at
 * the end, as connect_test.
 *
 *   jobs_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "jobcells.h"
#include "shown.h"
#include "ui.h"
#include "waited.h"

#include "backend/states.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define JOB_MS 100
#define SOON_MS 300
#define JOBS 1200
#define STAGES 100
#define ANN_TOKEN "ann-" TOKEN
#define SONGS "songs-csv-0448ef7644" /* what the program calls the dataset of songs.csv */

static lab_jobs_page *page(void) { return &app->jobs; }
static lab_items *items(void) { return &app->jobs.items; }
static lab_table *list(void) { return &app->jobs.items.table; }
static lab_job_view *one(void) { return &app->jobs.one; }
static lab_plan_view *plan(void) { return &app->jobs.plan; }

/* ----------------------------------------------------------- the server */

static void new_model(const char *name) {
    const char *const args[] = {"new", "2", "3", "1", "--name", name, NULL};
    run_in_music(args);
}

/* a job on a table in the test's folder: these words (NULL: no more) before its path, and these after it */
static void submit(const char *const *before, const char *file, const char *const *after) {
    const char *args[20];
    char path[1024];
    size_t n = 0;
    while (*before) args[n++] = *before++;
    in_dir(path, sizeof path, file);
    args[n++] = path;
    while (*after) args[n++] = *after++;
    args[n] = NULL;
    run_in_music(args);
}

static void train(const char *model, const char *label) {
    const char *const before[] = {"-m", model, "train", NULL};
    const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "2", "--device", "cpu", "--label",
                                 label, NULL};
    submit(before, "songs.csv", after);
}

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

/* xor with two versions and two jobs, and two other models. (ann is there too, in no project but the default one.) */
static void with_music(void) {
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_table("songs.csv", 40, 0);
    new_model("xor");
    train("xor", "first");
    train("xor", "second");
    new_model("and-9");
    new_model("and-10");
    work_in_music("token = " TOKEN);
}

/* (round 5e) the same, and a plan of 3 stages (a table of more rows than the server's jobs.split_rows, 10000) that
 * trains a copy of xor@first, which an older version is: with its weights only, then */
static void with_notes(void) {
    static const char *const copy[] = {"models", "copy", "xor@first", "fresh", NULL};
    const char *const before[] = {"-m", "fresh", "train", NULL};
    const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "1", "--device", "cpu", NULL};
    with_music();
    write_table("big.csv", 20001, 0);
    run_in_music(copy);
    submit(before, "big.csv", after);
}

/* a job that runs for long, j3, and five that wait for it */
static void with_queue(void) {
    static const char *const slow[] = {"new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    static const char *const models[] = {"slow", "xor", "and-9", "and-10", "xor", "and-9"};
    static const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "70", "--batch", "4000",
                                        "--target-loss", "0", "--device", "cpu", "--detach", NULL};
    size_t i;
    gpu.max_running = 1;
    with_music();
    write_table("long.csv", 8000, 0);
    run_in_music(slow);
    for (i = 0; i < COUNT(models); i++) {
        const char *const before[] = {"-m", models[i], "train", NULL};
        submit(before, i ? "songs.csv" : "long.csv", after);
    }
}

/* the same, but j3 ends soon and nothing waits for it */
static void with_short(void) {
    static const char *const slow[] = {"new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    static const char *const before[] = {"-m", "slow", "train", NULL};
    static const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "3", "--batch", "4000",
                                        "--target-loss", "0", "--device", "cpu", "--detach", NULL};
    with_music();
    write_table("long.csv", 8000, 0);
    run_in_music(slow);
    submit(before, "long.csv", after);
}

/* a small prediction, j3; one that is too long to show whole, j4; and a ranking of the inputs, j5 */
static void with_outputs(void) {
    static const char *const predict[] = {"-m", "xor", "predict", "--data", NULL};
    static const char *const rank[] = {"-m", "xor", "show", "importance", "--data", NULL};
    static const char *const columns[] = {"--inputs", "0-1", "--targets", "2", "--detach", NULL};
    static const char *const repeats[] = {"--inputs", "0-1", "--targets", "2", "--repeats", "3", "--detach", NULL};
    with_music();
    write_table("many.csv", 60000, 0);
    submit(predict, "songs.csv", columns);
    submit(predict, "many.csv", columns);
    submit(rank, "songs.csv", repeats);
}

/* the same, with Lab's setting for how much of a prediction is shown: 64 KiB (and not 256) */
static void with_less_output(void) {
    char *text;
    with_outputs();
    text = SDL_LoadFile(conf, NULL);
    CHECK(text != NULL);
    if (!text) return;
    { /* (Lab's own keys are above the profiles) */
        char *all = NULL;
        CHECK(SDL_asprintf(&all, "job_output_bytes = 65536\n%s", text) > 0 && write_private(conf, all) == 0);
        SDL_free(all);
    }
    SDL_free(text);
}

/* 1,200 jobs, the newest hundred of them the stages of one plan */
static void with_many(void) {
    int i;
    with_music();
    stop_server(&gpu);
    for (i = 3; i <= JOBS - STAGES; i++) copy_first_job(i);
    for (i = 1; i <= STAGES; i++) copy_first_job_as_stage(JOBS - STAGES + i, "b7", i, STAGES, "succeeded");
    start_server(&gpu);
    work_in_music("token = " TOKEN);
}

/* A job in each state that lasts: those of xor, and j7, which runs. j3 to j6 are the stages of a plan. */
static void with_states(void) {
    static const char *const slow[] = {"new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    static const char *const ended[] = {"succeeded", "failed", "cancelled", "interrupted"};
    static const char *const long_one[] = {"-m", "slow", "train", NULL}, *const others[] = {"-m", "xor", "train", NULL};
    static const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "70", "--batch", "4000",
                                        "--target-loss", "0", "--device", "cpu", "--detach", NULL};
    int i;
    gpu.max_running = 1;
    with_music();
    stop_server(&gpu);
    for (i = 0; i < 4; i++) copy_first_job_as_stage(3 + i, "b9", i + 1, 4, ended[i]);
    start_server(&gpu);
    work_in_music("token = " TOKEN);
    write_table("long.csv", 8000, 0);
    run_in_music(slow);
    submit(long_one, "long.csv", after); /* j7 */
    submit(others, "songs.csv", after);
    submit(others, "songs.csv", after);
    cli_in_music("jobs", "pause", "j9", NULL);
}

static void with_ann(const char *role) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", role, NULL};
    static const char *const before[] = {"-m", "anns", "train", NULL};
    static const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "1", "--device", "cpu", NULL};
    const char *const trainer[] = {"name", "music", "user", "ann", "role", "trainer", NULL};
    with_music();
    as_admin(&gpu, "projects.grant", trainer, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
    new_model("anns");
    submit(before, "songs.csv", after); /* j3 */
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
}
static void with_reader(void) { with_ann("reader"); }
static void with_trainer(void) { with_ann("trainer"); }

/* A job of sam that runs for long, j3, and three that wait: j4 and j5 of ann, who only reads in the project but has a
 * login that may train, and j6 of sam. */
static void with_own_jobs(void) {
    static const char *const slow[] = {"new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    static const char *const before[] = {"-m", "slow", "train", NULL}, *const again[] = {"-m", "xor", "train", NULL};
    static const char *const after[] = {"--inputs", "0-1", "--targets", "2", "--epochs", "70", "--batch", "4000",
                                        "--target-loss", "0", "--device", "cpu", "--detach", NULL};
    static const char *const predict[] = {"-m", "xor", "predict", "--data", SONGS, "--inputs", "0-1", "--targets", "2",
                                          "--detach", NULL};
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    gpu.max_running = 1;
    with_music();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    write_table("long.csv", 8000, 0);
    run_in_music(slow);
    submit(before, "long.csv", after);
    work_in_music("token = " ANN_TOKEN);
    run_in_music(predict);
    run_in_music(predict);
    work_in_music("token = " TOKEN);
    submit(again, "songs.csv", after);
    work_in_music("token = " ANN_TOKEN);
}

/* ------------------------------------------------------------------ steps */

static void look(void) {}
static void go_to_page(void) { click(app->sidemenu.entries[LAB_PAGE_JOBS].button); }
static void go_and_load(void) {
    lab_app_show_top(app, LAB_PAGE_JOBS);
    CHECK(is_loading(page()->loading, page()->known, "Loading the jobs"));
}
static int is_list(void) { return is_laid_out(list()->view); }
static int is_job(void) { return is_laid_out(one()->known); }
static int is_plan(void) { return is_laid_out(plan()->known); }
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_told(void) { return !is_asked(); }
static int is_done(void) { return !app->form.dialog && outcome_of(&page()->changer, ""); }
static int is_one_done(void) { return !app->form.dialog && outcome_of(&one()->changer, ""); }
static void forget_outcome(void) { lab_str(page()->changer.outcome, "text", ""); }
/* the state in the hero of the job that is open */
static int marked(const char *state) { return strstr(texts(one()->hero.marks), state) != NULL; }
static void open_job(const char *id) { activate(part_in(list(), id, 0), SDLK_RETURN); }

static const lab_job *job(const char *id) {
    const lab_jobs *all = app->status->jobs;
    size_t i;
    for (i = 0; all && i < all->count; i++)
        if (!strcmp(all->all[i].id, id)) return &all->all[i];
    return NULL;
}
static int state_is(const char *id, const char *state) {
    const lab_job *j = job(id);
    return !strcmp(j ? j->is_paused ? "paused" : j->state : "", state);
}
/* the program lists it in this state, too */
static int same_state(const char *id, const char *state) {
    char want[100];
    snprintf(want, sizeof want, "  %-7s %-10s %-11s", id, "train", state);
    return state_is(id, state) && strstr(cli_in_music("jobs", "list", NULL, NULL), want);
}

/* ------------------------------------------------------- steps: the list */

/* what `jobs list` and `jobs queue` print of each: "  j3      train ...", "  1  j4      train ..." */
static void ids_of(const char *text, char *out, size_t n) {
    const char *line;
    size_t used = 0;
    *out = '\0';
    for (line = text; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        int place, number = 0;
        if (sscanf(line, "  j%d ", &number) == 1 || sscanf(line, " %d j%d ", &place, &number) == 2)
            used += (size_t)snprintf(out + used, n - used, " j%d", number);
    }
}

static const char *const states[] = {"queued", "held", "preparing", "running", "succeeded", "failed", "cancelled",
                                     "interrupted"};
static size_t state; /* that is chosen, + 1 */

static void at_list(void) {
    char ids[400], place[8];
    int i;
    CHECK(says(page()->about, "text", "The jobs of the project music") && says(list()->search, "value", ""));
    ids_of(cli_in_music("jobs", "list", NULL, NULL), ids, sizeof ids);
    CHECK(same_text(rows_in(list()), ids) && !strcmp(ids, " j8 j7 j6 j5 j4 j3 j2 j1")); /* the newest first */
    CHECK(has(row_in(list(), "j1"), "|j1|xor|train|succeeded|" SONGS "|done|"));
    CHECK(has(row_in(list(), "j3"), "|j3|slow|train|"));
    ids_of(cli_in_music("jobs", "queue", NULL, NULL), ids, sizeof ids);
    CHECK(!strcmp(ids, " j4 j5 j6 j7 j8"));
    for (i = 4; i <= 8; i++) { /* their places in it */
        snprintf(ids, sizeof ids, "j%d", i);
        lab_job_cell(job(ids), LAB_JOB_PLACE, place, sizeof place);
        CHECK(atoi(place) == i - 3);
    }
    CHECK(!job("j3")->place && !job("j1")->place);
    CHECK(job("j7")->after[0] && !strcmp(job("j7")->after, "j4") && has(row_in(list(), "j7"), "|after j4"));
    choose_in(list()->choice, states[state++]);
}
/* each state that the program can choose, and then the queue */
static int is_state(void) { return says(list()->choice, "value", states[state - 1]) && are_rows_shown(list()); }
static void at_state(void) {
    char ids[400];
    ids_of(cli_in_music("jobs", "list", "--state", states[state - 1]), ids, sizeof ids);
    CHECK(same_text(rows_in(list()), ids));
    if (!ids[0]) CHECK(has(list()->none, "|No jobs like this"));
    choose_in(list()->choice, state < COUNT(states) ? states[state] : "In the queue");
    state++;
}
static int are_all_states(void) {
    if (state > COUNT(states)) return says(list()->choice, "value", "In the queue") && are_rows_shown(list());
    if (is_state()) at_state();
    return 0;
}
static void at_queue(void) {
    CHECK(same_text(rows_in(list()), " j8 j7 j6 j5 j4") && total_has(list(), "|5 of 8 jobs"));
    search_in(list(), "and-9");
}
static int is_and_9(void) { return total_has(list(), "|2 of 8 jobs"); }
static void at_and_9(void) {
    CHECK(same_text(rows_in(list()), " j8 j5"));
    sort_by(list(), 0);
}
static int is_by_job(void) { return is_sorted_by(list(), 0, 0); }
static void at_by_job(void) {
    CHECK(same_text(rows_in(list()), " j5 j8"));
    open_job("j5");
}
static int is_j5(void) { return is_job() && !strcmp(one()->id, "j5"); }
static void at_j5(void) {
    CHECK(has(one()->hero.facts, "train · model and-9 · data " SONGS " · owner sam · project music · created "));
    CHECK(has(one()->hero.marks, "|queued") && has(one()->way, "|Jobs|›|j5") && has_focus(one()->back));
    CHECK(says(one()->hero.title, "text", "j5") && !in_window(one()->live.panel) && !in_window(one()->monitor));
    activate(one()->back, SDLK_RETURN);
}
static void at_same_list(void) { /* as it was left */
    CHECK(one()->view == NULL); /* (what the job's page had made is freed: round 4c, item 3) */
    CHECK(same_text(rows_in(list()), " j5 j8") && says(list()->search, "value", "and-9"));
    CHECK(is_current(list(), "j5"));
    click(app->sidemenu.entries[LAB_PAGE_HOME].button);
}
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }
/* all that the Jobs page had made is freed while it is left, and made again when it is back */
static void back_to_jobs(void) {
    CHECK(!page()->is_built && !page()->list_view && !page()->items.table.view && !one()->view && !plan()->view);
    go_to_page();
}
/* The side menu opens it: sorted as it was, and nothing is searched for or chosen. */
static int is_all(void) { return is_list() && total_has(list(), "|8 jobs"); }
static void at_all_again(void) {
    CHECK(says(list()->search, "value", "") && says(list()->choice, "value", "All states"));
    CHECK(is_sorted_by(list(), 0, 0) && same_text(rows_in(list()), " j1 j2 j3 j4 j5 j6 j7 j8"));
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ------------------------------------- steps: with one and with several */

static void pause_two(void) {
    static const char *const names[] = {"j4", "j5", NULL};
    CHECK(state_is("j3", "running") || state_is("j3", "preparing"));
    select_these(list(), names);
}
static void press_pause(void) {
    CHECK(same_text(bulk_texts(items()), "|Cancel…|Pause"));
    activate(bulk_button(items(), LAB_CHANGE_PAUSE), SDLK_RETURN);
}
static void agree(void) { answer(1); }
static void at_paused(void) {
    CHECK(has(page()->changer.outcome, "|2 jobs are paused"));
    cli_in_music("jobs", "pause", "j6", NULL);
    /* the program's own one differs from these in nothing that it lists */
    CHECK(same_state("j4", "queued") || state_is("j4", "paused"));
    cli_in_music("jobs", "show", "j4", NULL);
    CHECK(cli_says("paused: `jobs resume j4` lets it start"));
    cli_in_music("jobs", "show", "j6", NULL);
    CHECK(cli_says("paused: `jobs resume j6` lets it start"));
    forget_outcome();
    open_menu(items(), "j4");
}
static void resume_j4(void) {
    CHECK(same_text(menu_texts(), "|Cancel…|Resume|Start first|Start before…"));
    pick("Resume");
}
static void at_resumed(void) {
    CHECK(has(page()->changer.outcome, "|j4 is resumed") && same_state("j4", "queued"));
    forget_outcome();
    open_menu(items(), "j8");
}
static void move_j8(void) { pick("Start first"); }
static void at_moved(void) {
    char ids[400];
    ids_of(cli_in_music("jobs", "queue", NULL, NULL), ids, sizeof ids);
    CHECK(!strncmp(ids, " j8", 3) && job("j8")->place == 1 && job("j4")->place == 2);
    open_job("j7");
}
static int is_j7(void) { return is_job() && !strcmp(one()->id, "j7"); }
/* the same can be done on its own page */
static nodis_node *action(const char *text) {
    const lab_item_action *all = lab_item_actions(LAB_ITEMS_JOB);
    size_t i = 0;
    while (strcmp(all[i].text, text)) i++;
    return one()->actions[i];
}
static void cancel_j7(void) {
    CHECK(in_window(action("Cancel…")) && in_window(action("Pause")) && in_window(action("Start first")));
    CHECK(!in_window(action("Retry")) && !in_window(action("Resume")) && !in_window(action("Delete…")));
    CHECK(has(one()->news, "|It waits "));
    activate(action("Cancel…"), SDLK_RETURN);
}
static int is_j7_cancelled(void) { return is_one_done() && marked("|cancelled"); }
static void retry_j7(void) {
    cli_in_music("jobs", "show", "j7", NULL);
    CHECK(cli_says("  j7      train      cancelled") && has(one()->changer.outcome, "|j7 is cancelled"));
    CHECK(in_window(action("Retry")) && in_window(action("Delete…")) && !in_window(action("Cancel…")));
    activate(action("Retry"), SDLK_RETURN);
}
static int is_j7_queued(void) { return is_one_done() && marked("|queued"); }
static void cancel_again(void) { activate(action("Cancel…"), SDLK_RETURN); }
static void delete_j7(void) { activate(action("Delete…"), SDLK_RETURN); }
static void agree_delete(void) {
    CHECK(question_has("|Delete the job j7?|"));
    answer(1);
}
/* its page is gone with it */
static int is_j7_gone(void) { return is_list() && outcome_of(&page()->changer, "j7 is deleted"); }
static void at_j7_gone(void) {
    CHECK(!job("j7") && !strstr(cli_in_music("jobs", "list", NULL, NULL), "  j7 ") && !one()->id[0]);
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ----------------------------------------------------------- steps: prune */

static void open_prune(void) {
    CHECK(in_window(page()->prune));
    cli_in_music("jobs", "cancel", "j7", NULL);
    activate(page()->prune, SDLK_RETURN);
}
static void prune_wrong(void) {
    lab_str(app->form.fields[1], "value", "3 days");
    lab_focus(app->form.fields[2]);
    type_text("x");
}
static int is_age_wrong(void) {
    return strstr(texts(app->form.dialog), "|The time is a number with its unit: ") != NULL;
}
static void prune_failed(void) { /* there is none */
    lab_str(app->form.fields[1], "value", "");
    lab_str(app->form.fields[2], "value", "");
    lab_str(app->form.fields[0], "value", "failed");
    lab_focus(app->form.fields[2]);
    type_text("xor");
    press(SDLK_RETURN);
}
static void at_none(void) {
    CHECK(has(page()->changer.outcome, "|No finished job fits this: there is nothing to delete"));
    forget_outcome();
    activate(page()->prune, SDLK_RETURN);
}
static void prune_xor(void) {
    lab_focus(app->form.fields[2]);
    type_text("xor");
    press(SDLK_RETURN);
}
static int is_counted(void) { return is_asked() && strstr(question(), "|Delete 3 jobs?|") != NULL; }
static void at_count(void) {
    const char *const args[] = {"jobs", "prune", "--model", "xor", "--dry-run", NULL};
    run_in_music(args);
    CHECK(cli_says("Would delete 3 finished jobs"));
    CHECK(question_has("|Delete 3 jobs?|Those of the project music that finished, on the model xor"));
    answer(1);
}
static void at_pruned(void) {
    char ids[400];
    CHECK(has(page()->changer.outcome, "|3 jobs deleted"));
    ids_of(cli_in_music("jobs", "list", NULL, NULL), ids, sizeof ids);
    CHECK(same_text(rows_in(list()), ids) && !strcmp(ids, " j8 j6 j5 j4 j3"));
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ------------------------------------------------- steps: a job that runs */

static Uint64 noted;
static int soon(void) { return SDL_GetTicks() >= noted; }

/* what `jobs output` prints, after the line that names the server */
static const char *output_of(const char *id) {
    const char *all = cli_in_music("jobs", "output", id, NULL);
    CHECK(!strncmp(all, "=> server ", 10) && strchr(all, '\n'));
    return strchr(all, '\n') ? strchr(all, '\n') + 1 : "";
}
static void open_j3(void) { open_job("j3"); }
static int is_live(void) { return is_job() && in_window(one()->live.panel) && one()->app->status->job->live.done > 0; }
static double seen_done;
static void at_live(void) {
    const lab_live *j = &app->status->job->live;
    char text[100];
    seen_done = j->done;
    CHECK(has(one()->hero.marks, "|running") && in_window(action("Cancel…")));
    snprintf(text, sizeof text, "|%d%%|epoch %lld/3", (int)(100 * j->done), j->epoch);
    CHECK(has(one()->live.body, text) && has(one()->live.body, "|Time left|"));
    CHECK(strstr(texts(one()->live.body), "plan") == NULL);
}
/* it goes on by itself, and to its end */
static int is_further(void) { return is_live() && app->status->job->live.done > seen_done; }
static int is_over(void) { return is_job() && marked("|succeeded"); }
static void at_over(void) {
    const lab_job_details *d = app->status->job;
    char want[100];
    CHECK(!in_window(one()->live.panel) && has(one()->hero.facts, " · took ") && !d->live.id[0]);
    CHECK(same_text(d->job.state, "succeeded") && !in_window(action("Cancel…")) && in_window(action("Delete…")));
    cli_in_music("--json", "jobs", "show", "j3");
    CHECK(cli_has_result("loss", d->job.loss) && cli_has_result("epochs", 3));
    snprintf(want, sizeof want, "|Loss|%.6g", d->job.loss);
    CHECK(has(one()->details.body, "|Result|trained 3 epochs") && has(one()->details.body, want));
    activate(one()->back, SDLK_RETURN);
}
/* the list knows it, too */
static int is_listed_over(void) { return is_list() && state_is("j3", "succeeded"); }

/* ------------------------------------------- steps: its notes, its part (round 5e) */

static void open_plan_job(void) { lab_app_open_job(app, "j3"); }
static int is_plan_job(void) {
    return is_job() && !strcmp(one()->id, "j3") && job("j3") && !strcmp(job("j3")->state, "succeeded");
}
/* what the server notes of the job, and the part of the data that its stage read, as the program shows them */
static void at_j3_notes(void) {
    const char *said = cli_in_music("jobs", "show", "j3", NULL);
    int is_noted = strstr(said, "note: the model's file holds its weights only") != NULL;
    const char *part = strstr(said, "part big-csv-");
    CHECK(is_noted == server_has(&gpu, "weights-only-versions"));
    CHECK(has(one()->details.body, "|Note|the model's file holds its weights only") == is_noted);
    CHECK((part != NULL) == server_has(&gpu, "split-on-demand"));
    CHECK(has(one()->details.body, "|Part|big-csv-") == (part != NULL));
    CHECK(!part || has(one()->details.body, ", not on disk (deleted when its stage ended)|"));
    close_window();
}

/* ------------------------------------------------- steps: what a job wrote */

static void wait_for_outputs(void) {
    const char *const args[] = {"jobs", "wait", "j3", "j4", "j5", NULL};
    run_in_music(args);
    click(app->sidemenu.entries[LAB_PAGE_JOBS].button);
}
static int is_open(const char *id) { return is_job() && !strcmp(one()->id, id) && app->status->job; }
static int is_j3(void) { return is_open("j3"); }
static void at_rows(void) {
    const char *shown = one()->output.shown;
    CHECK(in_window(one()->output.card.panel) && !in_window(one()->ranking.panel) && shown);
    CHECK(same_text(shown ? shown : "", output_of("j3")) && strlen(shown) > 100);
    CHECK(has(one()->output_about, "|All of it: ") && has(one()->details.body, "|Result|40 rows predicted"));
    activate(one()->back, SDLK_RETURN);
}
static void open_j4(void) { open_job("j4"); }
static void at_less(void) {
    const char *shown = one()->output.shown;
    size_t n = shown ? strlen(shown) : 0;
    const char *all = output_of("j4");
    CHECK(n > 48 << 10 && n <= 64 << 10 && !strncmp(all, shown, n) && strlen(all) > n && shown[n - 1] == '\n');
    CHECK(has(one()->output_about, "|The first "));
    close_window();
}
static int is_j4(void) { return is_open("j4"); }
static void at_long(void) {
    const char *shown = one()->output.shown;
    size_t n = shown ? strlen(shown) : 0;
    const char *all = output_of("j4");
    CHECK(n > 200 << 10 && n <= 256 << 10 && !strncmp(all, shown, n) && strlen(all) > n && shown[n - 1] == '\n');
    CHECK((long long)strlen(all) == app->status->job->output_size && has(one()->output_about, "|The first "));
    activate(one()->save, SDLK_RETURN);
}
static char *load(const char *file, size_t *size) {
    char path[1024], *text;
    in_dir(path, sizeof path, file);
    text = SDL_LoadFile(path, size);
    CHECK(text != NULL);
    return text;
}
static void save_rows(void) {
    static char path[1024];
    in_dir(path, sizeof path, "lab-j4.csv");
    lab_str(app->form.fields[0], "value", "");
    lab_focus(app->form.fields[0]);
    type_text(path);
    press(SDLK_RETURN);
}
static void at_saved(void) {
    const char *const before[] = {"jobs", "output", "j4", "--out", NULL}, *const nothing[] = {NULL};
    size_t n = 0, m = 0;
    char *a, *b;
    submit(before, "cli-j4.csv", nothing);
    a = load("lab-j4.csv", &n);
    b = load("cli-j4.csv", &m);
    CHECK(has(one()->changer.outcome, "|The output of j4 is saved in ") && n == m && a && b && !memcmp(a, b, n));
    SDL_free(a);
    SDL_free(b);
    activate(one()->back, SDLK_RETURN);
}
static void open_j5(void) { open_job("j5"); }
static int is_ranking(void) { return is_open("j5") && is_laid_out(one()->ranks.view); }
static void at_ranking(void) {
    const lab_job_details *d = app->status->job;
    size_t i;
    CHECK(d->rank_count == 2 && !in_window(one()->output.card.panel));
    cli_in_music("jobs", "output", "j5", NULL);
    for (i = 0; i < d->rank_count; i++) {
        const lab_rank *x = &d->ranks[i];
        char interval[80], weight[40], want[300];
        snprintf(interval, sizeof interval, "%.4g [%.4g, %.4g]", x->delta, x->delta - x->ci95, x->delta + x->ci95);
        snprintf(weight, sizeof weight, "%.4g", x->weight);
        snprintf(want, sizeof want, "  %4d  %-24.24s %6d  %-26s %-12s%s%s\n", (int)i + 1, x->name, (int)x->inputs,
                 interval, weight, x->verdict[0] ? "  " : "", x->verdict);
        CHECK(cli_says(want));
        snprintf(want, sizeof want, "|%.4g|%.4g to %.4g|%s%s%s", x->delta, x->delta - x->ci95, x->delta + x->ci95,
                 weight, x->verdict[0] ? "|" : "", x->verdict);
        CHECK(has(row_in(&one()->ranks, x->name), want));
    }
    CHECK(has(one()->notes, "|Samples|40") && has(one()->notes, "|Shuffled|3 times each"));
    close_window();
}

/* ------------------------------------------------------- steps: the plan */

static int runs_on_home(void) {
    if (in_window(app->home.running.panel)) return app->status->live.stage == 1;
    lab_backend_refresh(app->backend); /* it may wait still */
    return 0;
}
static void open_monitor(void) {
    click(app->home.monitor);
    start_waiting();
}
static int leaves;
static int plan_ended(void) {
    const lab_plan *p = app->status->plan;
    if (is_plan() && in_window(plan()->live.panel)) note_live(plan()->live.body);
    if (is_plan() && !leaves && p && p->live.stage == 2) {
        /* Away for a moment, and back from a job of it: the jobs do not know. */
        leaves = 1;
        CHECK(app->pages.current == LAB_PAGE_JOBS && has(plan()->way, "|Jobs|›|Plan of slow"));
        activate(part_in(&plan()->stages, p->live.id, 0), SDLK_RETURN);
    } else if (leaves == 1 && is_job() && in_window(one()->monitor)) {
        leaves = 2;
        CHECK(app->status->job->job.stage == 2 && in_window(one()->live.panel));
        activate(one()->monitor, SDLK_RETURN);
    } else if (leaves == 2 && is_plan()) {
        leaves = 3;
        CHECK(plan()->to_job && plan()->wanted.batch[0] && has(plan()->way, "|›|Plan of slow"));
    }
    return has_waited();
}
static void at_plan_ended(void) {
    CHECK(leaves == 3);
    compare_with_wait();
    lab_backend_refresh(app->backend);
    noted = SDL_GetTicks() + SOON_MS;
}
/* what a check asks for while a plan works on the monitor: the follow of its jobs keeps it, the check reads its batch
 * no more (round 4c, item 23) */
#define READS_MS 250  /* the backend's check interval here */
#define WATCH_MS 2500 /* how long the reads are counted */
static int job_lists, project_lists, batch_lists;
static int is_plan_busy(void) {
    const lab_plan *p = app->status->plan;
    size_t i;
    for (i = 0; p && i < p->count; i++)
        if (!lab_job_has_ended(p->stages[i].job.state)) return 1;
    return 0;
}
static int is_plan_known(void) { return is_plan() && app->status->plan && app->status->plan->count == 3 && is_plan_busy(); }
static void note_reads(void) {
    job_lists = requests_of(&gpu, "jobs.list");
    project_lists = requests_of(&gpu, "projects.list");
    batch_lists = requests_of(&gpu, "batches.list");
    noted = SDL_GetTicks();
}
static int has_watched(void) { return SDL_GetTicks() - noted > WATCH_MS; }
static void at_plan_reads(void) {
    int j = requests_of(&gpu, "jobs.list") - job_lists, p = requests_of(&gpu, "projects.list") - project_lists,
        b = requests_of(&gpu, "batches.list") - batch_lists;
    /* a check: the projects (one list) and the jobs that run (one list of jobs), and no more: the Jobs page's list is
     * not shown under the monitor, so it and its batches are not read; one check may be counted in part at either end */
    CHECK(is_plan_busy() && p >= 4 && j <= p + 1 && b == 0);
    if (!(p >= 4 && j <= p + 1 && b == 0)) fprintf(stderr, "  %d checks, %d lists of jobs, %d of batches\n", p, j, b);
    cli_in_music("batch", "cancel", app->status->plan->batch, NULL); /* (four of them, the last NULL) */
    close_window();
}
static void open_monitor_now(void) { click(app->home.monitor); }
/* at once, before the server is asked: the stage that runs, as Home knew it, and the rest when that comes */
static int is_monitor_open(void) { return app->pages.current == LAB_PAGE_JOBS; }
static char live_job[32];
static void at_monitor_open(void) {
    const lab_live *l = &app->status->live;
    char want[200];
    CHECK(plan()->early || app->status->plan); /* (the server's may have come already) */
    CHECK(in_window(plan()->known) && !in_window(plan()->loading) && in_window(plan()->live.panel));
    CHECK(l->id[0] && l->batch[0] && part_in(&plan()->stages, l->id, 0) != NULL);
    snprintf(want, sizeof want, "|3 stages · 0 ended · batch %s · project default", l->batch);
    CHECK(has(plan()->hero.facts, want) && has(plan()->hero.marks, "|running"));
    /* the stage that works, as JSON, as a result on the Run page (round 4c, item 12) */
    CHECK(in_window(plan()->copy) && in_window(plan()->copy_all) && in_window(plan()->save));
    snprintf(live_job, sizeof live_job, "%s", l->id);
    SDL_SetClipboardText("");
    click(plan()->copy);
}
static int is_stage_copied(void) { return has(plan()->note, "is copied"); }
static void at_stage_copied(void) {
    char *text = SDL_GetClipboardText(), want[100], model[200 + LAB_NAME_SIZE];
    const char *at = text;
    int stages = 0;
    snprintf(want, sizeof want, "\"job\": \"%s\"", live_job);
    snprintf(model, sizeof model, "\"model\": \"%s\"", plan()->wanted.model);
    for (; at && (at = strstr(at, "\"stage\": ")) != NULL; at++) stages++;
    CHECK(text && strstr(text, want) && stages == 1 && strstr(text, model) && strstr(text, "\"jobs\": ["));
    CHECK(has(plan()->note, "|Stage ") && !plan()->is_exporting);
    SDL_free(text);
}

/* each stage as the program's last line about it */
static void at_stages(void) {
    const lab_plan *p = app->status->plan;
    const char *said = waited_text();
    char want[300 + 2 * LAB_NAME_SIZE], loss[40], val[40], time[40];
    size_t i;
    CHECK(p && p->count == 3 && p->total == 3 && !p->live.id[0] && !in_window(plan()->live.panel));
    CHECK(says(plan()->chart, "legend", "top")); /* (above the plot, where it covers nothing) */
    snprintf(want, sizeof want, ": 3 stages (batch %s), ", p->batch);
    CHECK(strstr(said, want) != NULL);
    snprintf(want, sizeof want, "|3 stages · 3 ended · batch %s · project default", p->batch);
    CHECK(has(plan()->hero.facts, want) && has(plan()->hero.marks, "|ended") && in_window(plan()->losses.panel));
    for (i = 0; i < p->count; i++) {
        const lab_job *j = &p->stages[i].job;
        lab_format_duration(j->elapsed_s, time, sizeof time);
        /* (round 6a) the version's whole name, MODEL@LABEL, in both */
        CHECK(!strncmp(j->version, p->model, strlen(p->model)) && j->version[strlen(p->model)] == '@');
        snprintf(want, sizeof want, "  stage %d/3  %-7s %s  succeeded  loss %.6g  val %.6g  %s", (int)i + 1, j->id,
                 j->version, j->loss, j->val, time);
        CHECK(strstr(said, want) != NULL);
        lab_format_loss(j->loss, loss, sizeof loss);
        lab_format_loss(j->val, val, sizeof val);
        snprintf(want, sizeof want, "|%d/3|%s|%s|succeeded|%s|%s|%s", (int)i + 1, j->id, j->version, loss, val, time);
        CHECK(has(row_in(&plan()->stages, j->id), want));
    }
    activate(plan()->back, SDLK_RETURN);
}
static void open_model_slow(void) { lab_app_open_model(app, "slow"); }
static int has_monitor(void) { return in_window(app->models.one.monitor) && is_laid_out(app->models.one.monitor); }
static void from_model(void) { activate(app->models.one.monitor, SDLK_RETURN); }
static void at_from_model(void) {
    CHECK(app->pages.current == LAB_PAGE_JOBS && !plan()->to_job && has(plan()->hero.facts, "|3 stages · 3 ended"));
    cli("jobs", "list", "--state", "succeeded");
    CHECK(cli_says("(3 with state succeeded"));
    close_window();
}

/* jobs that wait and are in no plan: in turn, as the program does */
static void open_model_xor(void) { lab_app_open_model(app, "xor"); }
static void at_turns(void) {
    const lab_plan *p = app->status->plan;
    CHECK(p->count == 2 && !p->batch[0] && !strcmp(p->stages[0].job.id, "j4") && !strcmp(p->stages[1].job.id, "j7"));
    CHECK(has(plan()->hero.facts, "|2 jobs, one after the other, and no plan · 0 ended · project music"));
    CHECK(has(plan()->hero.marks, "|waiting") && has(row_in(&plan()->stages, "j7"), "|2/2|j7|queued|after j4"));
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

/* ------------------------------------- steps: how each state looks, everywhere */

static const struct {
    const char *id, *state;
} all_states[] = {{"j1", "succeeded"},   {"j3", "succeeded"}, {"j4", "failed"}, {"j5", "cancelled"},
                  {"j6", "interrupted"}, {"j7", "running"},   {"j8", "queued"}, {"j9", "paused"}};

/* those of the model of a table, NULL: of all */
static void check_states(const lab_table *t, const char *model) {
    size_t i;
    for (i = 0; i < COUNT(all_states); i++) {
        const char *of = strcmp(all_states[i].id, "j7") ? "xor" : "slow";
        if (!model || !strcmp(of, model)) check_state_row(t, all_states[i].id, all_states[i].state);
    }
}
static int runs_j7(void) {
    if (is_list() && state_is("j7", "running") && are_rows_shown(list())) return 1;
    if (is_list() && !state_is("j7", "running")) lab_backend_refresh(app->backend);
    return 0;
}
static size_t hero; /* the job whose page shows */
static void open_hero(void) {
    lab_app_open_job(app, all_states[hero].id);
    CHECK(is_loading(one()->loading, one()->known, "Loading the job"));
}
static void at_all_states(void) {
    check_states(list(), NULL);
    open_hero();
}
static int all_heroes(void) {
    static int laid_out;
    if (hero == COUNT(all_states)) return 1;
    if (!is_job() || strcmp(one()->id, all_states[hero].id) || laid_out++ < 3) return 0;
    laid_out = 0;
    check_state(one()->hero.marks, all_states[hero].state);
    CHECK(in_window(one()->live.panel) == !strcmp(all_states[hero].state, "running"));
    if (in_window(one()->live.panel)) {
        CHECK(in_window(nodis_node_prev_sibling(one()->live.title)));
        CHECK(!strcmp(texts(one()->live.title), "|Running now"));
    }
    if (++hero < COUNT(all_states)) open_hero();
    return 0;
}
static void open_states_plan(void) {
    static const lab_jobs_wanted w = {.model = "xor", .batch = "b9"};
    lab_app_open_plan(app, &w);
    /* the stages that the list has show at once, before the server tells the rest */
    CHECK(plan()->early && plan()->early->count == 4 && !nodis_node_parent(plan()->loading));
    CHECK(nodis_node_parent(plan()->known) && has(plan()->hero.facts, "|4 stages · "));
}
static int is_states_plan(void) { return is_plan() && row_count(&plan()->stages) == 4; }
static void at_states_plan(void) {
    size_t i;
    for (i = 1; i <= 4; i++) check_state_row(&plan()->stages, all_states[i].id, all_states[i].state);
    lab_app_open_project(app, "music");
    lab_check(nodis_node_set_int(app->projects.one.tabs, "selected", LAB_ITEMS_JOBS));
}
static lab_table *project_jobs(void) { return &app->projects.one.items[LAB_ITEMS_JOBS].table; }
static int are_project_jobs(void) { return is_laid_out(project_jobs()->view) && row_count(project_jobs()) == 9; }
static void open_jobs_of(const char *model) {
    lab_app_open_model(app, model);
    lab_check(nodis_node_set_int(app->models.one.tabs, "selected", LAB_MODEL_JOBS));
}
static void at_project_jobs(void) {
    check_states(project_jobs(), NULL);
    open_jobs_of("xor");
}
static int are_model_jobs(const char *model, size_t count) {
    const lab_model_view *v = &app->models.one;
    int64_t tab = 0;
    if (strcmp(v->name, model) || !is_laid_out(v->known)) return 0;
    nodis_node_get_int(v->tabs, "selected", &tab);
    if (tab != LAB_MODEL_JOBS) lab_check(nodis_node_set_int(v->tabs, "selected", LAB_MODEL_JOBS));
    return is_laid_out(v->jobs.view) && row_count(&v->jobs) == count;
}
static int are_xor_jobs(void) { return are_model_jobs("xor", 8); }
static void at_xor_jobs(void) {
    check_states(&app->models.one.jobs, "xor");
    open_jobs_of("slow");
}
static int are_slow_jobs(void) { return are_model_jobs("slow", 1); }
static void at_slow_jobs(void) {
    check_states(&app->models.one.jobs, "slow");
    lab_app_show_top(app, LAB_PAGE_HOME);
}
static int runs_at_home(void) { return is_laid_out(app->home.running.panel); }
static void at_home_state(void) {
    const nodis_node *title = app->home.running.title, *dot = nodis_node_prev_sibling((nodis_node *)title);
    nodis_color c = {0};
    CHECK(dot && has_color(nodis_node_first_child((nodis_node *)dot), theme->accent));
    CHECK(nodis_node_get_color(title, "color", &c) == NODIS_OK && !memcmp(&c, &theme->accent, sizeof c));
    cli_in_music("jobs", "cancel", "j7", NULL);
    close_window();
}

/* --------------------------------- steps: how long a pass of the loop takes */

static void at_many(void) {
    CHECK(total_has(list(), "|1,200 jobs") && page_is(list(), "Page 1 of 24"));
    CHECK(!strncmp(rows_in(list()), " j1200 j1199", 12));
}
static void sort_jobs(int i) { (void)i, sort_by(list(), 3); }
static void turn_page(int i) { activate(i % 2 ? list()->previous : list()->next, SDLK_RETURN); }
static void search_jobs(int i) { search_in(list(), i % 2 ? "xor" : "9"); }
static void choose_state(int i) {
    lab_str(list()->search, "value", "");
    choose_in(list()->choice, i % 2 ? "All states" : "failed");
}
static void select_all(int i) {
    if (i % 2) activate(list()->clear, SDLK_RETURN);
    else activate(list()->all, SDLK_SPACE);
}
static void refresh(int i) { (void)i, lab_backend_refresh(app->backend); }
static void go_away(int i) { lab_app_show_top(app, i % 2 ? LAB_PAGE_JOBS : LAB_PAGE_HOME); }
static void open_and_back(int i) {
    if (i % 2) activate(one()->back, SDLK_RETURN);
    else open_job("j1200");
}
static void plan_and_back(int i) {
    static const lab_jobs_wanted w = {.model = "xor"};
    if (i % 2) activate(plan()->back, SDLK_RETURN);
    else lab_app_open_plan(app, &w);
}
static const act acts[] = {{"sorting", sort_jobs},     {"another page", turn_page},     {"searching", search_jobs},
                           {"a state", choose_state},  {"selecting a page", select_all}, {"a status", refresh},
                           {"another page of Lab", go_away}, {"a job", open_and_back}, {"a plan", plan_and_back},
                           {"a slow pass (on purpose)", slow_pass}};
static int all_acted(void) { return all_done(acts, COUNT(acts)); }
static void open_plan(void) { plan_and_back(0); }
static int is_big_plan(void) { return is_plan() && app->status->plan && app->status->plan->count == STAGES; }
static void at_big_plan(void) {
    /* in pages of 50, as Lab's other tables (round 4c, item 7) */
    CHECK(has(plan()->hero.facts, "|100 stages · 100 ended · batch b7") && in_window(plan()->stages.pager));
    CHECK(page_is(&plan()->stages, "Page 1 of 2") && row_count(&plan()->stages) == 50);
    CHECK(row_in(&plan()->stages, "j1101") && row_in(&plan()->stages, "j1150") && !lab_table_row(&plan()->stages, "j1151"));
}
static void scroll(int i) { lab_num(plan()->scroll, "offset_y", i % 2 ? 0 : 900); }
static void sort_stages(int i) { (void)i, sort_by(&plan()->stages, 4); }
static const act plan_acts[] = {{"a plan's status", refresh}, {"scrolling it", scroll}, {"sorting it", sort_stages}};
static int plan_acted(void) { return all_done(plan_acts, COUNT(plan_acts)); }
/* all of it, as JSON: to the clipboard, and into a file (round 4c, item 12) */
static void copy_all_stages(void) {
    SDL_SetClipboardText("");
    click(plan()->copy_all);
}
static int is_plan_copied(void) { return has(plan()->note, "|The plan is copied"); }
static void at_plan_copied(void) {
    char *text = SDL_GetClipboardText();
    const char *at = text;
    int stages = 0;
    for (; at && (at = strstr(at, "\"stage\": ")) != NULL; at++) stages++;
    CHECK(text && stages == STAGES && strstr(text, "\"batch\": \"b7\"") && strstr(text, "\"stages\": 100"));
    CHECK(strstr(text, "\"job\": \"j1101\"") && strstr(text, "\"job\": \"j1200\"") && strstr(text, "\"loss\": "));
    SDL_free(text);
    CHECK(SDL_SetHint(SDL_HINT_FILE_DIALOG_DRIVER, "none-for-the-test")); /* (no dialog opens on the desktop) */
    click(plan()->save);
}
static int is_export_refused(void) { return !plan()->is_exporting && has(plan()->note, "file dialog"); }
static void at_export_refused(void) {
    CHECK(says(plan()->note, "text", lab_no_file_dialog()) && !plan()->export);
}
/* one that goes on while the monitor is left and opened again is not lost: it ends, and says so (round 4c) */
static void leave_and_reopen(void *user) { /* (posted after the click: it comes while that is written) */
    (void)user;
    CHECK(plan()->is_exporting);
    lab_jobs_page_close(&app->jobs, ""); /* (as "Jobs" in the way back does: at once) */
    CHECK(!plan()->view);
    plan_and_back(0);
}
static void copy_and_reopen(void) {
    SDL_SetClipboardText("");
    click(plan()->copy_all);
    CHECK(nodis_window_post(app->win, leave_and_reopen, NULL) == NODIS_OK);
}
static int is_copied_again(void) { return is_plan() && !plan()->is_exporting && has(plan()->note, "|The plan is copied"); }
static void at_copied_again(void) {
    char *text = SDL_GetClipboardText();
    CHECK(text && strstr(text, "\"job\": \"j1101\"") && strstr(text, "\"stages\": 100"));
    SDL_free(text);
    close_window();
}

/* ------------------------------------------------- steps: what one may do */

static nodis_node *menu_button(const char *id) { return part_in(list(), id, LAB_TABLE_MENU); }
static int has_no_action(void) {
    int i;
    for (i = 0; i < LAB_ITEM_ACTIONS; i++)
        if (one()->actions[i] && in_window(one()->actions[i])) return 0;
    return 1;
}
static void at_reader(void) {
    CHECK(!strcmp(app->status->role, "reader") && !in_window(page()->prune) && !in_window(list()->all));
    CHECK(!menu_button("j3") && !menu_button("j1") && !part_in(list(), "j3", LAB_TABLE_CHECKBOX));
    open_j3();
}
static void at_reader_job(void) {
    CHECK(!strcmp(app->status->job->role, "reader") && has_no_action());
    CHECK(has(one()->details.body, "|Result|trained 1 epoch"));
    close_window();
}
static void at_trainer(void) { /* a trainer may change those of their own */
    CHECK(in_window(page()->prune) && menu_button("j3") && !menu_button("j1"));
    open_job("j1");
}
static int is_j1(void) { return is_open("j1"); }
static void at_trainer_job(void) {
    CHECK(has_no_action());
    activate(one()->back, SDLK_RETURN);
}
static void at_own_job(void) {
    CHECK(in_window(action("Delete…")));
    close_window();
}

/* One who only reads in a project has jobs there, too, and may cancel, retry, pause and resume these: as the program
 * may with that login. Another user's, or to delete one, the server refuses. */
static int is_refused(const char *command, const char *id) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", "jobs", command, id,
                                strcmp(command, "move") ? NULL : "--first", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    int is = code != 0 && said;
    SDL_free(said);
    return is;
}
static int is_owner(const char *id, const char *who) {
    const lab_job *j = job(id);
    return j && !strcmp(j->owner, who);
}
static void at_own_jobs(void) {
    static const char *const names[] = {"j4", "j5", NULL};
    CHECK(!strcmp(app->status->role, "reader") && app->status->may_train && !in_window(page()->prune));
    CHECK(is_owner("j4", "ann") && is_owner("j6", "sam"));
    CHECK(menu_button("j4") && part_in(list(), "j5", LAB_TABLE_CHECKBOX) && in_window(list()->all));
    CHECK(!menu_button("j3") && !menu_button("j6") && !part_in(list(), "j6", LAB_TABLE_CHECKBOX));
    CHECK(!menu_button("j1") && is_refused("cancel", "j6") && is_refused("pause", "j6") && is_refused("retry", "j1"));
    select_these(list(), names);
}
static void at_own_paused(void) {
    CHECK(has(page()->changer.outcome, "|2 jobs are paused") && state_is("j4", "paused") && state_is("j5", "paused"));
    cli_in_music("jobs", "show", "j4", NULL);
    CHECK(cli_says("paused: `jobs resume j4` lets it start"));
    cli_in_music("jobs", "resume", "j5", NULL);
    forget_outcome();
    open_menu(items(), "j4");
}
static void resume_own(void) {
    CHECK(same_text(menu_texts(), "|Cancel…|Resume|Start first|Start before…"));
    pick("Resume");
}
static void open_own(void) {
    CHECK(has(page()->changer.outcome, "|j4 is resumed") && state_is("j4", "queued"));
    CHECK(is_refused("move", "j6"));
    forget_outcome();
    open_menu(items(), "j5");
}
static void move_own(void) {
    CHECK(same_text(menu_texts(), "|Cancel…|Pause|Start first|Start before…"));
    pick("Start first");
}
/* The program shows the same place in the queue. */
static void at_own_moved(void) {
    const char *queue;
    CHECK(has(page()->changer.outcome, "|j5 is the first in the queue") && job("j5")->place == 1);
    queue = cli_in_music("jobs", "queue", NULL, NULL);
    CHECK(strstr(queue, "j5") && strstr(queue, "j4") && strstr(queue, "j5") < strstr(queue, "j4"));
    open_job("j4");
}
static int is_j4_open(void) { return is_open("j4"); }
static void cancel_own(void) {
    CHECK(!strcmp(app->status->job->role, "reader") && in_window(action("Cancel…")) && in_window(action("Pause")));
    CHECK(!in_window(action("Resume")) && in_window(action("Start first")) && !in_window(action("Delete…")));
    activate(action("Cancel…"), SDLK_RETURN);
}
static void retry_own(void) {
    cli_in_music("jobs", "show", "j4", NULL);
    CHECK(cli_says("cancelled") && in_window(action("Retry")) && !in_window(action("Delete…")));
    CHECK(is_refused("delete", "j4"));
    activate(action("Retry"), SDLK_RETURN);
}
static void open_their_project(void) {
    cli_in_music("jobs", "show", "j4", NULL);
    CHECK(cli_says("queued"));
    lab_app_open_project(app, "music");
    lab_check(nodis_node_set_int(app->projects.one.tabs, "selected", LAB_ITEMS_JOBS));
}
static int are_their_jobs(void) { return is_laid_out(project_jobs()->view) && row_count(project_jobs()) == 6; }
static void at_their_jobs(void) {
    CHECK(part_in(project_jobs(), "j4", LAB_TABLE_MENU) && part_in(project_jobs(), "j5", LAB_TABLE_CHECKBOX));
    CHECK(!part_in(project_jobs(), "j6", LAB_TABLE_MENU) && !part_in(project_jobs(), "j3", LAB_TABLE_MENU));
    open_menu(&app->projects.one.items[LAB_ITEMS_JOBS], "j5");
}
static void at_their_menu(void) {
    CHECK(same_text(menu_texts(), "|Cancel…|Pause|Start first|Start before…"));
    work_in_music("token = " TOKEN);
    cli_in_music("jobs", "cancel", "j3", NULL);
    close_window();
}

static int is_blank(void) { return is_laid_out(page()->message.view); }
static void at_local(void) {
    CHECK(has(page()->message.view, "|This computer has no jobs|") && in_window(page()->head));
    close_window();
}

/* -------------------------------------------------------------- scenarios */

/* ------------------------------------- (round 6a) steps: a plan that waits */

static void open_plan_monitor(void) { click(app->home.monitor); }
static int has_pause(void) {
    if (!server_has(&gpu, "batch-pause")) return is_plan();
    return is_plan() && in_window(plan()->pause);
}
static int without_pause; /* (an older server: nothing is offered, and the steps after this one only go by) */
static void pause_plan(void) {
    without_pause = !server_has(&gpu, "batch-pause");
    if (without_pause) {
        CHECK(!in_window(plan()->pause) && !in_window(plan()->resume));
        return;
    }
    click(plan()->pause);
}
static int is_plan_paused(void) { /* (each stage that waits is paused: their states come one by one) */
    if (without_pause) return 1;
    return in_window(plan()->resume) && !in_window(plan()->pause) && !plan()->is_holding &&
           says(plan()->note, "text",
                "The plan is paused: the stage that runs ends, and the next ones wait until it is resumed") &&
           has(plan()->hero.facts, " paused · ");
}
static void at_plan_paused(void) {
    if (without_pause) return;
    cli_in_music("batch", "show", app->status->plan->batch, NULL);
    CHECK(cli_says(" paused"));
    click(plan()->resume);
}
static int is_plan_resumed(void) {
    if (without_pause) return 1;
    return !plan()->is_holding && !in_window(plan()->resume) && says(plan()->note, "text", "The plan goes on");
}

static const scenario scenarios[] = {
    {"list", with_queue, LONG_MS, LONG_MS,
     {{connected, go_and_load}, {is_list, at_list}, {are_all_states, at_queue}, {is_and_9, at_and_9},
      {is_by_job, at_by_job}, {is_j5, at_j5}, {is_list, at_same_list}, {is_home, back_to_jobs},
      {is_all, at_all_again}}},
    {"notes", with_notes, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_list, open_plan_job}, {is_plan_job, at_j3_notes}}},
    {"actions", with_queue, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, pause_two}, {are_selected, press_pause}, {is_asked, agree},
      {is_done, at_paused}, {is_menu, resume_j4}, {is_done, at_resumed}, {is_menu, move_j8}, {is_done, at_moved},
      {is_j7, cancel_j7}, {is_asked, agree}, {is_j7_cancelled, retry_j7}, {is_j7_queued, cancel_again},
      {is_asked, agree}, {is_j7_cancelled, delete_j7}, {is_asked, agree_delete}, {is_j7_gone, at_j7_gone}}},
    {"prune", with_queue, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_prune}, {is_form, prune_wrong}, {is_age_wrong, prune_failed},
      {is_done, at_none}, {is_form, prune_xor}, {is_counted, at_count}, {is_told, look}, {is_done, at_pruned}}},
    {"running", with_short, LONG_MS, JOB_MS,
     {{connected, go_to_page}, {is_list, open_j3}, {is_live, at_live}, {is_further, look}, {is_over, at_over},
      {is_listed_over, close_window}}},
    {"output", with_outputs, LONG_MS, LONG_MS,
     {{connected, wait_for_outputs}, {is_list, open_j3}, {is_j3, at_rows}, {is_list, open_j4}, {is_j4, at_long},
      {is_form, save_rows}, {is_one_done, at_saved}, {is_list, open_j5}, {is_ranking, at_ranking}}},
    {"output-setting", with_less_output, LONG_MS, LONG_MS,
     {{connected, wait_for_outputs}, {is_list, open_j4}, {is_j4, at_less}}},
    {"plan", with_server, LONG_MS, JOB_MS,
     {{connected, start_plan}, {runs_on_home, open_monitor}, {plan_ended, at_plan_ended}, {soon, at_stages},
      {is_list, open_model_slow}, {has_monitor, from_model}, {is_plan, at_from_model}}},
    {"plan-pause", with_server, LONG_MS, JOB_MS,
     {{connected, start_plan}, {runs_on_home, open_plan_monitor}, {has_pause, pause_plan}, {is_plan_paused, at_plan_paused},
      {is_plan_resumed, close_window}}},
    {"plan-reads", with_server, READS_MS, JOB_MS,
     {{connected, start_plan}, {runs_on_home, open_monitor_now}, {is_monitor_open, at_monitor_open},
      {is_stage_copied, at_stage_copied}, {is_plan_known, note_reads},
      {has_watched, at_plan_reads}}},
    {"steps", with_queue, LONG_MS, LONG_MS,
     {{connected, open_model_xor}, {has_monitor, from_model}, {is_plan, at_turns}}},
    {"many", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_many}, {all_acted, open_plan}, {is_big_plan, at_big_plan},
      {plan_acted, copy_all_stages}, {is_plan_copied, at_plan_copied}, {is_export_refused, at_export_refused},
      {is_big_plan, copy_and_reopen}, {is_copied_again, at_copied_again}}},
    {"states", with_states, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {runs_j7, at_all_states}, {all_heroes, open_states_plan},
      {is_states_plan, at_states_plan}, {are_project_jobs, at_project_jobs}, {are_xor_jobs, at_xor_jobs},
      {are_slow_jobs, at_slow_jobs}, {runs_at_home, at_home_state}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_reader}, {is_j3, at_reader_job}}},
    {"own", with_own_jobs, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_own_jobs}, {are_selected, press_pause}, {is_asked, agree},
      {is_done, at_own_paused}, {is_menu, resume_own}, {is_done, open_own}, {is_menu, move_own},
      {is_done, at_own_moved}, {is_j4_open, cancel_own}, {is_asked, agree}, {is_j7_cancelled, retry_own},
      {is_j7_queued, open_their_project},
      {are_their_jobs, at_their_jobs}, {is_menu, at_their_menu}}},
    {"trainer", with_trainer, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_trainer}, {is_j1, at_trainer_job}, {is_list, open_j3},
      {is_j3, at_own_job}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_blank, at_local}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
