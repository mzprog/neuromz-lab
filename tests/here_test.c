/* here_test.c — what Lab does with files of this computer: the presets of the New model page and the changes to a
 * model's file. After each the files are the same, to the last byte, as those that the neuromz program leaves with the
 * same command. One scenario of those at the end, as connect_test.
 *
 *   here_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 60000

static lab_newmodel *maker(void) { return &app->new_model; }
static lab_model_view *one(void) { return &app->models.one; }
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.send).w > 0; }
static int is_form_gone(void) { return !app->form.dialog; }
static int can_send(void) { return !(nodis_node_state(app->form.send) & NODIS_STATE_DISABLED); }
static void fill(size_t i, const char *text) { write_in(app->form.fields[i], text); }
static void press_send(void) { activate(app->form.send, SDLK_RETURN); }

static void run_well(const char *const *args) {
    int code = -1;
    char *text = run_program(args, "", &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  the program says: %s\n", text ? text : "");
    SDL_free(text);
}

/* ----------------------------------------------------------- the presets */

/* what the program does with its presets in another folder, `theirs`, beside a configuration of its own */
static const char *cli_theirs(const char *a, const char *b, const char *c, const char *d) {
    static char *said;
    char other[1024];
    const char *const args[] = {cli_program, "preset", a, b, c, d, NULL};
    int code = -1;
    in_dir(other, sizeof other, "theirs/client.conf");
    set_variable("NEUROMZ_CLIENT_CONFIG", other);
    SDL_free(said);
    said = run_program(args, "", &code);
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    CHECK(code == 0 && said);
    return said ? said : "";
}

/* both folders have the same files, also the one that says what was written */
static void check_folders(void) {
    char ours[1024], theirs[1024], a[100], b[100];
    char **files, **others;
    int i, count = 0, other = 0;
    in_dir(ours, sizeof ours, "presets");
    in_dir(theirs, sizeof theirs, "theirs/presets");
    files = SDL_GlobDirectory(ours, NULL, 0, &count);
    others = SDL_GlobDirectory(theirs, NULL, 0, &other);
    CHECK(files && others && count == other && count > 1);
    for (i = 0; i < count; i++) {
        snprintf(a, sizeof a, "presets/%s", files[i]);
        snprintf(b, sizeof b, "theirs/presets/%s", files[i]);
        CHECK(same_files(a, b));
    }
    SDL_free(files);
    SDL_free(others);
}

static void write_both(const char *name, const char *text) {
    char path[1024], file[100];
    snprintf(file, sizeof file, "presets/%s", name);
    in_dir(path, sizeof path, file);
    CHECK(write_private(path, text) == 0);
    snprintf(file, sizeof file, "theirs/presets/%s", name);
    in_dir(path, sizeof path, file);
    CHECK(write_private(path, text) == 0);
}

static void with_folders(void) {
    char path[1024];
    with_local();
    in_dir(path, sizeof path, "theirs");
    CHECK(SDL_CreateDirectory(path));
    in_dir(path, sizeof path, "models");
    CHECK(SDL_CreateDirectory(path));
}

static void show_maker(void) { lab_app_show(app, LAB_PAGE_NEW_MODEL); }
static int is_maker(void) { return is_laid_out(maker()->kind.view) && maker()->is_known && !maker()->timer; }
static int is_offered(const char *name) {
    size_t i;
    for (i = 0; i < maker()->preset_count && strcmp(maker()->all_presets[i].name, name); i++) {
    }
    return i < maker()->preset_count;
}
static void choose_preset(void) {
    CHECK(strstr(cli_theirs("list", NULL, NULL, NULL), "Presets (") != NULL);
    check_folders(); /* (Lab wrote its own, as the program did now) */
    CHECK(is_offered("mnist-mlp") && !in_window(maker()->delete_preset) && !in_window(maker()->about_preset));
    choose_in(maker()->preset.control, "mnist-mlp");
}
static int is_chosen(void) { return is_maker() && in_window(maker()->delete_preset); }
static void save_mine(void) {
    const char *said = cli_theirs("show", "mnist-mlp", NULL, NULL);
    char summary[300], *end;
    snprintf(summary, sizeof summary, "mnist-mlp: %s", texts(maker()->about_preset) + 1);
    end = summary + strlen(summary);
    CHECK(end > summary + 20 && !strncmp(said, summary, strlen(summary)));
    activate(maker()->save_preset, SDLK_RETURN);
}
static void type_wrong_name(void) {
    CHECK(says(app->form.fields[0], "value", "mnist-mlp") && has(app->form.note, "It replaces the preset"));
    fill(0, "no/name");
}
static int is_wrong_name(void) { return !can_send() && strstr(texts(app->form.note), "cannot have"); }
static void type_right_name(void) { fill(0, "mine"); }
static int is_right_name(void) { return can_send(); }
static int is_mine(void) { return is_form_gone() && is_maker() && is_offered("mine"); }
/* It has what the page shows after `new`, and the model of the preset that it began with. */
static void at_mine(void) {
    const char *args[80] = {cli_program, "preset", "save", "mine"};
    const char *make[] = {cli_program, "new", "--preset", "mine", "--seed", "1", "-o", NULL, NULL};
    char other[1024], a[1024], b[1024], *line = SDL_strdup(maker()->command.line), *rest = line, *arg;
    size_t n = 4;
    CHECK(has(maker()->about_preset, "|The preset mine is saved") && !strcmp(lab_entry_text(&maker()->preset), "mine"));
    CHECK(!strncmp(line, "new 784 128:relu 10:softmax ", 28));
    SDL_strtok_r(rest, " ", &rest);
    while (n < COUNT(args) - 1 && (arg = SDL_strtok_r(rest, " ", &rest)) != NULL) args[n++] = arg;
    in_dir(other, sizeof other, "theirs/client.conf");
    set_variable("NEUROMZ_CLIENT_CONFIG", other);
    run_well(args);
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    SDL_free(line);
    check_folders();
    in_dir(a, sizeof a, "models/mine.nmz");
    in_dir(b, sizeof b, "models/first.nmz");
    make[7] = a;
    run_well(make);
    make[3] = "mnist-mlp";
    make[7] = b;
    run_well(make);
    CHECK(same_files("models/mine.nmz", "models/first.nmz"));
    activate(maker()->delete_preset, SDLK_RETURN);
}
static int is_question(void) { return is_asked(); }
static void delete_mine(void) {
    CHECK(question_has("|Delete the preset mine?|Models that were made from it stay. This cannot be undone.|"));
    check_yes();
    answer(1);
}
static int is_mine_gone(void) { return !is_asked() && !is_offered("mine"); }
/* one is edited, one is deleted, one is of an older NeuroMZ */
static void change_files(void) {
    static const char *const older[] = {"char-gpt ", "mnist-cnn "};
    static const char old[] = "# an older one\n2\n1\n";
    char *marks, path[1024], hash[65];
    size_t i;
    CHECK(has(maker()->about_preset, "|The preset mine is deleted") && !in_window(maker()->delete_preset));
    CHECK(strstr(cli_theirs("delete", "mine", NULL, NULL), "Deleted preset mine") != NULL);
    check_folders();
    write_both("mnist-cnn.preset", "# my own\n28x28\n10:softmax\n");
    write_both("char-gpt.preset", old);
    in_dir(path, sizeof path, "presets/.shipped");
    marks = SDL_LoadFile(path, NULL);
    nmzp_sha256_hex(old, strlen(old), hash);
    for (i = 0; i < COUNT(older); i++) { /* (as if that was what NeuroMZ had written) */
        char *at = marks ? strstr(marks, older[i]) : NULL;
        CHECK(at != NULL);
        if (at) memcpy(at + strlen(older[i]), hash, 64);
    }
    if (!marks) return;
    write_both(".shipped", marks);
    SDL_free(marks);
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME; }
static void choose_edited(void) {
    CHECK(strstr(cli_theirs("list", NULL, NULL, NULL), "my own  (edited; the program ships another version)") != NULL);
    check_folders(); /* (the older one is brought up to date) */
    choose_in(maker()->preset.control, "mnist-cnn");
}
static void delete_edited(void) {
    CHECK(has(maker()->about_preset, "|my own · This is your edited copy: NeuroMZ comes with another version"));
    activate(maker()->delete_preset, SDLK_RETURN);
}
static void agree(void) {
    CHECK(question_has("|Delete the preset mnist-cnn?|It comes with NeuroMZ: \"Restore presets…\" writes it again."));
    answer(1);
}
static int is_edited_gone(void) { return !is_asked() && !is_offered("mnist-cnn"); }
static void leave_again(void) {
    cli_theirs("delete", "mnist-cnn", NULL, NULL);
    lab_app_show(app, LAB_PAGE_HOME);
}
static void restore_it(void) {
    cli_theirs("list", NULL, NULL, NULL);
    check_folders();
    CHECK(!is_offered("mnist-cnn")); /* (who deleted it does not get it back) */
    write_both("names-lstm.preset", "# changed\n2\n1\n");
    activate(maker()->restore_presets, SDLK_RETURN);
}
static void choose_one(void) { choose_in(app->form.fields[0], "mnist-cnn"); }
static int is_one_chosen(void) { return says(app->form.fields[0], "value", "mnist-cnn"); }
static int is_restored(void) { return is_form_gone() && is_offered("mnist-cnn"); }
static void restore_all(void) {
    CHECK(has(maker()->about_preset, "|The preset mnist-cnn is as it comes with NeuroMZ"));
    cli_theirs("restore", "mnist-cnn", NULL, NULL);
    check_folders();
    activate(maker()->restore_presets, SDLK_RETURN);
}
static int are_restored(void) { return is_form_gone() && strstr(texts(maker()->about_preset), "presets are as they"); }
static void at_all(void) {
    cli_theirs("restore", NULL, NULL, NULL);
    check_folders();
    close_window();
}

/* ------------------------------------------------- why a model is as it is */

/* Each line that Lab shows is one of the program's, in its order, and none of those is missing but the device, which is
 * about the program's own work. */
static void check_reasons(const char *said) {
    char *all = SDL_strdup(said), *line, *rest = all;
    const char *shown = "", *at;
    size_t count = 0;
    nodis_node_get_string(one()->reasons, "text", &shown);
    at = shown;
    while ((line = SDL_strtok_r(rest, "\n", &rest)) != NULL) {
        size_t n = strlen(line);
        if (!strncmp(line, "  device ", 9) || !strncmp(line, "=> server ", 10)) continue;
        if (!strncmp(line, "(", 1)) break; /* (where the program has it) */
        CHECK(!strncmp(at, line, n) && at[n] == '\n');
        if (strncmp(at, line, n)) fprintf(stderr, "  Lab: %.90s\n  the program: %s\n", at, line);
        if (strncmp(at, line, n)) break;
        at += n + 1;
        count++;
    }
    CHECK(!*at && count > 12);
    if (*at) fprintf(stderr, "  only Lab: %.200s (%d the same)\n", at, (int)count);
    SDL_free(all);
}
static void choose_small(void) { choose_in(maker()->preset.control, "small"); }
static int is_small(void) { return is_chosen() && !strncmp(maker()->command.line, "new 4 8:relu 3:softmax", 22); }
static void create_it(void) {
    if (app->status->local) {
        char path[1024];
        in_dir(path, sizeof path, "models");
        lab_entry_set(&maker()->folder, path, "");
    }
    write_in(maker()->name.control, "why");
}
static void with_small(void) {
    char path[1024];
    in_dir(path, sizeof path, "presets");
    CHECK(SDL_CreateDirectory(path));
    in_dir(path, sizeof path, "presets/small.preset");
    CHECK(write_private(path, "# a small one\n4\n8:relu\n3:softmax\n--lr\n0.01\n--seed\n7\n") == 0);
}
static void with_small_here(void) {
    with_folders();
    with_small();
}
static void with_small_there(void) {
    char state[1024];
    with_server();
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
    with_small();
}
static int may_create(void) {
    return is_maker() && !strcmp(lab_entry_text(&maker()->name), "why") && !maker()->is_creating &&
           !(nodis_node_state(maker()->create) & NODIS_STATE_DISABLED);
}
static void press_create(void) { activate(maker()->create, SDLK_RETURN); }
static int is_made(void) { return !strcmp(one()->name, "why") && in_window(one()->choices); }
static void open_reasons(void) { activate(one()->choices, SDLK_RETURN); }
static int are_reasons(void) { return in_window(one()->reasons) && nodis_node_rect(one()->reasons).h > 100; }
static void at_reasons(void) {
    if (app->status->local) check_reasons(cli("new", "--preset", "small", "--explain"));
    else {
        const char *const same[] = {cli_program, "--profile", "gpu", "--project", "music", "new", "--preset", "small",
                                    "--explain", "--name", "other", NULL};
        check_reasons(cli_run(same));
    }
    lab_app_open_model(app, "another");
    CHECK(!nodis_node_parent(one()->choices)); /* (it was about that one) */
    close_window();
}

/* --------------------------------------------------------- a model's file */

static char folder[1024];

static const char *in_models(const char *file) {
    static char paths[4][1200];
    static int i;
    i = (i + 1) % 4;
    snprintf(paths[i], sizeof paths[i], "%s/%s", folder, file);
    return paths[i];
}
/* The program does the same with its own file, theirs.nmz. */
static void cli_same(const char *a, const char *b, const char *c) {
    const char *const args[] = {cli_program, "-m", in_models("theirs.nmz"), "-o", in_models("theirs.nmz"), a, b, c,
                                NULL};
    run_well(args);
}
static int same_as_theirs(void) { return same_files("models/lab@1.nmz", "models/theirs.nmz"); }

/* A text model with Transformer blocks, which was trained: it has an optimizer's state. (Its name is no version's on
 * this computer.) */
static void make_file(void) {
    static const char text[] = "the rain in spain falls mainly in the plain, and the rest of it does not fall at all. ";
    const char *const file = in_models("lab@1.nmz"), *const rain = in_models("rain.txt");
    const char *const make[] = {cli_program, "new", "text", "8", "8:embed", "8:heads=2:ff=16", "96:out", "--vocab",
                                "ascii", "--seed", "3", "-o", file, NULL};
    const char *const train[] = {cli_program, "-m", file, "-o", file, "train", rain, "--epochs", "1", "--device", "cpu",
                                 NULL};
    const char *const copy[] = {cli_program, "models", "copy", file, in_models("theirs.nmz"), NULL};
    char whole[sizeof text * 20] = "";
    int i;
    for (i = 0; i < 20; i++) SDL_strlcat(whole, text, sizeof whole);
    CHECK(write_private(rain, whole) == 0);
    run_well(make);
    run_well(train);
    run_well(copy);
}
static void with_file(void) {
    with_folders();
    in_dir(folder, sizeof folder, "models");
    make_file();
}
static int said(const char *text) { return is_form_gone() && outcome_of(&one()->changer, text); }
static void open_file(void) { lab_app_open_file(app, folder, "lab@1"); }
static int is_file(void) { return is_laid_out(one()->known) && !strcmp(one()->name, "lab@1"); }
static void show_settings_tab(void) {
    CHECK(!strcmp(texts(one()->hero.buttons), "|Run|Train|Copy…|Grow…|Reinitialize…"));
    CHECK(!strcmp(texts(one()->way), "|Models|›|lab@1") && !in_window(one()->tab[LAB_MODEL_VERSIONS]));
    lab_focus(one()->tabs);
    press(SDLK_RIGHT);
}
static int are_settings(void) { return is_laid_out(one()->settings.view) && are_rows_shown(&one()->settings); }
static void edit(const char *name) { activate(part_in(&one()->settings, name, LAB_TABLE_MENU), SDLK_RETURN); }
static void edit_rate(void) { edit("lr"); }
static void type_much(void) {
    fill(0, "much");
    press(SDLK_RETURN);
}
static int is_refused(void) { return is_form() && !app->form.is_waiting && strstr(texts(app->form.note), "lr"); }
static void type_rate(void) {
    CHECK(same_as_theirs()); /* (it stayed as it was) */
    fill(0, "0.25");
    press(SDLK_RETURN);
}
static int is_rate(void) { return said("lr is changed") && has(row_in(&one()->settings, "lr"), "|lr|0.25|Edit"); }
static void edit_end(void) {
    cli_same("set", "lr", "0.25");
    CHECK(same_as_theirs());
    edit("end");
}
static void type_end(void) {
    fill(0, "\\nfin \xc3\xa9");
    press(SDLK_RETURN);
}
static int is_end(void) { return said("end is changed"); }
static void edit_length(void) {
    cli_same("set", "end", "\\nfin \xc3\xa9");
    CHECK(same_as_theirs());
    edit("length");
}
static void type_length(void) {
    fill(0, "none");
    press(SDLK_RETURN);
}
static int is_length(void) { return said("length is changed"); }
static void reinitialize(void) {
    cli_same("set", "length", "none");
    CHECK(same_as_theirs());
    activate(one()->actions[LAB_MODEL_REINIT], SDLK_RETURN);
}
static void type_seed(void) {
    CHECK(!strstr(texts(app->form.dialog), "saved versions"));
    fill(0, "5");
    press(SDLK_RETURN);
}
static int is_reinitialized(void) { return said("lab@1 has new random weights"); }
static void grow(void) {
    cli_same("reinit", "5", NULL);
    CHECK(same_as_theirs());
    activate(one()->actions[LAB_MODEL_GROW], SDLK_RETURN);
}
/* the dialog tells what the model becomes, as the program's `models grow` says it */
static char grow_hint[1200];
static int is_measured(void) { return is_form() && strstr(texts(app->form.note), "It becomes "); }
static void send_measured(void) {
    snprintf(grow_hint, sizeof grow_hint, "%s", texts(app->form.note));
    press_send();
}
static int is_grown(void) { return said("lab@1 has more blocks now"); }
static void grow_new(void) {
    const char *const same[] = {cli_program, "models", "grow", in_models("theirs.nmz"), "--add", "1", NULL};
    int code = -1;
    char *text = run_program(same, "", &code), want[200];
    const char *count = text ? strrchr(text, '(') : NULL;
    CHECK(code == 0 && count && strstr(count, " parameters)"));
    if (count) {
        snprintf(want, sizeof want, "It becomes %.*s parameters ·", (int)strcspn(count + 1, " "), count + 1);
        CHECK(strstr(grow_hint, want) != NULL);
        if (!strstr(grow_hint, want)) fprintf(stderr, "  the dialog said: %s\n  the program: %s\n", grow_hint, text);
    }
    SDL_free(text);
    CHECK(same_as_theirs());
    activate(one()->actions[LAB_MODEL_GROW], SDLK_RETURN);
}
static void type_taken(void) { fill(1, "theirs.nmz"); } /* (a path that starts in the model's folder) */
static int is_taken(void) { return !can_send() && strstr(texts(app->form.note), "is there already"); }
static void type_free(void) { fill(1, "grown.nmz"); }
static int is_free(void) { return can_send(); }
static int is_new_there(void) { return said("grown.nmz is made: the model with more blocks"); }
static void copy_it(void) {
    const char *const same[] = {cli_program, "models", "grow", in_models("theirs.nmz"), "--add", "1", "--as",
                                in_models("their-grown.nmz"), NULL};
    run_well(same);
    CHECK(same_files("models/grown.nmz", "models/their-grown.nmz") && same_as_theirs());
    activate(one()->actions[LAB_MODEL_COPY], SDLK_RETURN);
}
static void copy_whole(void) {
    CHECK(says(app->form.fields[0], "value", in_models("lab@1-copy.nmz")) && can_send());
    press_send();
}
static int is_copied(void) { return said("lab@1 is copied as "); }
static void copy_again(void) {
    CHECK(same_files("models/lab@1-copy.nmz", "models/theirs.nmz"));
    activate(one()->actions[LAB_MODEL_COPY], SDLK_RETURN);
}
static void copy_small(void) {
    CHECK(!can_send()); /* (that one is there now) */
    activate(app->form.fields[2], SDLK_SPACE);
}
static int is_small_wanted(void) { return lab_form_is_checked(&app->form, 2); }
static void replace_it(void) { activate(app->form.fields[1], SDLK_SPACE); }
static void at_small(void) {
    const char *const same[] = {cli_program, "-m", in_models("theirs.nmz"), "save", in_models("small.nmz"),
                                "--no-optimizer", NULL};
    run_well(same);
    CHECK(same_files("models/lab@1-copy.nmz", "models/small.nmz") && same_as_theirs());
    close_window();
}

/* --------------------------------------------------------------- the list */

int main(int argc, char **argv) {
    static const scenario scenarios[] = {
        {"presets", with_folders, LONG_MS, LONG_MS,
         {{connected, show_maker}, {is_maker, choose_preset}, {is_chosen, save_mine}, {is_form, type_wrong_name},
          {is_wrong_name, type_right_name}, {is_right_name, press_send}, {is_mine, at_mine},
          {is_question, delete_mine}, {is_mine_gone, change_files}, {is_home, show_maker}, {is_maker, choose_edited},
          {is_chosen, delete_edited}, {is_question, agree}, {is_edited_gone, leave_again}, {is_home, show_maker},
          {is_maker, restore_it}, {is_form, choose_one}, {is_one_chosen, press_send}, {is_restored, restore_all},
          {is_form, press_send}, {are_restored, at_all}}},
        {"why", with_small_here, LONG_MS, LONG_MS,
         {{connected, show_maker}, {is_maker, choose_small}, {is_small, create_it}, {may_create, press_create},
          {is_made, open_reasons}, {are_reasons, at_reasons}}},
        {"why-there", with_small_there, LONG_MS, LONG_MS,
         {{connected, show_maker}, {is_maker, choose_small}, {is_small, create_it}, {may_create, press_create},
          {is_made, open_reasons}, {are_reasons, at_reasons}}},
        {"file", with_file, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_file, show_settings_tab}, {are_settings, edit_rate}, {is_form, type_much},
          {is_refused, type_rate}, {is_rate, edit_end}, {is_form, type_end}, {is_end, edit_length},
          {is_form, type_length}, {is_length, reinitialize}, {is_form, type_seed}, {is_reinitialized, grow},
          {is_measured, send_measured}, {is_grown, grow_new}, {is_form, type_taken}, {is_taken, type_free},
          {is_free, press_send}, {is_new_there, copy_it}, {is_form, copy_whole}, {is_copied, copy_again},
          {is_form, copy_small}, {is_small_wanted, replace_it}, {is_free, press_send}, {is_copied, at_small}}},
    };
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
