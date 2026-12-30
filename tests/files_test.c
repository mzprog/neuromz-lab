/* files_test.c — the dialogs for files of this computer: what Lab uploads, imports and converts is what the neuromz
 * program makes of the same files. One scenario of those at the end, as connect_test.
 *
 *   files_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "made.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define ANN_TOKEN "ann-" TOKEN
#define PIECE_MS 80

static lab_models_page *page(void) { return &app->models; }
static lab_project_view *one(void) { return &app->projects.one; }
static lab_form *form(void) { return &app->form; }
static lab_table *datasets(void) { return &one()->items[LAB_ITEMS_DATASETS].table; }

/* ----------------------------------------------------------- the server */

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}
static void with_music(void) {
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    work_in_music("token = " TOKEN);
}
static void with_tables(void) {
    with_music();
    write_table("day1.csv", 40, 0);
    write_table("day2.csv", 30, 1);
    write_table("day3.csv", 20, 2);
    write_table("bad1.csv", 10, 3);
    write_table("bad2.csv", 10, 4);
    write_images();
}
static void with_reader(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_music();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
}
/* a model file of this computer, which the program makes */
static void make_file(const char *name, const char *seed) {
    char path[1024];
    const char *args[] = {cli_program, "--profile", "local", "-o", path, "new", "2", "3", "1", "--seed", seed, NULL};
    in_dir(path, sizeof path, name);
    cli_run(args);
}
static void with_files(void) {
    char folder[1024];
    with_music();
    in_dir(folder, sizeof folder, "other");
    CHECK(SDL_CreateDirectory(folder));
    make_file("xor.nmz", "1");
    make_file("other/xor.nmz", "2");
}
static void with_checkpoint(void) {
    with_music();
    write_checkpoint();
}
static void with_local_checkpoint(void) {
    with_local();
    write_checkpoint();
}
static void with_large(void) {
    with_music();
    write_large_table("large.csv");
    work_in_music("token = " TOKEN "\ncompress = no");
    upload_ms = PIECE_MS;
    go_by_relay();
}

/* ----------------------------------------------------------- the dialogs */

static int is_form(void) { return form()->dialog && nodis_node_rect(form()->send).w > 0; }
static int can_send(void) { return !(nodis_node_state(form()->send) & NODIS_STATE_DISABLED); }
static void fill(size_t i, const char *text) {
    CHECK(is_wide_enough(form()->fields[i]));
    lab_str(form()->fields[i], "value", "");
    lab_focus(form()->fields[i]);
    type_text(text);
}
static char typed[8][1024]; /* (what is typed must stay) */
static const char *path_of(size_t k, const char *name) {
    in_dir(typed[k], sizeof typed[k], name);
    return typed[k];
}
static int is_error(void) { return form()->dialog && !form()->is_waiting && texts(form()->note)[0] && !can_send(); }
static int is_failed(void) {
    return form()->dialog && !form()->is_waiting && !strncmp(texts(form()->note), "|", 1);
}
static int says_error(const char *text) {
    const char *said = texts(form()->note);
    if (strstr(said, text)) return 1;
    printf("  it says \"%s\", expected \"%s\"\n", said, text);
    return 0;
}

/* ------------------------------------------------------ steps: datasets */

static void open_music(void) {
    lab_app_open_project(app, "music");
    lab_check(nodis_node_set_int(one()->tabs, "selected", LAB_ITEMS_DATASETS));
}
static int are_datasets(void) { return is_laid_out(datasets()->view); }
static void press_upload(void) {
    CHECK(in_window(one()->upload));
    click(one()->upload);
}
static void add_file(const char *path) {
    lab_sourcelist_add(&form()->sources, path);
    form()->sources.changed(form()->sources.user);
}
static void add_wrong(void) {
    CHECK(!can_send() && has(form()->dialog, "|No files yet"));
    click(form()->sources.add_name);
    type_text(path_of(0, "day9.csv"));
}
static int is_wrong_file(void) {
    return form()->sources.count == 1 && strstr(texts(form()->sources.view), "|There is no such file") != NULL;
}
static void add_right(void) {
    CHECK(!can_send());
    lab_sourcelist_clear(&form()->sources);
    add_file(path_of(0, "day1.csv"));
    add_file(path_of(1, "day[2-3].csv"));
    CHECK(can_send() && !has(form()->sources.view, "|There is no such file"));
    click(form()->send);
}
static int is_uploaded(void) { return outcome_is("day1.csv is the dataset day1-csv-") && row_count(datasets()) == 3; }
static void at_uploaded(void) {
    static const char *const files[] = {"day1.csv", "day2.csv", "day3.csv"};
    char all[1000];
    size_t i;
    snprintf(all, sizeof all, "%s", texts(one()->changer.outcome));
    for (i = 0; i < COUNT(files); i++) { /* the program finds each there, by the same name */
        const char *said = cli_in_music("--verbose", "datasets", "upload", path_of(2, files[i])), *name;
        char want[200] = "";
        CHECK(!strstr(said, "uploaded"));
        name = strstr(said, "Dataset ");
        CHECK(name != NULL);
        if (name) SDL_strlcpy(want, name + 8, strcspn(name + 8, ":") + 1);
        CHECK(*want && strstr(all, want) && row_in(datasets(), want));
    }
    click(one()->upload);
}
/* The program is refused with the same words. */
static void add_broken(void) { /* (what is there already would be found, whatever the format) */
    add_file(path_of(0, "bad1.csv"));
    add_file(path_of(1, "bad2.csv"));
}
static int are_files(void) { return form()->sources.count == 2 && is_laid_out(form()->sources.all[1]->view); }
static void choose_nmzd(void) { choose_in(form()->fields[0], "nmzd"); }
static int is_nmzd(void) { return says(form()->fields[0], "value", "nmzd"); }
static void send_broken(void) { click(form()->send); }
static void at_broken(void) {
    char command[3000];
    int code = 0;
    const char *said, *why;
    CHECK(says_error("|0 of 2 files are uploaded\nbad1.csv: ") && can_send());
    snprintf(command, sizeof command, "neuromz --profile gpu --project music datasets upload '%s' --format nmzd 2>&1",
             path_of(0, "bad1.csv"));
    said = in_shell(command, &code);
    why = strstr(texts(form()->note), "bad1.csv: ");
    CHECK(code && why);
    if (why) {
        char want[600];
        SDL_strlcpy(want, why + 10, sizeof want);
        want[strcspn(want, "\n")] = '\0';
        CHECK(strstr(said, want));
    }
    press(SDLK_ESCAPE);
}
static int is_closed(void) { return !form()->dialog; }
static void upload_images(void) {
    CHECK(row_count(datasets()) == 3);
    click(one()->upload);
}
static void add_images(void) {
    add_file(path_of(0, "images.csv"));
    click(form()->fields[1]);
}
static int is_checked(void) { return lab_form_is_checked(form(), 1); }
static int are_images(void) {
    return outcome_is("images.csv is the dataset images-csv-") && row_count(datasets()) == 4;
}
/* A model that reads images has the program send the images, too: they are there, and so is the dataset. */
static void at_images(void) {
    static const char *const model[] = {"new", "join( image 1x4x4 8:patch:k=2 + text 8 8:embed )", "8:gru", "96:out",
                                        "--name", "sees", NULL};
    const char *upload[] = {cli_program, "--profile", "gpu",    "--project", "music", "--verbose", "-m",
                            "sees",      "datasets",  "upload", typed[3],    NULL};
    const char *said;
    run_in_music(model);
    path_of(3, "images.csv");
    said = cli_run(upload);
    CHECK(strstr(said, "(0 image(s) of ") && !strstr(said, "uploaded"));
    close_window();
}

/* ------------------------------------------------------- steps: a model */

static int is_row(const char *name) { return lab_table_row(&page()->items.table, name) != NULL; }

static int is_list(void) { return is_laid_out(page()->known) && are_rows_shown(&page()->items.table); }
static void go_to_models(void) { lab_app_show(app, LAB_PAGE_MODELS); }
static void press_model(void) {
    CHECK(in_window(page()->upload) && in_window(page()->import) && !in_window(page()->open));
    click(page()->upload);
}
static void type_model(void) {
    CHECK(!can_send());
    fill(0, path_of(0, "xor.nmz"));
}
static int is_hint(const char *text) { return form()->dialog && can_send() && has(form()->note, text); }
static int is_xor_named(void) { return is_hint("|It becomes the model xor"); }
static void send_form(void) { click(form()->send); }
static int said(const char *text) { return outcome_of(&page()->changer, text); }
static int is_model_there(void) { return said("xor.nmz is uploaded as the model xor") && is_row( "xor"); }
static void at_model_there(void) {
    save_model("xor", "back.nmz");
    CHECK(same_files("xor.nmz", "back.nmz"));
    cli_in_music("--verbose", "load", path_of(1, "xor.nmz"), NULL);
    CHECK(cli_says("Using model xor") && cli_says("not uploaded again"));
}
static int is_loaded(void) { return !strcmp(app->status->loaded, "xor"); }
static void upload_again(void) { click(page()->upload); }
static int is_same(void) { return said("xor.nmz is on the server already, as the model xor"); }
static void type_other(void) { fill(0, path_of(2, "other/xor.nmz")); }
static int is_refused(void) { return !form()->is_waiting && has(form()->note, "|There is a model xor already"); }
static void replace(void) { click(form()->fields[1]); }
static int is_replacing(void) { return lab_form_is_checked(form(), 1) && can_send(); }
static void at_replaced(void) {
    save_model("xor", "back.nmz");
    CHECK(same_files("other/xor.nmz", "back.nmz"));
    close_window();
}

/* ----------------------------------------------------- steps: an import */

static void press_import(void) { click(page()->import); }
static void type_checkpoint(void) { fill(0, path_of(0, "tiny-gpt2")); }
static int is_gpt_named(void) { return is_hint("|It becomes the model tiny-gpt2"); }
static int is_imported(void) { return said("Imported ") && is_row( "tiny-gpt2"); }
static void at_imported(void) {
    const char *const again[] = {"import", path_of(1, "tiny-gpt2"), "--name", "cli-gpt2", NULL};
    char shown[2000], want[300], cli_want[300];
    snprintf(shown, sizeof shown, "%s", texts(page()->changer.outcome));
    run_in_music(again);
    /* (A3: the server's address, as the program says it: round 5c left out " on server HOST:PORT") */
    snprintf(want, sizeof want, "tiny-gpt2 as tiny-gpt2 on server " HOST ":%d: 3072 parameters, context 16 tokens",
             gpu.port);
    snprintf(cli_want, sizeof cli_want, " as cli-gpt2 on server " HOST ":%d: 3072 parameters, context 16 tokens",
             gpu.port);
    CHECK(strstr(shown, want) && cli_says(cli_want));
    if (!strstr(shown, want)) fprintf(stderr, "  Lab shows: %s\n  expected: %s\n", shown, want);
    CHECK(same_models("tiny-gpt2", "cli-gpt2"));
    click(page()->import);
}
static int is_name_taken(void) {
    return !form()->is_waiting && has(form()->note, "|There is a model tiny-gpt2 already");
}
static void type_name(void) { fill(1, "second"); }
static int is_second_typed(void) { return !strcmp(lab_form_value(form(), 1), "second") && can_send(); }
static int is_second(void) { return said("Imported ") && is_row( "second"); }
static void at_second(void) {
    CHECK(same_models("second", "cli-gpt2"));
    click(page()->import);
}
static void type_no_model(void) {
    write_file("notes.gguf", "no model");
    fill(0, path_of(0, "notes.gguf"));
}
static int is_notes_named(void) { return is_hint("|It becomes the model notes"); }
static int is_not_imported(void) { return is_failed() && can_send() && !has(form()->note, "|It becomes"); }
static void at_not_imported(void) {
    char command[1500];
    int code = 0;
    const char *said_by;
    snprintf(command, sizeof command, "neuromz --profile gpu --project music import '%s' 2>&1",
             path_of(1, "notes.gguf"));
    said_by = in_shell(command, &code);
    CHECK(code && strstr(said_by, texts(form()->note) + 1) && !lab_table_row(&page()->items.table, "notes"));
    close_window();
}

/* ---------------------------------------------------- steps: on this computer */

static int is_local(void) { return connected() && app->status->local && is_laid_out(page()->message.view); }
static void at_local(void) {
    CHECK(in_window(page()->open) && in_window(page()->import) && !in_window(page()->upload));
    click(page()->import);
}
static void type_here(void) { fill(0, path_of(0, "tiny-gpt2")); }
static int is_target(void) { return is_hint("|It is written to ") && has(form()->note, "tiny-gpt2.nmz"); }
static int is_open_here(void) { return !strcmp(page()->one.name, "tiny-gpt2") && is_laid_out(page()->one.known); }
static void at_open_here(void) {
    const char *const args[] = {cli_program, "--profile", "local", "-o", typed[2], "import", typed[1], NULL};
    path_of(1, "tiny-gpt2");
    path_of(2, "cli.nmz");
    cli_run(args);
    CHECK(same_files("tiny-gpt2.nmz", "cli.nmz"));
    CHECK(has(page()->one.lines, "embed 8"));
    lab_app_show_top(app, LAB_PAGE_MODELS);
}
static void import_again(void) { click(page()->import); }
static int is_in_the_way(void) { return is_error() && has(form()->note, "tiny-gpt2.nmz is there already"); }
#ifndef _WIN32
static char chosen[1024];
/* in the place of SDL's: no dialog opens */
void SDL_ShowFileDialogWithProperties(SDL_FileDialogType type, SDL_DialogFileCallback fn, void *user,
                                      SDL_PropertiesID props) {
    const char *const list[] = {chosen, NULL};
    (void)type, (void)props;
    fn(user, list, -1);
}
#endif
static void close_form(void) { press(SDLK_ESCAPE); }
static void open_file(void) {
#ifndef _WIN32
    in_dir(chosen, sizeof chosen, "cli.nmz");
    click(page()->open);
#else
    char folder[1024];
    in_dir(folder, sizeof folder, ".");
    lab_app_open_file(app, folder, "cli");
#endif
}
static int is_cli_open(void) { return !strcmp(page()->one.name, "cli") && is_laid_out(page()->one.known); }

/* ----------------------------------------------------------- steps: a CSV */

static void go_to_train(void) { lab_app_show(app, LAB_PAGE_TRAIN); }
static int is_train(void) { return is_laid_out(app->train.pack); }
static void press_pack(void) { click(app->train.pack); }
static void type_csv(void) { fill(0, path_of(0, "prices.csv")); }
static int is_nmzd_target(void) { return is_hint("|It is written to ") && has(form()->note, "prices.nmzd"); }
static void type_wide(void) { fill(4, "auto"); }
static int is_wide_typed(void) { return !strcmp(lab_form_value(form(), 4), "auto"); }
static int is_packed(void) { return !form()->dialog && app->train.data.count == 1; }
static void at_packed(void) {
    const char *const args[] = {cli_program, "--profile", "local", "pack", typed[1], "--out", typed[2],
                                "--f64-columns", "auto", NULL};
    const char *name = "";
    path_of(1, "prices.csv");
    path_of(2, "cli.nmzd");
    cli_run(args);
    CHECK(same_files("prices.nmzd", "cli.nmzd"));
    nodis_node_get_string(app->train.data.all[0]->input, "value", &name);
    CHECK(!strcmp(name, path_of(3, "prices.nmzd")));
    close_window();
}
static void with_prices(void) {
    with_local();
    write_file("prices.csv", "day,open,close\n1,2650.123,2651.5\n2,2652.25,2649.875\n3,2650,2650.001\n");
}

/* ------------------------------------------------------- steps: a slow one */

static double seen; /* the furthest that the bar was */
static int has_moved(void) {
    double value = 0;
    if (!form()->is_waiting || !nodis_node_parent(form()->bar)) return 0;
    nodis_node_get_number(form()->bar, "value", &value);
    if (value > seen) seen = value;
    return seen > 0.1 && has(form()->note, "|Sending large.csv: ") && has(form()->note, "time left");
}
static void add_large(void) {
    add_file(path_of(0, "large.csv"));
    click(form()->send);
}
static void cancel_large(void) {
    CHECK(says(form()->send, "text", "Uploading…") && !can_send());
    click(form()->cancel);
}
static void at_cancelled(void) {
    CHECK(!row_count(datasets()) && !texts(one()->changer.outcome)[0]);
    upload_ms = 0;
    click(one()->upload);
}
static int is_large_there(void) {
    return outcome_is("large.csv is the dataset large-csv-") && row_count(datasets()) == 1;
}
static void at_large(void) {
    const char *upload = cli_in_music("--verbose", "datasets", "upload", path_of(1, "large.csv"));
    CHECK(!strstr(upload, "uploaded"));
    close_window();
}

/* ----------------------------------------------------- steps: who only reads */

static void at_reader(void) {
    CHECK(!in_window(page()->upload) && !in_window(page()->import) && !in_window(page()->new_model));
    open_music();
}
static void at_reader_datasets(void) {
    CHECK(!in_window(one()->upload));
    close_window();
}

static const scenario scenarios[] = {
    {"datasets", with_tables, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_datasets, press_upload}, {is_form, add_wrong}, {is_wrong_file, add_right},
      {is_uploaded, at_uploaded}, {is_form, add_broken}, {are_files, choose_nmzd}, {is_nmzd, send_broken},
      {is_failed, at_broken}, {is_closed, upload_images}, {is_form, add_images}, {is_checked, send_form}, {are_images,
      at_images}}},
    {"model", with_files, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_list, press_model}, {is_form, type_model}, {is_xor_named, send_form},
      {is_model_there, at_model_there}, {is_loaded, upload_again}, {is_form, type_model}, {is_xor_named, send_form},
      {is_same, upload_again}, {is_form, type_other}, {is_xor_named, send_form}, {is_refused, replace},
      {is_replacing, send_form}, {is_model_there, at_replaced}}},
    {"import", with_checkpoint, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_list, press_import}, {is_form, type_checkpoint}, {is_gpt_named, send_form},
      {is_imported, at_imported}, {is_form, type_checkpoint}, {is_gpt_named, send_form}, {is_name_taken, type_name},
      {is_second_typed, send_form}, {is_second, at_second}, {is_form, type_no_model}, {is_notes_named, send_form},
      {is_not_imported, at_not_imported}}},
    {"here", with_local_checkpoint, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_local, at_local}, {is_form, type_here}, {is_target, send_form},
      {is_open_here, at_open_here}, {is_local, import_again}, {is_form, type_here}, {is_in_the_way, close_form},
      {is_closed, open_file}, {is_cli_open, close_window}}},
    {"pack", with_prices, LONG_MS, LONG_MS,
     {{connected, go_to_train}, {is_train, press_pack}, {is_form, type_csv}, {is_nmzd_target, type_wide},
      {is_wide_typed, send_form}, {is_packed, at_packed}}},
    {"slow", with_large, LONG_MS, LONG_MS,
     {{connected, open_music}, {are_datasets, press_upload}, {is_form, add_large}, {has_moved, cancel_large},
      {is_closed, at_cancelled}, {is_form, add_large}, {is_large_there, at_large}}},
    {"reader", with_reader, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_list, at_reader}, {are_datasets, at_reader_datasets}}},
};

int main(int argc, char **argv) { return run_scenario(argc, argv, scenarios, COUNT(scenarios)); }
