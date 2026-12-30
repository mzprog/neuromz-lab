/* batches_test.c — the jobs of a tag, of a batch and of all projects, the batches of the queue, and the epochs of a
 * job, on the Jobs page: what shows is what the neuromz program says with `--tag`, `--queue-batch`, `--all-projects`,
 * `batch` and `jobs show --json`, and what is done there leaves the server as the program's commands do. One scenario
 * of those at the end, as connect_test.
 *
 *   batches_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "jobcells.h"
#include "backend/jsonread.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define JOB_MS 100
#define ANN_TOKEN "ann-" TOKEN

static lab_jobs_page *page(void) { return &app->jobs; }
static lab_items *items(void) { return &app->jobs.items; }
static lab_table *list(void) { return &app->jobs.items.table; }
static lab_items *batches(void) { return &app->jobs.batch_items; }
static lab_table *batch_list(void) { return &app->jobs.batch_items.table; }
static lab_job_view *one(void) { return &app->jobs.one; }

/* ----------------------------------------------------------- the server */

/* a command in a project of the profile, with these after it (NULL: no more) */
static const char *in_project(const char *project, const char *const *more) {
    const char *args[32] = {cli_program, "--profile", "gpu", "--project", project};
    size_t i;
    for (i = 5; *more && i < COUNT(args) - 1; i++) args[i] = *more++;
    args[i] = NULL;
    return cli_run(args);
}

static void new_model(const char *project, const char *name, const char *hidden) {
    const char *const args[] = {"new", "2", hidden, hidden, "1", "--seed", "1", "--name", name, NULL};
    in_project(project, args);
}

/* Train in the background, with the tag and in the batch if these are not NULL. */
static void train(const char *project, const char *model, const char *file, const char *epochs, const char *tag,
                  const char *batch) {
    char path[1024];
    const char *args[32] = {"-m", model, "train", path, "--inputs", "0-1", "--targets", "2", "--epochs", epochs,
                            "--batch", "4000", "--target-loss", "0", "--device", "cpu", "--detach"};
    size_t n = 17;
    in_dir(path, sizeof path, file);
    if (tag) args[n++] = "--tag", args[n++] = tag;
    if (batch) args[n++] = "--queue-batch", args[n++] = batch;
    args[n] = NULL;
    in_project(project, args);
}

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

/* In music: j1, which runs for long, and j2, in the batch b1 "monthly", with tags; j3 in the batch b2, which has no
 * label; j4 in none; and the batch b3, for two jobs that did not come. In the project default: j5, tagged as j2. */
static void with_batches(void) {
    const char *const monthly[] = {"batch", "create", "monthly", NULL}, *const plain[] = {"batch", "create", NULL};
    const char *const early[] = {"batch", "create", "for \"later\"", "--jobs", "2", NULL};
    gpu.max_running = 1;
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_table("songs.csv", 40, 0);
    write_table("long.csv", 8000, 0);
    new_model("music", "slow", "1600");
    new_model("music", "xor", "3");
    new_model("default", "far", "3");
    in_project("music", monthly);
    in_project("music", plain);
    in_project("music", early);
    train("music", "slow", "long.csv", "70", "night", "b1");
    train("music", "xor", "songs.csv", "2", "night,small", "b1");
    train("music", "xor", "songs.csv", "2", "small", "b2");
    train("music", "xor", "songs.csv", "2", NULL, NULL);
    train("default", "far", "songs.csv", "2", "small", NULL);
    work_in_music("token = " TOKEN);
}

static void with_role(const char *role) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", role, NULL};
    with_batches();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
}

/* ann only reads in music, and has a login that may train: a prediction of theirs is in b2, too. */
static void with_reader(void) {
    static const char *const before[] = {"datasets", "list", NULL};
    const char *args[] = {"-m", "xor", "predict", "--data", NULL, "--inputs", "0-1", "--targets", "2", "--queue-batch",
                          "b2", "--detach", NULL};
    static char dataset[80];
    const char *at;
    with_role("reader");
    at = strstr(in_project("music", before), "songs-csv-");
    CHECK(at != NULL);
    snprintf(dataset, sizeof dataset, "%.*s", at ? (int)strcspn(at, " ") : 0, at ? at : "");
    args[4] = dataset;
    work_in_music("token = " ANN_TOKEN);
    in_project("music", args);
}
static void with_trainer(void) {
    with_role("trainer");
    work_in_music("token = " ANN_TOKEN);
}

/* j1: thirty epochs, each validated; j2: the same on a table that takes a while */
static void with_epochs(void) {
    static const char *const files[] = {"songs.csv", "long.csv"}, *const epochs[] = {"30", "12"};
    char path[1024], val[1024];
    int i;
    with_server();
    write_table("songs.csv", 40, 0);
    write_table("val.csv", 12, 40);
    write_table("long.csv", 8000, 0);
    new_model("music", "xor", "3");
    new_model("music", "slow", "800");
    in_dir(val, sizeof val, "val.csv");
    for (i = 0; i < 2; i++) {
        const char *const args[] = {"-m", i ? "slow" : "xor", "train", path, "--inputs", "0-1", "--targets", "2",
                                    "--epochs", epochs[i], "--target-loss", "0", "--batch", i ? "2000" : "10",
                                    "--device", "cpu", i ? "--detach" : "--val-file", i ? NULL : val, NULL};
        in_dir(path, sizeof path, files[i]);
        in_project("music", args);
    }
    work_in_music("token = " TOKEN);
}

/* ------------------------------------------------------------------ steps */

static void go_to_page(void) { click(app->sidemenu.entries[LAB_PAGE_JOBS].button); }
static int is_list(void) { return is_laid_out(list()->view) && are_rows_shown(list()); }
static int is_batch_list(void) { return is_laid_out(batch_list()->view) && are_rows_shown(batch_list()); }
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_done(void) { return !app->form.dialog && outcome_of(&page()->changer, ""); }
static void forget_outcome(void) { lab_str(page()->changer.outcome, "text", ""); }
static void agree(void) { answer(1); }
static void show_tab(int k) {
    nodis_node *tabs = nodis_node_parent(page()->tab[0]);
    lab_focus(tabs);
    press(k ? SDLK_RIGHT : SDLK_LEFT);
}

/* the ids that `jobs list` prints, each after a space */
static const char *ids_of(const char *text) {
    static char out[400];
    const char *line;
    size_t used = 0;
    *out = '\0';
    for (line = text; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        int number = 0;
        if (sscanf(line, "  j%d ", &number) != 1) continue;
        used += (size_t)snprintf(out + used, sizeof out - used, " j%d", number);
    }
    return out;
}
static const char *listed(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {"jobs", "list", a, b, c, d, NULL};
    return ids_of(in_project("music", args));
}
/* the names in a dropdown, each after a "|" */
static int offers(nodis_node *dropdown, const char *want) {
    static char out[400];
    nodis_node *n;
    size_t used = 0;
    *out = '\0';
    for (n = nodis_node_first_child(dropdown); n; n = nodis_node_next_sibling(n)) {
        const char *text = "";
        nodis_node_get_string(n, "text", &text);
        used += (size_t)snprintf(out + used, sizeof out - used, "|%s", text);
    }
    return same_text(out, want);
}

/* ---------------------------------------------------------- steps: filters */

static int shows_jobs(size_t count) { return is_list() && row_count(list()) == count; }
static int are_four(void) { return shows_jobs(4); }
static void at_music(void) {
    CHECK(same_text(rows_in(list()), listed(NULL, NULL, NULL, NULL)) && says(page()->tab[0], "title", "Jobs (4)"));
    CHECK(says(page()->tab[1], "title", "Batches (3)") && is_hidden_cell(title_of(list(), 12)));
    CHECK(offers(page()->scope, "|This project|All projects"));
    CHECK(offers(page()->tags.dropdown, "|All tags|small|night"));
    CHECK(offers(page()->batches.dropdown, "|All batches|b3  for \"later\"|b2|b1  monthly"));
    choose_in(page()->tags.dropdown, "small");
}
static int are_two(void) { return shows_jobs(2); }
static void at_small(void) {
    CHECK(same_text(rows_in(list()), listed("--tag", "small", NULL, NULL)));
    choose_in(page()->batches.dropdown, "b1  monthly");
}
static int is_one(void) { return shows_jobs(1); }
static void at_both(void) {
    CHECK(same_text(rows_in(list()), listed("--tag", "small", "--queue-batch", "b1")));
    choose_in(page()->tags.dropdown, "All tags");
}
static void at_monthly(void) {
    const char *const args[] = {"batch", "show", "b1", NULL};
    CHECK(same_text(rows_in(list()), listed("--queue-batch", "b1", NULL, NULL)));
    CHECK(has(page()->about, "|The batch b1 monthly: running · jobs 0 of 2 finished · "));
    in_project("music", args);
    CHECK(cli_says("  b1       running     jobs 0/2 finished, "));
    choose_in(page()->batches.dropdown, "All batches");
}
static void choose_all(void) { choose_in(page()->scope, "All projects"); }
static int are_five(void) { return shows_jobs(5); }
static void at_all(void) {
    CHECK(same_text(rows_in(list()), listed("--all-projects", NULL, NULL, NULL)));
    CHECK(says(page()->about, "text", "The jobs of all projects that you see"));
    CHECK(!is_hidden_cell(title_of(list(), 12)) && has(row_in(list(), "j5"), "|default"));
    CHECK(has(row_in(list(), "j2"), "|music") && part_in(list(), "j5", LAB_TABLE_MENU));
    choose_in(page()->tags.dropdown, "small");
}
static int are_three(void) { return shows_jobs(3); }
/* What is done with a job of another project is done there. */
static void at_all_small(void) {
    CHECK(same_text(rows_in(list()), listed("--all-projects", "--tag", "small", NULL)));
    open_menu(items(), "j5");
}
static void cancel_far(void) { pick("Cancel…"); }
static void at_far_cancelled(void) {
    const char *const args[] = {"jobs", "show", "j5", NULL};
    CHECK(has(page()->changer.outcome, "|j5 is cancelled"));
    in_project("default", args);
    CHECK(cli_says("  j5      train      cancelled"));
    forget_outcome();
    activate(page()->prune, SDLK_RETURN);
}
/* The dialog begins with what is chosen on the page. */
static void prune_far(void) {
    CHECK(says(app->form.fields[3], "value", "small") && lab_form_is_checked(&app->form, 4));
    lab_focus(app->form.fields[3]);
    press(SDLK_RETURN);
}
static int is_counted(void) { return is_asked() && strstr(question(), "|Delete 1 job?|") != NULL; }
static void at_far_count(void) {
    const char *const args[] = {"jobs", "prune", "--tag", "small", "--all-projects", "--dry-run", NULL};
    in_project("music", args);
    CHECK(cli_says("Would delete 1 finished job"));
    CHECK(question_has("|Delete 1 job?|Those of all projects that you see that finished, with the tag small"));
    answer(1);
}
static int are_two_left(void) { return is_done() && shows_jobs(2); }
static void at_far_pruned(void) {
    CHECK(has(page()->changer.outcome, "|1 job deleted"));
    CHECK(same_text(rows_in(list()), listed("--all-projects", "--tag", "small", NULL)));
    click(app->sidemenu.entries[LAB_PAGE_HOME].button);
}
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }
static void at_music_again(void) { /* the side menu opens it with nothing chosen */
    CHECK(says(page()->tags.dropdown, "value", "All tags") && says(page()->scope, "value", "This project"));
    cli_in_music("jobs", "cancel", "j1", NULL);
    close_window();
}

/* --------------------------------------------------------- steps: batches */

static void show_batches(void) { show_tab(1); }
/* The program's line says what Lab's does, but a running batch's mini-batches done: the program is asked after Lab,
 * so it may tell more of them. */
static int says_batch(const char *all, const lab_batch *b, const char *held) {
    char head[200 + LAB_NAME_SIZE], tail[200 + LAB_NAME_SIZE];
    const char *at;
    snprintf(head, sizeof head, "  %-8s %-11s jobs %lld/%lld finished%s, ", b->id, b->state, b->finished, b->jobs, held);
    snprintf(tail, sizeof tail, "/%lld%s mini-batches  %s  ", b->total, b->is_open ? "+" : "", b->owner);
    at = strstr(all, head);
    if (!at) return 0;
    at += strlen(head);
    if (strtoll(at, NULL, 10) != b->done && (strcmp(b->state, "running") || strtoll(at, NULL, 10) < b->done)) return 0;
    at += strspn(at, "0123456789");
    return !strncmp(at, tail, strlen(tail));
}

/* each row says what the program's line says */
static void check_batches(void) {
    const lab_jobs *j = app->status->jobs;
    size_t i;
    const char *all = cli_in_music("batch", "list", NULL, NULL);
    CHECK(row_count(batch_list()) == j->batch_count);
    for (i = 0; i < j->batch_count; i++) {
        const lab_batch *b = &j->batches[i];
        char held[80] = "", want[400 + LAB_NAME_SIZE], jobs[160], row[400];
        if (b->held) snprintf(held, sizeof held, ", %lld held for room in the queue", b->held);
        snprintf(want, sizeof want, "  %-8s %-11s jobs %lld/%lld finished%s, %lld/%lld%s mini-batches  %s  ", b->id,
                 b->state, b->finished, b->jobs, held, b->done, b->total, b->is_open ? "+" : "", b->owner);
        CHECK((says_batch(all, b, held) || cli_says(want)) && (!b->label[0] || cli_says(b->label)));
        lab_batch_jobs(b, jobs, sizeof jobs);
        snprintf(row, sizeof row, "|%s|", b->id);
        CHECK(has(row_in(batch_list(), b->id), row) && has(row_in(batch_list(), b->id), jobs));
        CHECK(!b->label[0] || has(row_in(batch_list(), b->id), b->label));
        check_state_row(batch_list(), b->id, b->state);
    }
}
static void at_batches(void) {
    CHECK(same_text(rows_in(batch_list()), " b3 b2 b1"));
    check_batches();
    CHECK(has(row_in(batch_list(), "b3"), "|none yet, 2 to come") && has(row_in(batch_list(), "b2"), "|b2|"));
    activate(page()->new_batch, SDLK_RETURN);
}
static void make_wrong(void) {
    lab_str(app->form.fields[1], "value", "0");
    lab_focus(app->form.fields[0]);
    type_text("نهاية \"week\"");
}
static int is_wrong(void) { return strstr(texts(app->form.dialog), "|The number of jobs ") != NULL; }
static void make_right(void) {
    const char *const args[] = {"batch", "create", "x", "--jobs", "0", NULL};
    const char *all[16] = {cli_program, "--profile", "gpu", "--project", "music"};
    int code = 0;
    char *said;
    memcpy(all + 5, args, sizeof args);
    said = run_program(all, NULL, &code); /* (the program refuses that number, too) */
    CHECK(code != 0);
    SDL_free(said);
    lab_focus(app->form.fields[1]);
    press_with(SDLK_A, SDL_KMOD_CTRL);
    type_text("3");
    press(SDLK_RETURN);
}
static void at_made(void) {
    CHECK(has(page()->changer.outcome, "|b4 is created: "));
    CHECK(is_current(batch_list(), "b4") && has(row_in(batch_list(), "b4"), "|none yet, 3 to come"));
    check_batches();
    CHECK(cli_says("نهاية \"week\""));
    forget_outcome();
    train("music", "xor", "songs.csv", "2", NULL, "b4"); /* j6 */
    open_menu(batches(), "b1");
}
static void cancel_monthly(void) {
    CHECK(same_text(menu_texts(), "|Cancel…"));
    pick("Cancel…");
}
static void agree_cancel(void) {
    CHECK(question_has("|Cancel the jobs of the batch b1?|") && question_has("b1  (monthly, 2 jobs, running)"));
    answer(1);
}
static void at_cancelled(void) {
    const char *const wait[] = {cli_program, "--profile", "gpu", "--project", "music", "jobs", "wait", "j1", "j3",
                                NULL};
    int code;
    CHECK(has(page()->changer.outcome, "|b1 is cancelled"));
    cli_in_music("jobs", "show", "j2", NULL);
    CHECK(cli_says("  j2      train      cancelled"));
    forget_outcome();
    SDL_free(run_program(wait, NULL, &code)); /* (it fails, as they are cancelled) */
    lab_backend_refresh(app->backend);
}
static const lab_batch *batch(const char *id) {
    size_t i;
    for (i = 0; app->status->jobs && i < app->status->jobs->batch_count; i++)
        if (!strcmp(app->status->jobs->batches[i].id, id)) return &app->status->jobs->batches[i];
    return NULL;
}
static int has_ended(const char *id) { return is_batch_list() && batch(id) && batch(id)->finished == batch(id)->jobs; }
static int are_ended(void) { return has_ended("b1") && has_ended("b2"); }
static void delete_two(void) {
    static const char *const names[] = {"b1", "b2", NULL};
    check_batches();
    select_these(batch_list(), names);
}
static void press_delete(void) {
    CHECK(same_text(bulk_texts(batches()), "|Delete…"));
    activate(bulk_button(batches(), LAB_CHANGE_DELETE_BATCH), SDLK_RETURN);
}
static void agree_delete(void) {
    CHECK(question_has("|Delete 2 batches?|"));
    answer(1);
}
static void at_deleted(void) {
    CHECK(has(page()->changer.outcome, "|2 batches are deleted"));
    CHECK(same_text(rows_in(batch_list()), " b4 b3"));
    check_batches();
    CHECK(same_text(listed(NULL, NULL, NULL, NULL), " j6 j4"));
    activate(part_in(batch_list(), "b4", 0), SDLK_RETURN);
}
static void at_its_jobs(void) { /* as `batch show` */
    CHECK(same_text(rows_in(list()), listed("--queue-batch", "b4", NULL, NULL)));
    CHECK(says(page()->batches.dropdown, "value", "b4  نهاية \"week\""));
    close_window();
}

/* ---------------------------------------------------- steps: other rights */

static int refuses(const char *what, const char *id) {
    const char *const all[] = {cli_program, "--profile", "gpu", "--project", "music", "batch", what, id, NULL};
    int code = 0;
    SDL_free(run_program(all, NULL, &code));
    return code != 0;
}
/* a reader sees all, and may cancel what is their own in a batch */
static void at_reader(void) {
    CHECK(!in_window(page()->new_batch) && !in_window(page()->prune) && refuses("create", "x"));
    check_batches();
    CHECK(!part_in(batch_list(), "b1", LAB_TABLE_MENU) && !part_in(batch_list(), "b3", LAB_TABLE_CHECKBOX));
    open_menu(batches(), "b2");
}
static void cancel_own(void) {
    CHECK(same_text(menu_texts(), "|Cancel…"));
    pick("Cancel…");
}
static void at_own_cancelled(void) {
    CHECK(has(page()->changer.outcome, "|b2 is cancelled"));
    cli_in_music("jobs", "show", "j6", NULL);
    CHECK(cli_says("  j6      predict    cancelled"));
    cli_in_music("jobs", "show", "j3", NULL);
    CHECK(cli_says("  j3      train      queued")); /* it is sam's */
    CHECK(!part_in(batch_list(), "b2", LAB_TABLE_MENU) && refuses("delete", "b2"));
    work_in_music("token = " TOKEN);
    cli_in_music("jobs", "cancel", "j1", NULL);
    close_window();
}
/* a trainer makes batches, and leaves those of others alone */
static void at_trainer(void) {
    CHECK(in_window(page()->new_batch) && !part_in(batch_list(), "b1", LAB_TABLE_MENU));
    CHECK(!part_in(batch_list(), "b3", LAB_TABLE_MENU) && refuses("delete", "b3"));
    activate(page()->new_batch, SDLK_RETURN);
}
/* B1: a label past the 128 bytes and jobs past the 100,000 that Lab took itself (round 5c): the server says what it does
 * not take, as it wrote it (2.3: no room for so many in the queue; before: the label, or the command layer's word that
 * it has not the capability) */
#define LABEL_40 "a label of forty bytes, past Lab's own.."
#define LONG_LABEL LABEL_40 LABEL_40 LABEL_40 LABEL_40 LABEL_40
static void make_too_many(void) {
    CHECK(strlen(LONG_LABEL) == 200);
    lab_str(app->form.fields[0], "value", LONG_LABEL);
    lab_str(app->form.fields[1], "value", "10000");
    lab_focus(app->form.fields[1]);
    press(SDLK_END);
    type_text("1"); /* 100001 */
    press(SDLK_RETURN);
}
static int is_refused_by_server(void) {
    return is_form() && !app->form.is_waiting && strstr(texts(app->form.dialog), "|The number of jobs ") == NULL &&
           strlen(texts(app->form.note)) > 1;
}
static void make_own(void) {
    const char *note = texts(app->form.note);
    const char *const args[] = {"batch", "create", LONG_LABEL, "--jobs", "100001", NULL};
    const char *all[16] = {cli_program, "--profile", "gpu", "--project", "music"};
    int code = 0;
    char *said;
    memcpy(all + 5, args, sizeof args);
    said = run_program(all, NULL, &code); /* the program is refused the same, in the same words */
    CHECK(code != 0 && said);
    CHECK(strstr(note, server_has(&gpu, "no-fixed-limits") ? "a batch of 100001 jobs does not fit" : "128") ||
          strstr(note, "no-fixed-limits"));
    if (said && strchr(note + 1, '|') == NULL) { /* (the words after the program's naming of the server) */
        const char *words = strstr(said, ": a ") ? strstr(said, ": a ") + 2 : said;
        CHECK(!strncmp(note + 1, words, strcspn(words, "\n")) || strstr(note, "no-fixed-limits"));
        if (strncmp(note + 1, words, strcspn(words, "\n"))) fprintf(stderr, "  Lab: %s\n  the program: %s", note, said);
    }
    SDL_free(said);
    lab_str(app->form.fields[0], "value", server_has(&gpu, "no-fixed-limits") ? LONG_LABEL : ""); /* (2.3: whole) */
    lab_str(app->form.fields[1], "value", ""); /* (none said) */
    lab_form_check(&app->form);
    lab_focus(app->form.fields[0]);
    press(SDLK_RETURN);
}
static void at_own(void) {
    CHECK(has(page()->changer.outcome, "|b4 is created: "));
    check_batches();
    if (server_has(&gpu, "no-fixed-limits")) { /* (whole, in the list and as the program lists it) */
        const char *listed = cli_in_music("batch", "list", NULL, NULL);
        CHECK(has(row_in(batch_list(), "b4"), "|" LONG_LABEL "|") && listed && strstr(listed, LONG_LABEL));
        if (!listed || !strstr(listed, LONG_LABEL)) fprintf(stderr, "  the program lists: %s\n", listed ? listed : "");
    }
    forget_outcome();
    open_menu(batches(), "b4");
}
static void delete_own(void) {
    CHECK(same_text(menu_texts(), "|Delete…"));
    pick("Delete…");
}
static void at_own_deleted(void) {
    CHECK(has(page()->changer.outcome, "|b4 is deleted") && same_text(rows_in(batch_list()), " b3 b2 b1"));
    work_in_music("token = " TOKEN);
    cli_in_music("jobs", "cancel", "j1", NULL);
    close_window();
}

/* ---------------------------------------------------------- steps: epochs */

static void open_job(const char *id) { activate(part_in(list(), id, 0), SDLK_RETURN); }
static void open_j1(void) { open_job("j1"); }
static int is_open(const char *id) {
    const lab_job_details *d = app->status->job;
    return is_laid_out(one()->known) && !strcmp(one()->id, id) && d && !strcmp(d->job.id, id);
}
static int is_j1(void) { return is_open("j1") && in_window(one()->epochs.panel); }

static int is_number(const json *epoch, const char *key, double is) {
    const json *x = json_get(epoch, key);
    if (!x || x->kind == 'n') return isnan(is);
    return fabs(atof(json_text(x)) - is) <= 1e-9 + 1e-6 * fabs(is);
}
/* the same epochs, and of each the same numbers, as `jobs show --json` */
static void check_epochs(const char *id) {
    const lab_job_details *d = app->status->job;
    const char *text = cli_in_music("--json", "jobs", "show", id);
    json *all = json_read(strchr(text, '{') ? strchr(text, '{') : "");
    const json *epochs = json_get(json_get(json_at(json_get(all, "steps"), 0), "job"), "history");
    size_t i;
    CHECK(epochs && epochs->count == d->epoch_count);
    for (i = 0; epochs && i < d->epoch_count; i++) {
        const json *x = json_at(epochs, i);
        const lab_epoch *e = &d->epochs[i];
        CHECK(is_number(x, "epoch", (double)e->epoch) && e->epoch == (long long)i + 1);
        CHECK(is_number(x, "loss", e->loss) && is_number(x, "val_loss", e->val));
        CHECK(is_number(x, "accuracy", e->accuracy) && is_number(x, "val_accuracy", e->val_accuracy));
        CHECK(is_number(x, "learning_rate", e->rate) && is_number(x, "elapsed_s", e->elapsed_s));
        CHECK(json_get(x, "improved") && e->is_better == (json_get(x, "improved")->kind == 't'));
    }
    json_free(all);
}
static void at_epochs(void) {
    const lab_job_details *d = app->status->job;
    const lab_epoch *last = &d->epochs[d->epoch_count - 1];
    char loss[40], val[40], want[100];
    CHECK(d->epoch_count == 30 && !isnan(last->val));
    check_epochs("j1");
    lab_format_loss(last->loss, loss, sizeof loss);
    lab_format_loss(last->val, val, sizeof val);
    snprintf(want, sizeof want, "|30|%s|%s|", loss, val);
    CHECK(row_count(&one()->epoch_rows) == 30 && has(row_in(&one()->epoch_rows, "30"), want));
    CHECK(in_window(one()->chart) || is_laid_out(one()->chart));
    CHECK(says(one()->chart, "legend", "top")); /* (above the plot, where it covers nothing) */
    activate(one()->back, SDLK_RETURN);
}
static void open_j2(void) { open_job("j2"); }
/* While it works, its epochs come. */
static size_t seen;
static int has_some(void) {
    if (!is_open("j2") || app->status->job->epoch_count < 2) return 0;
    seen = app->status->job->epoch_count;
    return 1;
}
static void look(void) { CHECK(!in_window(one()->epochs.panel) || seen > 0); }
static int has_more(void) { return is_open("j2") && app->status->job->epoch_count > seen; }
static int is_over(void) { return is_open("j2") && !strcmp(app->status->job->job.state, "succeeded"); }
static void at_over(void) {
    CHECK(app->status->job->epoch_count == 12);
    check_epochs("j2");
    CHECK(row_count(&one()->epoch_rows) == 12 && is_hidden_cell(title_of(&one()->epoch_rows, 2))); /* no validation */
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"filters", with_batches, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {are_four, at_music}, {are_two, at_small}, {is_one, at_both}, {are_two, at_monthly},
      {are_four, choose_all}, {are_five, at_all}, {are_three, at_all_small}, {is_menu, cancel_far}, {is_asked, agree},
      {is_done, at_far_cancelled}, {is_form, prune_far}, {is_counted, at_far_count}, {are_two_left, at_far_pruned},
      {is_home, go_to_page}, {are_four, at_music_again}}},
    {"batches", with_batches, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {are_four, show_batches}, {is_batch_list, at_batches}, {is_form, make_wrong},
      {is_wrong, make_right}, {is_done, at_made}, {is_menu, cancel_monthly}, {is_asked, agree_cancel},
      {is_done, at_cancelled}, {are_ended, delete_two}, {are_selected, press_delete}, {is_asked, agree_delete},
      {is_done, at_deleted}, {is_one, at_its_jobs}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {are_five, show_batches}, {is_batch_list, at_reader}, {is_menu, cancel_own},
      {is_asked, agree}, {is_done, at_own_cancelled}}},
    {"trainer", with_trainer, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {are_four, show_batches}, {is_batch_list, at_trainer}, {is_form, make_too_many},
      {is_refused_by_server, make_own},
      {is_done, at_own}, {is_menu, delete_own}, {is_asked, agree}, {is_done, at_own_deleted}}},
    {"epochs", with_epochs, LONG_MS, JOB_MS,
     {{connected, go_to_page}, {are_two, open_j1}, {is_j1, at_epochs}, {are_two, open_j2}, {has_some, look},
      {has_more, look}, {is_over, at_over}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
