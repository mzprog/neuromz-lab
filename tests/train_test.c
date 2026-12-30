/* train_test.c — the Train page against the neuromz program: a training of every kind is started as a user does it,
 * with the mouse and the keyboard; the program is given the command that the page shows, for a model that is the same.
 * Then the server has the same requests from both, the program says the same of the plan, and both models are the same
 * to the last bit. What is wrong is said beside the field, and the program refuses it, too.
 *
 *   train_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR        (see run_scenario) */
#include "made.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 60000
#define ANN_TOKEN "lab-test-token-of-ann-0123456789"

static lab_train *page(void) { return &app->train; }

/* ------------------------------------------------------- what the user does */

typedef enum what {
    END = 0,
    TYPE,    /* into the field with this name; one that is a path: of a file in the test's folder */
    CHOOSE,  /* in the dropdown with this name */
    MORE,    /* into the field beside a choice */
    TICK,    /* the checkbox */
    DATA,    /* a file of the test's folder, by its name; "=x": x as it is */
    CHECKS,  /* the same for the validation */
    DATASET, /* chosen from the server's; where "" is the data, else the validation */
    REMOVE   /* the first line of the data */
} what;

typedef struct deed {
    what what;
    const char *where, *value;
} deed;

static const deed *deeds; /* those to do */
static int at_deed, waited, is_typing;

static lab_entry *field_of(const char *name) {
    lab_train *p = page();
    lab_entry *const model[] = {&p->subject.model, &p->subject.version, &p->subject.file};
    size_t i;
    for (i = 0; i < COUNT(model); i++)
        if (in_window(model[i]->view) && !strcmp(model[i]->field->label, name)) return model[i];
    for (i = 0; i < LAB_TRAIN_COUNT; i++)
        if (in_window(p->options[i].view) && !strcmp(lab_train_field(i)->label, name)) return &p->options[i];
    fprintf(stderr, "  there is no field \"%s\"\n", name);
    CHECK(!"the field is there");
    return &p->subject.model;
}

/* what a user types for it; valid until the next call */
static const char *in_folder(const char *name) {
    static char path[1024];
    if (*name == '=') return name + 1;
    if (*name == '@') {
        *path = '@';
        in_dir(path + 1, sizeof path - 1, name + 1);
    } else in_dir(path, sizeof path, name);
    return path;
}

static void act_out(const deed *d) {
    lab_sourcelist *l = d->what == CHECKS || (d->what == DATASET && *d->where) ? &page()->validation : &page()->data;
    lab_entry *e;
    switch (d->what) {
    case TYPE:
        e = field_of(d->where);
        write_in(e->control, e->field->type == LAB_FIELD_FILE && *d->value ? in_folder(d->value) : d->value);
        break;
    case CHOOSE: choose_in(field_of(d->where)->control, d->value); break;
    case MORE: write_in(field_of(d->where)->more, d->value); break;
    case TICK: activate(field_of(d->where)->control, SDLK_SPACE); break;
    case DATASET: choose_in(l->datasets.dropdown, d->value); break;
    case REMOVE: activate(nodis_node_next_sibling(l->all[0]->input), SDLK_RETURN); break;
    default:
        if (is_typing) type_text(in_folder(d->value)); /* (the new line has the focus) */
        else activate(l->add_name, SDLK_RETURN);
        is_typing = !is_typing;
    }
}

/* Do them, one after the other, each when the window has shown what the one before did. */
static void start_deeds(const deed *all) {
    size_t i;
    for (i = 0; i < LAB_TRAIN_SECTIONS; i++) lab_check(nodis_node_set_state(page()->sections[i], NODIS_STATE_OPEN));
    deeds = all;
    at_deed = waited = is_typing = 0;
}
static int are_deeds_done(void) {
    if (waited++ < 4) return 0;
    if (deeds[at_deed].what == END) return 1;
    waited = 0;
    act_out(&deeds[at_deed]);
    at_deed += !is_typing;
    return 0;
}

/* ------------------------------------------------------- what the page says */

static int is_checked(void) { return page()->is_checked && !page()->timer && !nodis_node_parent(page()->busy); }
static int is_done(void) { return are_deeds_done() && is_checked(); }
static int may_start(void) {
    return in_window(page()->start) && !(nodis_node_state(page()->start) & NODIS_STATE_DISABLED);
}
static void copy_command(void) { copy_text(page()->command.text); }
static void press_start(void) { activate(page()->start, SDLK_RETURN); }

/* the form is as at first */
static void clear_form(void) {
    size_t i;
    lab_sourcelist_clear(&page()->data);
    lab_sourcelist_clear(&page()->validation);
    for (i = 0; i < LAB_TRAIN_COUNT; i++) lab_entry_set(&page()->options[i], "", "");
}

/* ------------------------------------------------------------ the program */

/* the request that made a job, as the server keeps it; to free */
static char *request_of(int number) {
    char *job = load_job(number), *at = job ? strstr(job, "\"request_mp\":\"") : NULL, *request;
    CHECK(at != NULL);
    if (!at) return NULL;
    at += strlen("\"request_mp\":\"");
    request = SDL_strndup(at, strcspn(at, "\""));
    SDL_free(job);
    return request;
}
static int count_jobs(void) {
    int n = 0;
    char *job;
    while ((job = load_job(n + 1)) != NULL) {
        SDL_free(job);
        n++;
    }
    return n;
}

/* The program's `count` jobs that end with the last one are the same as those before them, Lab's. (The batch of a plan
 * is one that the server names: "b1", then "b2".) */
static void compare_jobs(int count) {
    int i, last = count_jobs();
    for (i = 0; i < count; i++) {
        char *lab = request_of(last - 2 * count + 1 + i), *cli = request_of(last - count + 1 + i);
        if (lab && cli) { /* "lab.", "cli." */
            char *other = SDL_strdup(with(lab, "6c61622e", "636c692e"));
            SDL_free(lab);
            lab = SDL_strdup(count > 1 ? with(other, "a56261746368a26231", "a56261746368a26232") : other);
            SDL_free(other);
        }
        if (lab && cli && strcmp(lab, cli)) {
            fprintf(stderr, "  Lab:         %s\n  the program: %s\n", lab, cli);
            CHECK(!"the program asks for the same job");
        }
        SDL_free(lab);
        SDL_free(cli);
    }
}

/* ---------------------------------------------------- a training of every kind */

typedef struct example {
    const char *scenario;
    const char *const *model; /* what `new` gets for it */
    const deed *deeds;
    const char *command;      /* that the page shows then; "%/" is the test's folder */
    int jobs;
} example;

#define MODEL(name, ...) static const char *const name[] = {__VA_ARGS__, "--seed", "3", NULL}
MODEL(small, "2", "4", "1");
MODEL(normal, "2", "4", "1", "--normalize", "zscore");
MODEL(series, "3x1", "4:gru", "4:last", "1");
MODEL(writer, "text", "16", "8:embed", "8:gru", "96:out");
MODEL(about, "join( image 1x4x4 8:patch:k=2 + text 8 8:embed )", "8:gru", "96:out");
MODEL(digits, "1x4x4", "4:relu", "10:softmax");

#define DEEDS(name, ...) static const deed name[] = {__VA_ARGS__, {END, NULL, NULL}}
DEEDS(files_deeds, {DATA, "", "day1.csv"}, {DATA, "", "day2.csv"}, {TYPE, "Epochs", "3"}, {TYPE, "Batch size", "16"},
      {TYPE, "Batches for an update", "2"}, {TYPE, "Learning rate", "0.01"}, {CHOOSE, "Schedule", "cosine"},
      {TYPE, "Warm-up: batches, or 5%", "5%"}, {TYPE, "Lowest rate, or 10%", "10%"}, {CHOOSE, "Optimizer", "adamw"},
      {TICK, "Decay all weights", ""}, {TYPE, "Weight decay", "0.1"}, {CHOOSE, "Shuffle", "off"},
      {TYPE, "Part for validation", "0.25"}, {TYPE, "Seed", "5"}, {TICK, "Shuffle the files", ""},
      {TYPE, "Shuffle them from epoch", "2"});
DEEDS(parts_deeds, {DATA, "", "large.csv"}, {TYPE, "Epochs", "1"}, {TYPE, "Batch size", "500"},
      {CHECKS, "", "check1.csv"});
DEEDS(dataset_deeds, {DATASET, "", "points"}, {DATASET, "validation", "check"}, {TYPE, "Epochs", "2"});
DEEDS(validations_deeds, {DATA, "", "day1.csv"}, {DATA, "", "day2.csv"}, {CHECKS, "", "check1.csv"},
      {CHECKS, "", "check2.csv"}, {TYPE, "Epochs", "2"}, {TICK, "A stage for each file", ""},
      {TYPE, "Keep versions named", "one,two"});
DEEDS(copy_deeds, {DATA, "", "day1.csv"}, {TYPE, "Train a copy named", "lab.new"}, {TYPE, "Epochs", "2"},
      {TYPE, "Tags, with commas", "night, try-1"}, {TYPE, "Batch of the queue", "b1"},
      {TYPE, "Keep the GPU after it", "5m"}, {TYPE, "Checkpoint every", "1"}, {CHOOSE, "Device", "cpu"},
      {TICK, "Send uncompressed", ""}, {TICK, "Do not cut large files", ""});
DEEDS(names_deeds, {DATA, "", "day*.csv"}, {DATA, "", "@list.txt"}, {DATA, "", "more"}, {TYPE, "Epochs", "1"},
      {TYPE, "Rows of each file", "40"}, {CHOOSE, "The first row has", "names of columns"});
DEEDS(columns_deeds, {DATA, "", "day1.csv"}, {TYPE, "Input columns", "b,a"}, {TYPE, "Target columns", "y"},
      {CHOOSE, "Normalize the inputs by", "each channel or column"}, {TYPE, "Fit the normalization on", "day2.csv"},
      {TYPE, "Epochs", "2"});
DEEDS(windows_deeds, {DATA, "", "day1.csv"}, {CHECKS, "", "check1.csv"}, {TYPE, "Input columns", "a"},
      {TYPE, "Target columns", "y"}, {TYPE, "Rows in a window", "3"}, {TYPE, "Rows between windows", "2"},
      {TYPE, "Targets so many rows on", "1"}, {CHOOSE, "Scale each window", "minmax"},
      {MORE, "Scale each window", "-1,1"}, {CHOOSE, "Scale the targets", "none"}, {TYPE, "Epochs", "2"});
DEEDS(text_deeds, {DATA, "", "rain.txt"}, {TYPE, "Epochs", "2"}, {TYPE, "Continue this text", "it's \\n#1"},
      {TYPE, "By so many characters", "20"}, {CHOOSE, "Carry the state on", "on"});
DEEDS(version_deeds, {CHOOSE, "Version", "v1"}, {TYPE, "Train a copy named", "lab.from"}, {DATA, "", "day1.csv"},
      {TYPE, "Epochs", "1"});
DEEDS(images_deeds, {DATA, "", "images.csv"}, {TICK, "Resize the images", ""}, {TYPE, "Epochs", "2"});
DEEDS(digits_deeds, {DATA, "", "train-images-idx3-ubyte"}, {TYPE, "Epochs", "2"});

static const example examples[] = {
    {"files", small, files_deeds,
     "neuromz -m lab.a train %/day1.csv %/day2.csv --shuffle-files --shuffle-files-from 2 --seed 5 --optimizer adamw "
     "--weight-decay 0.1 --decay-all --lr 0.01 --schedule cosine --warmup 5% --min-lr 10% --batch 16 --accumulate 2 "
     "--epochs 3 --no-shuffle --val 0.25", 1},
    {"parts", small, parts_deeds,
     "neuromz -m lab.a train %/large.csv --val-file %/check1.csv --batch 500 --epochs 1", 3},
    {"dataset", small, dataset_deeds, "neuromz -m lab.a train points --val-file check --epochs 2", 1},
    {"validations", small, validations_deeds,
     "neuromz -m lab.a train %/day1.csv %/day2.csv --val-file %/check1.csv --val-file %/check2.csv --stages --label "
     "one,two --epochs 2", 2},
    {"copy", small, copy_deeds,
     "neuromz -m lab.a train %/day1.csv --as lab.new --no-split --checkpoint-every 1 --device cpu --keep-alive 5m "
     "--queue-batch b1 --tag night --tag try-1 --no-compress --epochs 2", 1},
    {"names", small, names_deeds,
     "neuromz -m lab.a train '%/day*.csv' @%/list.txt %/more --limit 40 --header --epochs 1", 1},
    {"columns", normal, columns_deeds,
     "neuromz -m lab.a train %/day1.csv --inputs b,a --targets y --normalize-groups channel --normalize-from "
     "%/day2.csv --epochs 2", 1},
    {"windows", series, windows_deeds,
     "neuromz -m lab.a train %/day1.csv --val-file %/check1.csv --inputs a --targets y --window 3 --stride 2 "
     "--horizon 1 --window-scale minmax:-1,1 --scale-targets none --epochs 2", 1},
    {"text", writer, text_deeds,
     "neuromz -m lab.a train %/rain.txt --sample 'it'\"'\"'s \\n#1' --sample-length 20 --epochs 2 --carry", 1},
    {"version", small, version_deeds, "neuromz -m lab.a@v1 train %/day1.csv --as lab.from --epochs 1", 1},
    {"images", about, images_deeds, "neuromz -m lab.a train %/images.csv --resize --epochs 2", 1},
    {"digits", digits, digits_deeds, "neuromz -m lab.a train %/train-images-idx3-ubyte --epochs 2", 1},
};

static const example *now; /* the scenario's */
static const char *scenario_name;

static void write_files(void) {
    char path[1024], text[3000], *to = text;
    int i;
    write_table("day1.csv", 64, 0);
    write_table("day2.csv", 96, 1);
    write_table("check1.csv", 32, 2);
    write_table("check2.csv", 48, 3);
    in_dir(path, sizeof path, "more");
    CHECK(SDL_CreateDirectory(path));
    write_table("more/a.csv", 24, 1);
    write_table("more/b.csv", 28, 0);
    in_dir(path, sizeof path, "check1.csv");
    snprintf(text, sizeof text, "%s\n", path);
    in_dir(path, sizeof path, "check2.csv");
    snprintf(text + strlen(text), sizeof text - strlen(text), "%s\n", path);
    write_file("list.txt", text);
    for (i = 0; i < 40; i++) to += sprintf(to, "The rain in Spain fell %d times in the plain.\n", i * 7 % 40);
    write_file("rain.txt", text);
}

/* a dataset on the server, under this name: the server must be stopped for that */
static void upload(const char *file) {
    char path[1024];
    in_dir(path, sizeof path, file);
    cli_in_music("datasets", "upload", path, NULL);
}
static void name_dataset(const char *file, const char *name) {
    char folder[1024], pattern[80], first[200];
    int count = 0;
    char **found;
    in_dir(folder, sizeof folder, "gpu/datasets/.projects/music");
    snprintf(pattern, sizeof pattern, "%s*.data", file);
    found = SDL_GlobDirectory(folder, pattern, 0, &count);
    CHECK(found && count == 1);
    snprintf(first, sizeof first, "%s", count ? found[0] : "");
    first[strlen(first) - (count ? strlen(".data") : 0)] = '\0';
    SDL_free(found);
    copy_dataset(first, name);
}

static void with_music(void) {
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_file("client.state", "gpu = music\n");
    write_files();
}

static void with_example(void) {
    for (now = examples; strcmp(now->scenario, scenario_name);) now++;
    with_music();
    if (now->model == about) write_images();
    if (now->model == digits) write_digits();
    if (now->jobs > 1) write_table("large.csv", 25000, 0);
    if (!strcmp(now->scenario, "copy")) cli_in_music("batch", "create", "week", NULL);
    make_model("lab.a", now->model);
    make_model("cli.a", now->model);
    if (!strcmp(now->scenario, "dataset")) {
        upload("day1.csv");
        upload("check1.csv");
    }
    stop_server(&gpu);
    if (!strcmp(now->scenario, "dataset")) {
        name_dataset("day1", "points");
        name_dataset("check1", "check");
    }
    if (!strcmp(now->scenario, "version")) {
        copy_stored("lab.a", "lab.a@v1");
        copy_stored("cli.a", "cli.a@v1");
    }
    start_server(&gpu);
}

static const lab_model_view *model_view(void) { return &app->models.one; }
static void open_model(const char *name) { lab_app_open_model(app, name); }
static void open_lab(void) { open_model("lab.a"); }
static int is_model(void) { return is_laid_out(model_view()->known); }
/* as a user does: the button of the model's page */
static void open_page(void) { activate(model_view()->actions[LAB_MODEL_TRAIN], SDLK_RETURN); }
static int is_page(void) { return app->pages.current == LAB_PAGE_TRAIN && is_checked(); }

static void do_example(void) {
    CHECK(!may_start() && has(page()->outcome, "Choose the data that the model trains on"));
    CHECK(has(page()->subject.way, "|Models|›|lab.a|›|Train"));
    start_deeds(now->deeds);
}

static char expected[2048], from_lab[4096], told[2200];
static void at_example(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, "");
    snprintf(expected, sizeof expected, "%s", with(now->command, "%/", folder));
    CHECK(may_start());
    printf("%s\n", texts(page()->outcome));
    copy_command();
}
static void at_command(void) {
    CHECK(same_text(copied, expected));
    snprintf(from_lab, sizeof from_lab, "%s", copied);
    press_start();
}

/* the monitor of what was started: a plan's, or the only job's */
static int is_monitor(void) {
    if (app->pages.current != LAB_PAGE_JOBS) return 0;
    return now->jobs > 1 ? is_laid_out(app->jobs.plan.known) : is_laid_out(app->jobs.one.known);
}

/* Each line that Lab tells of its plan is one of the program's about its own. */
static void compare_plans(const char *said) {
    char line[2200], *at = told, *end;
    for (; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        snprintf(line, sizeof line, "%.*s", (int)(end - at), at);
        /* (the program names the dataset, and Lab the file that it was) */
        if (strstr(said, with(strncmp(line, "split: ", 7) ? line : strstr(line, " ("), "lab.", "cli."))) continue;
        fprintf(stderr, "  \"%s\" is not in: %s\n", line, said);
        CHECK(!"the program says the same of the plan");
    }
    CHECK(!strncmp(at, "jobs j", 6));
}

static const char *trained(const char *who) {
    static char name[40];
    snprintf(name, sizeof name, "%s.%s", who, strstr(now->command, "--as lab.new")    ? "new"
                                              : strstr(now->command, "--as lab.from") ? "from"
                                                                                      : "a");
    return name;
}

static void at_monitor(void) {
    const char *said, *name = trained("lab");
    char mine[40], text[60];
    int code = -1;
    CHECK(count_jobs() == now->jobs);
    if (now->jobs > 1) {
        CHECK(!strcmp(app->jobs.plan.wanted.model, name) && in_window(app->jobs.plan.told.panel));
        /* the plan's batch, from the program's step (its last job's), not from its text */
        CHECK(app->jobs.plan.wanted.batch[0] == 'b' && strspn(app->jobs.plan.wanted.batch + 1, "0123456789") > 0);
        snprintf(told, sizeof told, "%s", texts(app->jobs.plan.told_text) + 1);
        snprintf(text, sizeof text, "%d stages on model lab.a", now->jobs);
        CHECK(!strncmp(told, text, strlen(text)));
        printf("%s\n", told);
    } else CHECK(!strcmp(app->jobs.one.id, "j1"));
    cli_in_music("jobs", "wait", name, NULL);
    said = in_shell(with(from_lab, "lab.", "cli."), &code);
    if (code) fprintf(stderr, "  %s\n  the program says: %s\n", from_lab, said);
    CHECK(code == 0);
    if (now->jobs > 1) compare_plans(said);
    CHECK(count_jobs() == 2 * now->jobs);
    compare_jobs(now->jobs);
    snprintf(mine, sizeof mine, "%s", trained("lab"));
    CHECK(same_models(mine, trained("cli")));
    /* (the program works with the copy then, and so does Lab) */
    CHECK(!strcmp(app->status->loaded, strstr(now->command, "--as") ? mine : ""));
    close_window();
}

/* ------------------------------------------------------------ which model */

static void with_two(void) {
    now = &examples[0];
    with_music();
    make_model("lab.a", small);
    make_model("lab.b", small);
    stop_server(&gpu);
    copy_stored("lab.a", "lab.a@v1");
    start_server(&gpu);
}
static void show_train(void) { click(app->sidemenu.entries[LAB_PAGE_TRAIN].button); }
/* no model is loaded, and none is chosen */
static void at_no_model(void) {
    CHECK(!may_start() && has(page()->subject.way, "|Models|›|Train") && !has(page()->subject.way, "lab"));
    CHECK(has(page()->outcome, "Model: Choose the model to train") &&
          has(page()->subject.model.control, "Choose a model"));
    choose_in(page()->subject.model.control, "lab.b");
}
DEEDS(day_deeds, {DATA, "", "day1.csv"});
static int is_b(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.b") && is_checked(); }
static void at_b(void) {
    CHECK(has(page()->outcome, "Choose the data") && has(page()->subject.way, "|Models|›|lab.b|›|Train"));
    start_deeds(day_deeds);
}
static void load_a(void) {
    CHECK(may_start());
    copy_command();
}
static void at_b_command(void) {
    CHECK(!strncmp(copied, "neuromz -m lab.b train ", 23));
    open_lab();
}
static void load_it(void) { activate(model_view()->actions[LAB_MODEL_LOAD], SDLK_RETURN); }
static int is_loaded(void) { return !strcmp(app->status->loaded, "lab.a"); }
static void choose_loaded(void) { choose_in(page()->subject.model.control, "The loaded one: lab.a"); }
static int is_a(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.a") && is_checked(); }
static void at_a(void) { /* (the page was opened from the menu, or from another model) */
    CHECK(may_start() && has(page()->subject.way, "|Models|›|lab.a|›|Train"));
    choose_in(page()->subject.version.control, "v1");
}
/* a version stays as it is */
static int is_v1(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.a@v1") && is_checked(); }
static void at_v1(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.a@v1|›|Train"));
    CHECK(!may_start() && has(page()->subject.model.problem, "A saved version stays as it is"));
    CHECK(in_window(page()->subject.model.problem));
    choose_in(page()->subject.version.control, "The latest state");
}
static void at_a_again(void) {
    CHECK(may_start() && !in_window(page()->subject.model.problem));
    click(page()->subject.back);
}
static int is_list(void) { return is_laid_out(app->models.known); }
static void open_v1(void) { open_model("lab.a@v1"); }
static void at_v1_page(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.a@v1|›|Train"));
    click(page()->subject.to_model);
}
static int is_v1_model(void) { return is_model() && !strcmp(model_view()->name, "lab.a@v1"); }

/* -------------------------------------------------------------- the upload */

#define PIECE_MS 40
static void with_large(void) {
    with_music();
    make_model("lab.a", small);
    write_large_table("large.csv");
    upload_ms = PIECE_MS;
    go_by_relay();
}
DEEDS(large_deeds, {DATA, "", "large.csv"}, {TYPE, "Epochs", "1"}, {TYPE, "Batch size", "1000"},
      {TICK, "Do not cut large files", ""}, {TICK, "Send uncompressed", ""});
static void type_large(void) { start_deeds(large_deeds); }
static double bar(void) {
    double value = 0;
    nodis_node_get_number(page()->bar, "value", &value);
    return value;
}
static double seen;
static int moves; /* how often it was further than before */
static void start_large(void) {
    CHECK(may_start() && !in_window(page()->bar) && !in_window(page()->cancel));
    moves = 0;
    seen = 0;
    press_start();
}
static int is_sending(const char *text) {
    return page()->is_sending && in_window(page()->bar) && strstr(texts(page()->outcome), text);
}
/* what the server has kept of the file, in bytes */
static long long kept_part(void) {
    char folder[1024], path[2048];
    SDL_PathInfo info;
    long long size = 0;
    int i, count = 0;
    char **files;
    in_dir(folder, sizeof folder, "gpu");
    files = SDL_GlobDirectory(folder, NULL, 0, &count);
    for (i = 0; i < count; i++) {
        if (!strstr(files[i], ".part") || strstr(files[i], ".part/")) continue;
        snprintf(path, sizeof path, "%s/%s", folder, files[i]);
        if (SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE) size = (long long)info.size;
    }
    SDL_free(files);
    return size;
}
static int is_half_sent(void) {
    if (!is_sending("Sending large.csv: ")) return 0;
    if (bar() > seen) moves++;
    seen = bar();
    return bar() > 0.4 && strstr(texts(page()->outcome), "time left") && kept_part() > 0;
}
static void at_half(void) {
    const char *text = texts(page()->outcome);
    printf("%s (%d steps)\n", text, moves);
    CHECK(moves >= 3 && strstr(text, " of ") && strchr(text, '%'));
    CHECK(!in_window(page()->start) && in_window(page()->cancel));
    activate(page()->cancel, SDLK_RETURN);
}
/* it says so when the connection went, once all is there that was on its way */
static int has_server_kept(void) {
    char path[1024], *log;
    int has_it;
    in_dir(path, sizeof path, "gpu/server.log");
    log = SDL_LoadFile(path, NULL);
    has_it = log && strstr(log, "its bytes are kept for a resume");
    SDL_free(log);
    return has_it;
}
static long long kept;
static int is_cancelled(void) { return !page()->is_sending && is_checked() && has_server_kept(); }
static void at_cancelled(void) {
    CHECK(has(page()->outcome, "The upload is stopped, and no training was started"));
    CHECK(!in_window(page()->bar) && !in_window(page()->cancel) && may_start() && !count_jobs());
    kept = kept_part();
    CHECK(kept > 0);
    start_large();
}
/* It goes on from what the server has kept; also while the user is on another page. */
static int is_resumed(void) { return is_sending("Sending large.csv: "); }
static void leave_and_return(void) {
    char path[1024];
    SDL_PathInfo info;
    in_dir(path, sizeof path, "large.csv");
    CHECK(SDL_GetPathInfo(path, &info));
    printf("%s; it had %lld bytes\n", texts(page()->outcome), kept);
    CHECK(bar() * (double)info.size >= (double)kept - 1);
    seen = bar();
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_later(void) { return page()->is_sending && bar() > seen; }
static int is_first_job(void) {
    return app->pages.current == LAB_PAGE_JOBS && is_laid_out(app->jobs.one.known) && !strcmp(app->jobs.one.id, "j1");
}
static void at_large_started(void) {
    CHECK(count_jobs() == 1);
    lab_app_show(app, LAB_PAGE_TRAIN); /* (leaving the monitor stops nothing) */
}
static int is_back(void) { return is_page(); }
static void at_back(void) {
    CHECK(has(page()->outcome, "Job j1 trains lab.a"));
    cli_in_music("jobs", "wait", "j1", NULL);
    CHECK(count_jobs() == 1);
    close_window();
}

/* --------------------------------------------------------- what is wrong */

typedef struct mistake {
    const deed *deeds;
    const char *field; /* beside this one it is said; "data", "validation": beside its first line */
    const char *why;
    int is_only_here;  /* the program takes it, as it cannot know, or asks for nothing */
} mistake;

DEEDS(no_data, {TYPE, "Epochs", "2"});
DEEDS(no_file, {DATA, "", "nowhere.csv"});
DEEDS(no_match, {DATA, "", "night*.csv"});
DEEDS(no_list, {DATA, "", "@nowhere.txt"});
DEEDS(no_dataset, {DATA, "", "=nothing"});
DEEDS(no_check, {DATA, "", "day1.csv"}, {CHECKS, "", "nowhere.csv"});
DEEDS(check_pattern, {DATA, "", "day1.csv"}, {CHECKS, "", "check*.csv"});
DEEDS(bad_epochs, {DATA, "", "day1.csv"}, {TYPE, "Epochs", "x"});
DEEDS(bad_rate, {DATA, "", "day1.csv"}, {TYPE, "Learning rate", "fast"});
DEEDS(bad_warmup, {DATA, "", "day1.csv"}, {TYPE, "Warm-up: batches, or 5%", "5x"});
DEEDS(bad_steps, {DATA, "", "day1.csv"}, {TYPE, "Steps: 0.1x30,0.01x20", "x"});
DEEDS(bad_part, {DATA, "", "day1.csv"}, {TYPE, "Part for validation", "2"});
DEEDS(bad_seed, {DATA, "", "day1.csv"}, {TYPE, "Seed", "-1"});
DEEDS(bad_limit, {DATA, "", "day1.csv"}, {TYPE, "Rows of each file", "0"});
DEEDS(bad_name, {DATA, "", "day1.csv"}, {TYPE, "Train a copy named", "a b"});
DEEDS(own_name, {DATA, "", "day1.csv"}, {TYPE, "Train a copy named", "lab.a"});
DEEDS(taken_name, {DATA, "", "day1.csv"}, {TYPE, "Train a copy named", "lab.b"});
DEEDS(many_labels, {DATA, "", "day1.csv"}, {TYPE, "Keep versions named", "a,b"});
DEEDS(bad_label, {DATA, "", "day1.csv"}, {TYPE, "Keep versions named", "a b"});
DEEDS(no_window, {DATA, "", "day1.csv"}, {TYPE, "Rows between windows", "2"});
DEEDS(bad_window, {DATA, "", "day1.csv"}, {TYPE, "Rows in a window", "0"});
DEEDS(no_columns, {DATA, "", "day1.csv"}, {TYPE, "Rows in a window", "2"});
DEEDS(bad_range, {DATA, "", "day1.csv"}, {TYPE, "Input columns", "a"}, {TYPE, "Target columns", "y"},
      {TYPE, "Rows in a window", "2"}, {CHOOSE, "Scale each window", "minmax"}, {MORE, "Scale each window", "1,-1"});
DEEDS(lone_rows, {DATA, "", "day1.csv"}, {TYPE, "Input columns", "a"}, {TYPE, "Target columns", "y"},
      {TYPE, "Rows in a window", "2"}, {TYPE, "The same, validation", "a"});
DEEDS(lone_length, {DATA, "", "day1.csv"}, {TYPE, "By so many characters", "20"});
DEEDS(no_writer, {DATA, "", "day1.csv"}, {TYPE, "Continue this text", "The"});
DEEDS(no_noise, {DATA, "", "day1.csv"}, {TYPE, "Noise: sigma, 0 to 255", "20"});
DEEDS(bad_noise, {DATA, "", "day1.csv"}, {TYPE, "Noise: sigma, 0 to 255", "300"});
DEEDS(no_images, {DATA, "", "day1.csv"}, {TICK, "Resize the images", ""});
DEEDS(no_fit, {DATA, "", "day1.csv"}, {TYPE, "Fit the normalization on", "day2.csv"});
DEEDS(bad_checkpoint, {DATA, "", "day1.csv"}, {TYPE, "Checkpoint every", "often"});

static const mistake mistakes[] = {
    {no_data, "none", "Choose the data that the model trains on", 0},
    {no_file, "data", "There is no file ", 0},
    {no_match, "data", "", 0},
    {no_list, "data", "", 0},
    {no_dataset, "data", "There is no such file here, and no dataset of that name on the server: nothing", 0},
    {no_check, "validation", "There is no file ", 0},
    {check_pattern, "validation", "There is no file ", 0},
    {bad_epochs, "Epochs", "", 0},
    {bad_rate, "Learning rate", "eeds a positive number, got 'fast'", 0},
    {bad_warmup, "Warm-up: batches, or 5%", "", 0},
    {bad_steps, "Steps: 0.1x30,0.01x20", "", 0},
    {bad_part, "Part for validation", "", 0},
    {bad_seed, "Seed", "It needs a whole number, 0 or more", 0},
    {bad_limit, "Rows of each file", "It needs a whole number of rows, 1 or more, not '0'", 0},
    {bad_name, "Train a copy named", "A name cannot have a space in it", 0},
    {own_name, "Train a copy named", "The copy needs another name than the model that it is of", 0},
    {taken_name, "Train a copy named", "There is a model of that name: choose another", 0},
    {many_labels, "Keep versions named", "Several labels, one for each stage, need a stage for each file", 0},
    {bad_label, "Keep versions named", "A name cannot have a space in it", 0},
    {no_window, "Rows between windows", "It is about windows of rows, which need a size", 0},
    {bad_window, "Rows in a window", "It needs a whole number of rows, 1 or more, not '0'", 0},
    {no_columns, "Rows in a window", "Windows need the columns", 0},
    {bad_range, "Scale each window", "A range is two numbers, the lower one first, for minmax: -1,1", 0},
    {lone_rows, "The same, validation", "It is about the validation file, and there is none", 0},
    {lone_length, "By so many characters", "It goes with a text to continue, and there is none", 0},
    {no_writer, "Continue this text", "Only a model that writes text can continue one", 0},
    {no_noise, "Noise: sigma, 0 to 255", "It is for a model that makes an image", 0},
    {bad_noise, "Noise: sigma, 0 to 255", "It needs the noise's sigma on the scale of 0 to 255", 0},
    {no_images, "Resize the images", "It is for a model that reads images", 0},
    {no_fit, "Fit the normalization on", "This model does not normalize its inputs", 0},
    {bad_checkpoint, "Checkpoint every", "A number of epochs (0: none), or a time: 30m, 2h (0m: none)", 0},
};

static size_t at_mistake;
static int phase;

/* what is said beside it, where the user sees it */
static const char *said_beside(const char *field) {
    const lab_sourcelist *l = !strcmp(field, "data")         ? &page()->data
                              : !strcmp(field, "validation") ? &page()->validation
                                                             : NULL;
    const nodis_node *n = !strcmp(field, "none") ? page()->data.empty
                          : l                    ? l->all[0]->problem
                                                 : field_of(field)->problem;
    return in_window(n) ? texts(n) + 1 : "";
}

static int are_all_wrong(void) {
    const mistake *m = &mistakes[at_mistake];
    char text[1300];
    int code = 0;
    if (at_mistake == COUNT(mistakes)) return 1;
    switch (phase) {
    case 0:
        clear_form();
        start_deeds(m->deeds);
        break;
    case 1:
        if (!is_done()) return 0;
        snprintf(text, sizeof text, "%s", said_beside(m->field));
        printf("%s: %s\n  %s\n", m->field, text, texts(page()->outcome) + 1);
        if (may_start() || !*text || !strstr(text, m->why) || !strncmp(text, "--", 2)) {
            fprintf(stderr, "  mistake %d, beside \"%s\": \"%s\"\n", (int)at_mistake, m->field, text);
            CHECK(!"the mistake is said where it is");
        }
        CHECK(strlen(texts(page()->outcome)) > 10);
        copy_command();
        break;
    default:
        if (!is_text_copied()) return 0;
        if (!m->is_only_here) {
            const char *said = in_shell(with(copied, "lab.", "cli."), &code);
            if (!code) fprintf(stderr, "  %s\n  the program says: %s\n", copied, said);
            CHECK(code != 0);
        }
        phase = -1;
        at_mistake++;
    }
    phase++;
    return 0;
}
static void at_all_wrong(void) {
    CHECK(count_jobs() == 0); /* (neither of them started anything) */
    close_window();
}

/* a table with the same models for the program, too */
static void with_twins(void) {
    with_music();
    make_model("lab.a", small);
    make_model("lab.b", small);
    make_model("cli.a", small);
    make_model("cli.b", small);
}

/* ----------------------------------------------------- when it is refused */

DEEDS(late_deeds, {DATA, "", "day1.csv"}, {TYPE, "Train a copy named", "late"}, {TYPE, "Epochs", "2"});
static void type_late(void) { start_deeds(late_deeds); }
/* the name is taken since the list was read */
static void take_name(void) {
    CHECK(may_start());
    make_model("late", small);
    press_start();
}
static int is_refused(void) { return !page()->is_sending && page()->is_told; }
static void check_refusal(const char *field, const char *why) {
    printf("%s\n", texts(page()->outcome));
    CHECK(app->pages.current == LAB_PAGE_TRAIN && has(page()->outcome, why) && strstr(said_beside(field), why));
    CHECK(count_jobs() == 0);
}
DEEDS(epochs_deeds, {TYPE, "Train a copy named", ""}, {TYPE, "Epochs", "100"});
static void at_late(void) {
    check_refusal("Train a copy named", "late");
    start_deeds(epochs_deeds);
}
static void at_epochs(void) {
    CHECK(may_start());
    press_start();
}
DEEDS(fewer_deeds, {TYPE, "Epochs", "2"});
static void at_many_epochs(void) {
    check_refusal("Epochs", "77");
    start_deeds(fewer_deeds);
}
static void start_unreached(void) {
    CHECK(may_start());
    stop_server(&gpu);
    press_start();
}
static void at_unreached(void) {
    CHECK(has(page()->outcome, "|") && !in_window(page()->busy) && !in_window(page()->bar));
    printf("%s\n", texts(page()->outcome));
    close_window();
}

static void with_little_memory(void) {
    static const char *const wide[] = {"2", "3000", "1", "--seed", "3", NULL};
    gpu.more = "[compute]\nmax_ram_mb = 64\n";
    with_music();
    write_table("large.csv", 25000, 0);
    make_model("lab.a", wide);
}
DEEDS(memory_deeds, {DATA, "", "large.csv"}, {TYPE, "Batch size", "25000"}, {TYPE, "Epochs", "1"},
      {TICK, "Do not cut large files", ""});
static void type_memory(void) { start_deeds(memory_deeds); }
/* (the server queues it, and sees when it begins) */
static int is_failed(void) { return is_first_job() && strstr(texts(app->jobs.one.known), "memory"); }
static void at_no_memory(void) {
    printf("%s\n", texts(app->jobs.one.news));
    CHECK(has(app->jobs.one.news, "memory"));
    close_window();
}

static void with_quota(void) {
    gpu.more = "[storage]\nquota_per_user_mb = 1\n";
    with_large();
}
static void at_quota(void) {
    printf("%s\n", texts(page()->outcome));
    CHECK(app->pages.current == LAB_PAGE_TRAIN && has(page()->outcome, "quota") && !count_jobs());
    CHECK(strstr(said_beside("data"), "quota") && !in_window(page()->bar));
    close_window();
}

/* --------------------------------------------------------- who may train */

static void with_role(const char *role) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", role, NULL};
    with_music();
    make_model("lab.a", small);
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
}
static void with_reader(void) { with_role("reader"); }
static void with_trainer(void) { with_role("trainer"); }
static void at_reader_model(void) {
    CHECK(!strcmp(app->status->role, "reader") && !in_window(model_view()->actions[LAB_MODEL_TRAIN]));
    show_train();
}
static void choose_a(void) { choose_in(page()->subject.model.control, "lab.a"); }
static void type_day(void) { start_deeds(day_deeds); }
static void at_reader(void) {
    CHECK(!in_window(page()->start) && has(page()->outcome, "Your role in this project only reads: it cannot train"));
    CHECK(page()->checked.is_valid);
    press_with(SDLK_RETURN, SDL_KMOD_NONE);
    close_window();
}
DEEDS(own_copy, {TYPE, "Train a copy named", "anns"}, {TYPE, "Epochs", "1"});
static void at_others(void) {
    CHECK(!may_start() && has(page()->subject.model.problem,
                              "This model belongs to sam: train a copy of it, with a name of its own"));
    start_deeds(own_copy);
}
static void at_own_copy(void) {
    CHECK(may_start());
    press_start();
}
static void at_own_job(void) {
    char *job = load_job(1);
    CHECK(job && strstr(job, "\"owner\":\"ann\""));
    SDL_free(job);
    cli_in_music("jobs", "wait", "j1", NULL);
    close_window();
}

/* --------------------------------------------------------- only queued */

static void with_one(void) {
    with_music();
    make_model("lab.a", small);
}
DEEDS(detach_deeds, {DATA, "", "day1.csv"}, {DATA, "", "day2.csv"}, {TYPE, "Epochs", "1"},
      {TICK, "A stage for each file", ""}, {TICK, "Only queue it", ""});
static void type_detach(void) { start_deeds(detach_deeds); }
static void at_queued(void) {
    CHECK(has(page()->outcome, "2 stages on model lab.a (versions stage1 ... stage2), 1 epoch each") &&
          has(page()->outcome, "jobs j1 ... j2, batch "));
    CHECK(app->pages.current == LAB_PAGE_TRAIN && count_jobs() == 2 && in_window(page()->start));
    cli_in_music("jobs", "wait", "lab.a", NULL);
    close_window();
}

/* ------------------------------------------------- sizes past 32 bits */

/* Rows past 2^31 - 1 and 2^32 are taken as they are (round 5b: every size is 64-bit). A server that reads them whole
 * (NeuroMZ 2.3 on) queues the training; an older one (round 4a's) is not sent them, and Lab says why beside the field,
 * as the protocol words it, with the server's port (round 5c: Lab left that out); what fits in 32 bits is queued there
 * as before. */
static int is_wide; /* the server reads them */
static void with_sizes(void) {
    with_one();
    is_wide = reads_wide_sizes(&gpu);
}
DEEDS(past_31_deeds, {DATA, "", "day1.csv"}, {TYPE, "Epochs", "1"}, {TICK, "Only queue it", ""},
      {TYPE, "Rows of each file", "3000000000"});
DEEDS(past_32_deeds, {TYPE, "Rows of each file", "5000000000"});
DEEDS(fitting_deeds, {TYPE, "Rows of each file", "10"});
static void type_past_31(void) { start_deeds(past_31_deeds); }
static void at_past_31(void) {
    CHECK(may_start() && !*said_beside("Rows of each file"));
    copy_command();
}
static void at_past_31_command(void) {
    printf("%s\n", copied);
    CHECK(strstr(copied, " --limit 3000000000") != NULL);
    start_deeds(past_32_deeds);
}
static void at_past_32(void) {
    CHECK(may_start() && !*said_beside("Rows of each file"));
    copy_command();
}
static void start_past_32(void) {
    CHECK(strstr(copied, " --limit 5000000000") != NULL);
    press_start();
}
static void at_past_32_started(void) {
    char why[200]; /* (the protocol's words as they are, with the port: round 5c) */
    snprintf(why, sizeof why, "--limit of 5000000000 is past 2^31-1 (2147483647), which the server at 127.0.0.1:%d (",
             gpu.port);
    printf("%s\n", texts(page()->outcome));
    if (is_wide) {
        CHECK(has(page()->outcome, "Job j1 ") && count_jobs() == 1);
    } else {
        CHECK(has(page()->outcome, why) && strstr(said_beside("Rows of each file"), why));
        CHECK(has(page()->outcome, "cannot read: it needs a newer NeuroMZ server (2.3 or later)"));
        CHECK(count_jobs() == 0);
    }
    start_deeds(fitting_deeds);
}
static void start_fitting(void) {
    CHECK(may_start());
    press_start();
}
static void at_fitting(void) {
    printf("%s\n", texts(page()->outcome));
    CHECK(count_jobs() == (is_wide ? 2 : 1) && !*said_beside("Rows of each file")); /* (with every server) */
    cli_in_music("jobs", "wait", "lab.a", NULL);
    close_window();
}

/* ----------------------------------------- past the bounds of NeuroMZ 1.2 */

/* Lab has no bound of its own on tags or names (round 5c: 4 tags of 24 characters, names of 64): 5 tags of 40
 * characters and a copy named with 100 go to the server whole. One that takes them (no-fixed-limits, NeuroMZ 2.3 on)
 * queues the training with them; to an older one (round 4a's) the command layer does not send them, and what it says
 * is shown as it says it. */
#define TAG_40 "a-tag-of-forty-characters-0123456789-xyz"
#define NAME_100 "a-copy-named-with-a-hundred-characters-0123456789-0123456789-0123456789-0123456789-0123456789-uvwxyz"
static int is_unbounded; /* the server takes them */
static void with_limits(void) {
    with_one();
    is_unbounded = server_has(&gpu, "no-fixed-limits");
}
DEEDS(past_bounds_deeds, {DATA, "", "day1.csv"}, {TYPE, "Epochs", "1"}, {TICK, "Only queue it", ""},
      {TYPE, "Tags, with commas", TAG_40 "1, " TAG_40 "2, " TAG_40 "3, " TAG_40 "4, " TAG_40 "5"},
      {TYPE, "Train a copy named", NAME_100});
static void type_past_bounds(void) { start_deeds(past_bounds_deeds); }
static void start_past_bounds(void) {
    CHECK(strlen(TAG_40) == 40 && strlen(NAME_100) == 100);
    CHECK(may_start() && !*said_beside("Tags, with commas") && !*said_beside("Train a copy named"));
    press_start();
}
static void at_past_bounds(void) {
    char *job = load_job(1), tag[64];
    int i;
    printf("%s\n", texts(page()->outcome));
    if (is_unbounded) {
        CHECK(job && count_jobs() == 1 && strstr(job, NAME_100));
        for (i = 1; i <= 5; i++) {
            snprintf(tag, sizeof tag, "%s%d", TAG_40, i);
            CHECK(job && strstr(job, tag));
        }
    } else { /* (the client's words, whole: the server at its port, and what it takes) */
        char server[64];
        snprintf(server, sizeof server, ", more than the server at 127.0.0.1:%d (neuromz-server ", gpu.port);
        CHECK(has(page()->outcome, server) &&
              has(page()->outcome, "): it needs a newer NeuroMZ server (2.3 or later)"));
        CHECK(count_jobs() == 0);
    }
    SDL_free(job);
    close_window();
}

/* ------------------------------------------------------ on this computer */

static void make_file(const char *name, const char *seed) {
    char path[1024];
    const char *const args[] = {cli_program, "new", "2", "4", "1", "--seed", seed, "-o", path, NULL};
    in_dir(path, sizeof path, name);
    cli_run(args);
}
static void with_files(void) {
    with_local();
    write_files();
    make_file("lab.nmz", "3");
    make_file("cli.nmz", "3");
}
static void open_file(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, "");
    folder[strlen(folder) - 1] = '\0';
    lab_app_open_file(app, folder, "lab");
}
DEEDS(local_deeds, {DATA, "", "day1.csv"}, {CHECKS, "", "check1.csv"}, {TYPE, "Epochs", "3"},
      {TYPE, "Learning rate", "0.05"}, {TYPE, "Checkpoint every", "2"}, {CHOOSE, "Kernels of the CPU", "reference"});
static void type_local(void) {
    CHECK(!in_window(page()->subject.model.view) && has(page()->subject.way, "|Models|›|lab.nmz|›|Train"));
    CHECK(!in_window(page()->options[lab_train_find("--as")].view));
    start_deeds(local_deeds);
}
static void at_local(void) {
    CHECK(may_start());
    printf("%s\n", texts(page()->outcome));
    copy_command();
}
static void start_local(void) {
    char folder[1024], line[4096];
    in_dir(folder, sizeof folder, "lab.nmz");
    snprintf(line, sizeof line, "neuromz -m %s train ", folder);
    CHECK(!strncmp(copied, line, strlen(line)));
    snprintf(line, sizeof line, " -o %s ", folder);
    CHECK(strstr(copied, line) != NULL);
    snprintf(from_lab, sizeof from_lab, "%s", copied);
    press_start();
}
static int is_trained(void) { return !page()->is_training && in_window(page()->here.panel) && is_checked(); }
static void at_trained(void) {
    const char *said;
    int code = -1;
    printf("%s\n", texts(page()->here.panel));
    CHECK(has(page()->here.title, "Trained on this computer") && !in_window(page()->stop));
    CHECK(!same_files("lab.nmz", "cli.nmz"));
    said = in_shell(with(from_lab, "lab.", "cli."), &code);
    if (code) fprintf(stderr, "  the program says: %s\n", said);
    CHECK(code == 0 && same_files("lab.nmz", "cli.nmz"));
    CHECK(may_start());
    close_window();
}

DEEDS(long_deeds, {DATA, "", "day1.csv"}, {TYPE, "Epochs", "1000000"},
      {TYPE, "Stops at this loss", "1e-30"}, {TYPE, "Save the trained model to", "out.nmz"});
static void type_long(void) { start_deeds(long_deeds); }
static int is_training(void) {
    return page()->is_training && strstr(texts(page()->live), "|Loss|") && strstr(texts(page()->live), "|epoch ");
}
static void at_training(void) {
    CHECK(!may_start() && in_window(page()->stop) && has(page()->here.title, "Training on this computer: lab.nmz"));
    lab_app_show(app, LAB_PAGE_HOME); /* (it goes on) */
}
static int is_home(void) { return SDL_GetTicks() > step_since + 300; }
static void back_to_train(void) { lab_app_show(app, LAB_PAGE_TRAIN); }
static void stop_it(void) { activate(page()->stop, SDLK_RETURN); }
static void at_stopped(void) {
    char path[1024];
    printf("%s\n", texts(page()->here.panel));
    CHECK(has(page()->result, "out.nmz") && same_files("lab.nmz", "cli.nmz") && !same_files("out.nmz", "cli.nmz"));
    in_dir(path, sizeof path, "out.nmz");
    CHECK(SDL_RemovePath(path));
    press_start(); /* (the window closes while this one runs) */
}
/* it was saved all the same */
static int is_saved(void) {
    char path[1024];
    SDL_PathInfo info;
    in_dir(path, sizeof path, "out.nmz");
    return SDL_GetPathInfo(path, &info) && info.size > 0;
}

/* --------------------------------------------------------------- the list */

#define EXAMPLE(name) \
    {name, with_example, LONG_MS, LONG_MS, \
     {{connected, open_lab}, {is_model, open_page}, {is_page, do_example}, {is_done, at_example}, \
      {is_text_copied, at_command}, {is_monitor, at_monitor}}}

int main(int argc, char **argv) {
    static const scenario scenarios[] = {
        EXAMPLE("files"), EXAMPLE("parts"), EXAMPLE("dataset"), EXAMPLE("validations"), EXAMPLE("copy"),
        EXAMPLE("names"), EXAMPLE("columns"), EXAMPLE("windows"), EXAMPLE("text"), EXAMPLE("version"),
        EXAMPLE("images"), EXAMPLE("digits"),
        {"choose", with_two, LONG_MS, LONG_MS,
         {{connected, show_train}, {is_page, at_no_model}, {is_b, at_b}, {is_done, load_a},
          {is_text_copied, at_b_command}, {is_model, load_it}, {is_loaded, show_train}, {is_page, choose_loaded},
          {is_a, at_a}, {is_v1, at_v1}, {is_a, at_a_again}, {is_list, open_v1}, {is_v1_model, open_page},
          {is_v1, at_v1_page}, {is_v1_model, close_window}}},
        {"upload", with_large, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_large}, {is_done, start_large},
          {is_half_sent, at_half}, {is_cancelled, at_cancelled}, {is_resumed, leave_and_return},
          {is_later, back_to_train}, {is_first_job, at_large_started}, {is_back, at_back}}},
        {"wrong", with_twins, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, clear_form}, {are_all_wrong, at_all_wrong}}},
        {"refused", with_one, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_late}, {is_done, take_name},
          {is_refused, at_late}, {is_done, at_epochs}, {is_refused, at_many_epochs}, {is_done, start_unreached},
          {is_refused, at_unreached}}},
        {"memory", with_little_memory, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_memory}, {is_done, at_epochs},
          {is_failed, at_no_memory}}},
        {"quota", with_quota, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_large}, {is_done, start_large},
          {is_refused, at_quota}}},
        {"reader", with_reader, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, at_reader_model}, {is_page, choose_a}, {is_a, type_day},
          {is_done, at_reader}}},
        {"others", with_trainer, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_day}, {is_done, at_others},
          {is_done, at_own_copy}, {is_first_job, at_own_job}}},
        {"detach", with_one, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_detach}, {is_done, at_epochs},
          {is_refused, at_queued}}},
        {"past-bounds", with_limits, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_past_bounds}, {is_done, start_past_bounds},
          {is_refused, at_past_bounds}}},
        {"sizes", with_sizes, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_past_31}, {is_done, at_past_31},
          {is_text_copied, at_past_31_command}, {is_done, at_past_32}, {is_text_copied, start_past_32},
          {is_refused, at_past_32_started}, {is_done, start_fitting}, {is_refused, at_fitting}}},
        {"local", with_files, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_model, open_page}, {is_page, type_local}, {is_done, at_local},
          {is_text_copied, start_local}, {is_trained, at_trained}}},
        {"stop", with_files, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_model, open_page}, {is_page, type_long}, {is_done, press_start},
          {is_training, at_training}, {is_home, back_to_train}, {is_training, stop_it}, {is_trained, at_stopped},
          {is_training, close_window}}},
    };
    int code;
    scenario_name = argc > 1 ? argv[1] : "";
    code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    if (strcmp(scenario_name, "stop") || is_saved()) return code;
    fprintf(stderr, "the training that ran when the window closed did not save its model\n");
    return 1;
}
