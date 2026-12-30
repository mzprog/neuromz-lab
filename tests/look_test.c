/* look_test.c — what the Run page shows of the inside of a model against the neuromz program: it is given the command
 * that the page shows, and has to write the same text and the same files. Each scenario has its models on this
 * computer, and with -there after its name on a server.
 *
 *   look_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR       (see run_scenario) */
#include "backend/jsonread.h"
#include "runpage.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 40000
#define ANN_TOKEN "lab-test-token-of-ann-0123456789"
#define BOTH 0
#define HERE 1
#define THERE 2

typedef struct look {
    const char *model;
    const deed *deeds;
    const char *command; /* "@x" is the model lab.x: its name on the server, or its file; "%/" the test's folder */
    const char *input;   /* in its JSON */
    int where;
    const char *file;    /* that it writes */
} look;

typedef struct made {
    const char *name;
    const char *const *args;
    const char *trained; /* on this file */
} made;

typedef struct group {
    const char *scenario;
    const made *models;
    const look *looks;
    size_t model_count, look_count;
} group;

/* ------------------------------------------------------------ numbers */

MODEL(small, "2", "4:tanh", "1");
MODEL(digits, "1x4x4", "4:relu", "10:softmax");
static const made number_models[] = {
    {"a", small, NULL}, {"d", digits, "train-images-idx3-ubyte"}, {"twin", small, NULL}};

DEEDS(trace_given, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 -1.25"},
      {TYPE, "What it shall answer", "-0.5"});
DEEDS(trace_all, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5, -1.25"}, {TYPE, "What it shall answer", "0.75"},
      {TYPE, "Options of the training", "--lr 0.01 --optimizer adam"}, {TICK, "All of it", ""},
      {TICK, "With explanations", ""}, {TICK, "Only plain characters", ""}, {TICK, "Show each value, too", ""},
      {TYPE, "Save to", "trace.json"});
DEEDS(trace_row, {WAY, "", "Trace a sample"}, {DATA, "", "day1.csv"}, {TYPE, "Number of the row", "3"},
      {TICK, "Without the weights", ""}, {TYPE, "Save to", "bare.json"});
DEEDS(step_there, {WAY, "", "Make one step of training"}, {GIVEN, "", "0.5 -1.25"},
      {TYPE, "What it shall answer", "0.75"}, {TYPE, "Options of the training", "--lr 0.1"});
DEEDS(step_here, {WAY, "", "Make one step of training"}, {GIVEN, "", "0.5 -1.25"},
      {TYPE, "What it shall answer", "0.75"}, {TYPE, "Save the model to", "stepped.nmz"});
DEEDS(grad_given, {WAY, "", "Check its gradients"}, {GIVEN, "", "0.5 -1.25"}, {TYPE, "What it shall answer", "0.75"},
      {TICK, "With explanations", ""});
DEEDS(grad_class, {WAY, "", "Check its gradients"}, {DATA, "", "train-images-idx3-ubyte"},
      {TYPE, "Number of the row", "2"});
DEEDS(rank, {WAY, "", "Rank its inputs"}, {DATA, "", "day1.csv"});
DEEDS(rank_groups, {WAY, "", "Rank its inputs"}, {DATA, "", "day1.csv"}, {TYPE, "Groups of inputs", "first=a;all=a,b"},
      {TYPE, "Shuffles of each group", "3"}, {TYPE, "Only so many rows, at random", "40"}, {TYPE, "Seed", "11"},
      {TICK, "With explanations", ""});
DEEDS(row, {WAY, "", "Show a row of data"}, {DATA, "", "day1.csv"}, {TYPE, "Number of the row", "5"});
DEEDS(row_window, {WAY, "", "Show a row of data"}, {DATA, "", "train-images-idx3-ubyte"},
      {TYPE, "Number of the row", "5"});
DEEDS(weights, {WAY, "", "Weights"});
DEEDS(weights_all, {WAY, "", "Weights"}, {TICK, "All of it", ""}, {TYPE, "Save to", "weights.csv"});
DEEDS(params, {WAY, "", "Parameters"}, {TICK, "With explanations", ""});

static const look number_looks[] = {
    {"a", trace_given, "-m @a trace 0.5 -1.25 --target -0.5", "[0.5,-1.25]", BOTH, NULL},
    {"a", trace_all, "-m @a trace 0.5 -1.25 --target 0.75 --lr 0.01 --optimizer adam --full --explain --ascii "
     "--verbose --out %/trace.json", "[0.5,-1.25]", BOTH, "trace.json"},
    {"a", trace_row, "-m @a trace --data %/day1.csv --sample 3 --out %/bare.json --no-weights",
     "\"%/day1.csv\"", BOTH, "bare.json"},
    {"a", grad_given, "-m @a gradcheck 0.5 -1.25 --target 0.75 --explain", "[0.5,-1.25]", BOTH, NULL},
    {"d", grad_class, "-m @d gradcheck --data %/train-images-idx3-ubyte --sample 2",
     "\"%/train-images-idx3-ubyte\"", BOTH, NULL},
    {"a", rank, "-m @a show importance --data %/day1.csv", "\"%/day1.csv\"", BOTH, NULL},
    {"a", rank_groups, "-m @a show importance --data %/day1.csv --sample 40 --seed 11 --groups 'first=a;all=a,b' "
     "--repeats 3 --explain", "\"%/day1.csv\"", BOTH, NULL},
    {"a", row, "-m @a show sample 5 --data %/day1.csv", "\"%/day1.csv\"", BOTH, NULL},
    {"d", row_window, "-m @d show sample 5 --data %/train-images-idx3-ubyte", "\"%/train-images-idx3-ubyte\"", BOTH,
     NULL},
    {"a", weights, "-m @a show weights", "null", BOTH, NULL},
    {"d", weights_all, "-m @d show weights --full --out %/weights.csv", "null", BOTH, "weights.csv"},
    {"d", params, "-m @d show params --explain", "null", BOTH, NULL},
    {"a", step_here, "-m @a step 0.5 -1.25 --target 0.75 -o %/stepped.nmz", "[0.5,-1.25]", HERE, "stepped.nmz"},
    {"a", step_there, "-m @a step 0.5 -1.25 --target 0.75 --lr 0.1", "[0.5,-1.25]", THERE, NULL},
};

/* ------------------------------------------------------------- images */

MODEL(filter, "1x4x4", "3:conv:k=2:relu", "10:softmax");
static const made image_models[] = {{"c", filter, "train-images-idx3-ubyte"}};
DEEDS(filters, {WAY, "", "Filters"});
DEEDS(trace_image, {WAY, "", "Trace a sample"}, {DATA, "", "train-images-idx3-ubyte"}, {TYPE, "Number of the row", "4"},
      {TYPE, "Channel, row and column", "2,1,3"}, {TICK, "Show each value, too", ""});
static const look image_looks[] = {
    {"c", filters, "-m @c show filters", "null", BOTH, NULL},
    {"c", trace_image, "-m @c trace --data %/train-images-idx3-ubyte --sample 4 --at 2,1,3 --verbose",
     "\"%/train-images-idx3-ubyte\"", BOTH, NULL},
    {"c", params, "-m @c show params --explain", "null", BOTH, NULL},
};

/* --------------------------------------------------- texts, in recurrent models */

MODEL(gru, "text", "16", "8:embed", "8:gru", "96:out");
MODEL(lstm, "text", "16", "8:embed", "6:lstm", "6:lstm", "96:out");
static const made recurrent_models[] = {{"g", gru, "rain.txt"}, {"l", lstm, NULL}};
DEEDS(gates_own, {WAY, "", "Gates"});
DEEDS(gates_text, {WAY, "", "Gates"}, {GIVEN, "", "The \"rain\"\nin Spain \\ fell"}, {TICK, "All of it", ""},
      {TICK, "With explanations", ""});
DEEDS(gates_file, {WAY, "", "Gates"}, {DATA, "", "rain.txt"}, {TYPE, "Begin after so many characters", "10"},
      {TYPE, "Only so many characters", "300"}, {TICK, "Only plain characters", ""});
DEEDS(trace_text, {WAY, "", "Trace a sample"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the unit", "2"},
      {TICK, "With explanations", ""});
DEEDS(trace_layer, {WAY, "", "Trace a sample"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the layer", "2"},
      {TICK, "All of it", ""});
DEEDS(grad_text, {WAY, "", "Check its gradients"}, {GIVEN, "", "The rain"});
DEEDS(trace_sequence, {WAY, "", "Trace a sample"}, {DATA, "", "rain.txt"}, {TYPE, "Number of the row", "2"});
DEEDS(vocab, {WAY, "", "Vocabulary"});
DEEDS(vocab_all, {WAY, "", "Vocabulary"}, {TICK, "All of it", ""}, {TICK, "Only plain characters", ""});
DEEDS(both, {WAY, "", "Compare what models remember"}, {GIVEN, "", "The rain in Spain"},
      {TYPE, "Models to compare it with, one in each line", "lab.l"}, {TICK, "With explanations", ""});
/* (B1: 7 models, past the 6 that Lab compared; and 30, past Z: the program letters them A..Z, AA..AD) */
DEEDS(seven, {WAY, "", "Compare what models remember"}, {GIVEN, "", "The rain"},
      {TYPE, "Models to compare it with, one in each line", "lab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l"});
DEEDS(thirty, {WAY, "", "Compare what models remember"}, {GIVEN, "", "The rain"},
      {TYPE, "Models to compare it with, one in each line",
       "lab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l\nlab.l"});
#define L_6 "lab.l lab.l lab.l lab.l lab.l lab.l"
static const look recurrent_looks[] = {
    {"g", gates_own, "-m @g show gates", "null", BOTH, NULL},
    {"g", gates_text, "-m @g show gates --text 'The \"rain\"\\nin Spain \\\\ fell' --full --explain",
     "\"The \\\"rain\\\"\\nin Spain \\\\ fell\"", BOTH, NULL},
    {"l", gates_file, "-m @l show gates --data %/rain.txt --from 10 --chars 300 --ascii", "\"%/rain.txt\"", BOTH, NULL},
    {"l", gates_text, "-m @l show gates --text 'The \"rain\"\\nin Spain \\\\ fell' --full --explain",
     "\"The \\\"rain\\\"\\nin Spain \\\\ fell\"", BOTH, NULL},
    {"g", trace_text, "-m @g trace --text 'The rain' --unit 2 --explain", "\"The rain\"", BOTH, NULL},
    {"l", trace_layer, "-m @l trace --text 'The rain' --layer 2 --full", "\"The rain\"", BOTH, NULL},
    {"g", trace_sequence, "-m @g trace --data %/rain.txt --sample 2", "\"%/rain.txt\"", BOTH, NULL},
    {"g", grad_text, "-m @g gradcheck --text 'The rain'", "\"The rain\"", BOTH, NULL},
    {"g", vocab, "-m @g show vocab", "null", BOTH, NULL},
    {"g", vocab_all, "-m @g show vocab --full --ascii", "null", BOTH, NULL},
    {"g", both, "compare @g lab.l --text 'The rain in Spain' --explain", "\"The rain in Spain\"", THERE, NULL},
    {"g", seven, "compare @g " L_6 " --text 'The rain'", "\"The rain\"", THERE, NULL},
    {"g", thirty, "compare @g " L_6 " " L_6 " " L_6 " " L_6 " lab.l lab.l lab.l lab.l lab.l --text 'The rain'",
     "\"The rain\"", THERE, NULL},
};

/* ----------------------------------------------------------- attention */

MODEL(former, "text", "16", "8:embed", "8:heads=2", "8:heads=2", "96:out");
static const made attention_models[] = {{"t", former, "rain.txt"}, {"g", gru, NULL}};
DEEDS(attention_own, {WAY, "", "Attention"});
DEEDS(attention_text, {WAY, "", "Attention"}, {GIVEN, "", "The rain in Spain"}, {TYPE, "Number of the layer", "2"},
      {TYPE, "Number of the head", "2"}, {TICK, "All of it", ""}, {TICK, "Only plain characters", ""},
      {TICK, "With explanations", ""});
DEEDS(trace_head, {WAY, "", "Trace a sample"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the layer", "2"},
      {TYPE, "Number of the head", "1"}, {TYPE, "Position in the text, from 0 on", "3"});
static const look attention_looks[] = {
    {"t", attention_own, "-m @t show attention", "null", BOTH, NULL},
    {"t", attention_text, "-m @t show attention --text 'The rain in Spain' --layer 2 --head 2 --full --explain --ascii",
     "\"The rain in Spain\"", BOTH, NULL},
    {"t", trace_head, "-m @t trace --text 'The rain' --layer 2 --head 1 --pos 3", "\"The rain\"", BOTH, NULL},
    {"t", grad_text, "-m @t gradcheck --text 'The rain'", "\"The rain\"", BOTH, NULL},
    {"t", params, "-m @t show params --explain", "null", BOTH, NULL},
};

/* ------------------------------------------------------ other kinds of text */

MODEL(about, "join( image 1x4x4 8:patch:k=2 + text 8 8:embed )", "8:gru", "96:out");
static const char *const checkpoint[] = {"import", "tiny-gpt2", NULL};
static const made other_models[] = {{"j", about, NULL}, {"p", checkpoint, NULL}, {"g", gru, NULL}, {"t", former, NULL}};
DEEDS(trace_image_text, {WAY, "", "Trace a sample"}, {GIVEN, "", "a red one"},
      {TYPE, "Image that it reads", "small.png"});
DEEDS(attention_tokens, {WAY, "", "Attention"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the head", "2"},
      {TICK, "All of it", ""});
DEEDS(trace_tokens, {WAY, "", "Trace a sample"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the head", "1"},
      {TYPE, "Position in the text, from 0 on", "3"});
DEEDS(vocab_tokens, {WAY, "", "Vocabulary"});
DEEDS(both_here, {WAY, "", "Compare what models remember"}, {DATA, "", "rain.txt"},
      {TYPE, "Only so many characters", "15"}, {TYPE, "Models to compare it with, one in each line", "%/lab.t.nmz"},
      {TICK, "All of it", ""}, {TICK, "Only plain characters", ""});
DEEDS(both_there, {WAY, "", "Compare what models remember"}, {DATA, "", "rain.txt"},
      {TYPE, "Only so many characters", "15"}, {TYPE, "Models to compare it with, one in each line", "lab.t"},
      {TICK, "All of it", ""}, {TICK, "Only plain characters", ""});
static const look other_looks[] = {
    {"j", trace_image_text, "-m @j trace --text 'a red one' --image %/small.png", "\"a red one\"", BOTH, NULL},
    {"j", params, "-m @j show params --explain", "null", BOTH, NULL},
    {"j", weights, "-m @j show weights", "null", BOTH, NULL},
    {"p", vocab_tokens, "-m @p show vocab", "null", BOTH, NULL},
    {"p", vocab_all, "-m @p show vocab --full --ascii", "null", BOTH, NULL},
    {"p", weights, "-m @p show weights", "null", BOTH, NULL},
    {"p", attention_tokens, "-m @p show attention --text 'The rain' --head 2 --full", "\"The rain\"", BOTH, NULL},
    {"p", trace_tokens, "-m @p trace --text 'The rain' --head 1 --pos 3", "\"The rain\"", BOTH, NULL},
    {"g", both_here, "compare @g %/lab.t.nmz --data %/rain.txt --chars 15 --full --ascii", "\"%/rain.txt\"", HERE,
     NULL},
    {"g", both_there, "compare @g @t --data %/rain.txt --chars 15 --full --ascii", "\"%/rain.txt\"", THERE, NULL},
};

/* the models of the scenarios that have no looks */
static const made wrong_models[] = {{"a", small, NULL}, {"c", filter, NULL}, {"g", gru, NULL}};

#define GROUP(name, models, looks) \
    {name, models, looks, COUNT(models), COUNT(looks)}, {name "-there", models, looks, COUNT(models), COUNT(looks)}
static const group groups[] = {
    GROUP("numbers", number_models, number_looks),
    GROUP("images", image_models, image_looks),
    GROUP("recurrent", recurrent_models, recurrent_looks),
    GROUP("attention", attention_models, attention_looks),
    GROUP("others", other_models, other_looks),
    {"wrong", wrong_models, NULL, COUNT(wrong_models), 0},
    {"wrong-there", wrong_models, NULL, COUNT(wrong_models), 0},
    {"reader-there", wrong_models, NULL, 1, 0},
    {"stop", wrong_models, NULL, 1, 0},
};

/* -------------------------------------------------------------- the models */

static const group *now;
static int is_there, in_many;
static const char *scenario_name;

/* `args` of the neuromz program, for the model: in the project, or its file */
static void tell(const char *name, const char *const *more, const char *output) {
    const char *args[24] = {cli_program};
    char model[1024], file[40];
    size_t i = 1;
    snprintf(file, sizeof file, is_there ? "lab.%s" : "lab.%s.nmz", name);
    in_dir(model, sizeof model, file);
    if (!output) {
        args[i++] = "-m";
        args[i++] = is_there ? file : model;
    }
    while (*more) args[i++] = in_test_folder(*more++);
    if (output) {
        args[i++] = "-o";
        args[i++] = model;
    }
    args[i] = NULL;
    if (is_there) run_in_music(args + 1);
    else cli_run(args);
}

static void import_checkpoint(const char *name) {
    char folder[1024], file[1024];
    const char *const there[] = {"import", folder, "--name", name, NULL};
    const char *const here[] = {cli_program, "import", folder, "-o", file, NULL};
    write_checkpoint();
    in_dir(folder, sizeof folder, "tiny-gpt2");
    in_dir(file, sizeof file, name);
    SDL_strlcat(file, ".nmz", sizeof file);
    if (is_there) run_in_music(there);
    else cli_run(here);
}

/* small.png: 4 x 4, as the models here read it */
static void write_small_image(void) {
    char path[1024];
    int i;
    SDL_Surface *s = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGB24);
    for (i = 0; i < 16; i++) {
        Uint8 gray = (Uint8)(i * 15);
        SDL_WriteSurfacePixel(s, i % 4, i / 4, gray, gray, gray, 255);
    }
    in_dir(path, sizeof path, "small.png");
    CHECK(SDL_SavePNG(s, path));
    SDL_DestroySurface(s);
}

static void with_group(void) {
    size_t i;
    for (now = groups; strcmp(now->scenario, scenario_name);) now++;
    is_there = strstr(scenario_name, "-there") != NULL;
    gpu.max_epochs = 100000;
    if (is_there) with_server();
    else with_local();
    if (is_there) write_file("client.state", "gpu = music\n");
    with_files();
    write_small_image();
    if (in_many) write_table("many.csv", 100000, 0);
    if (in_many) write_file("groups.txt", "# two of them\nfirst=a\n  second=b\n\n");
    for (i = 0; i < now->model_count; i++) {
        const made *m = &now->models[i];
        const char *args[20] = {"new"};
        char name[40];
        size_t k = 0;
        snprintf(name, sizeof name, "lab.%s", m->name);
        while (m->args[k]) args[k + 1] = m->args[k], k++;
        if (m->args == checkpoint) import_checkpoint(name);
        else if (is_there) make_model(name, m->args);
        else tell(m->name, args, "");
        if (m->trained) {
            char path[1024], file[1024]; /* (a file is trained into the one that is named) */
            const char *const train[] = {"train", path, "--epochs", "2", is_there ? NULL : "-o", file, NULL};
            snprintf(name, sizeof name, "lab.%s.nmz", m->name);
            in_dir(path, sizeof path, m->trained);
            in_dir(file, sizeof file, name);
            tell(m->name, train, NULL);
        }
    }
}

static void open_first(void) {
    char folder[1024], name[40];
    snprintf(name, sizeof name, "lab.%s", now->models[0].name);
    if (is_there) {
        lab_app_open_model(app, name);
        return;
    }
    in_dir(folder, sizeof folder, "");
    folder[strlen(folder) - 1] = '\0';
    lab_app_open_file(app, folder, name);
}
static int is_model(void) { return is_laid_out(app->models.one.known); }
static void open_page(void) { activate(app->models.one.actions[LAB_MODEL_RUN], SDLK_RETURN); }
static int is_page(void) { return app->pages.current == LAB_PAGE_RUN && is_checked(); }

/* --------------------------------------------------------------- each of them */

/* the command as this scenario has it; valid until the next call */
static const char *whole_command(const char *text, const char *copy) {
    static char out[3000];
    char folder[1024], *to = out + sprintf(out, "neuromz ");
    in_dir(folder, sizeof folder, "");
    for (; *text; text++) {
        const size_t room = sizeof out - (size_t)(to - out);
        if (*text == '%' && text[1] == '/') to += snprintf(to, room, "%s", folder), text++;
        else if (*text == '@') {
            size_t n = strcspn(++text, " ");
            to += snprintf(to, room, "%slab.%.*s%s", is_there ? "" : folder, copy ? 0 : (int)n, text,
                           is_there ? "" : ".nmz");
            if (copy) to += snprintf(to, room, "%s", copy);
            text += n - 1;
        } else *to++ = *text;
    }
    *to = '\0';
    return out;
}

/* How long it took is another time; and the server's address is not in Lab. */
static char *normal(const char *text) {
    char *out = malloc(2 * strlen(text) + 1), *to = out, address[40];
    snprintf(address, sizeof address, "server 127.0.0.1:%d", gpu.port);
    while (*text) {
        size_t number = strspn(text, "0123456789."), n = number;
        if (!strncmp(text, "=> server ", 10) || !strncmp(text, "Using model ", 12) || /* (where the model is) */
            !strncmp(text, "(model lab.", 11) || !strncmp(text, "(computed on ", 13)) {
            text += strcspn(text, "\n") + 1;
            continue;
        }
        if (!strncmp(text, address, strlen(address)) || !strncmp(text, address + 7, strlen(address + 7))) {
            to += sprintf(to, "the server");
            text += *text == 's' ? strlen(address) : strlen(address + 7);
            continue;
        }
        if (text[n] == ' ') n++;
        if (number && (!strncmp(text + n, "ms", 2) || (text[n] == 's' && !SDL_isalpha(text[n + 1])))) {
            *to++ = '#';
            text += n;
            continue;
        }
        if (!number) *to++ = *text++;
        else {
            memcpy(to, text, number);
            to += number;
            text += number;
        }
    }
    while (to > out && to[-1] == '\n') to--;
    *to = '\0';
    return out;
}

static size_t at_look;
static int phase;
static char from_lab[4096];
static void *file_before;
static size_t file_size;

static const look *this_look(void) { return &now->looks[at_look]; }

static void choose_model(const char *name) {
    static char path[1024]; /* (what is typed is read later) */
    char file[40];
    snprintf(file, sizeof file, is_there ? "lab.%s" : "lab.%s.nmz", name);
    in_dir(path, sizeof path, file);
    if (is_there && strcmp(lab_or_none(page()->subject.chosen), file)) choose_in(page()->subject.model.control, file);
    if (!is_there) write_in(page()->subject.file.control, path);
}
static int is_chosen(const char *name) {
    char file[40];
    snprintf(file, sizeof file, is_there ? "lab.%s" : "lab.%s.nmz", name);
    return page()->subject.knows_model && is_checked() && strstr(lab_or_none(page()->subject.current), file) != NULL;
}

/* the first line that is another one, and all of both */
static void show_difference(const char *command, const char *ours, const char *theirs) {
    size_t i = 0, start;
    while (ours[i] && ours[i] == theirs[i]) i++;
    for (start = i; start && ours[start - 1] != '\n';) start--;
    fprintf(stderr, "=== %s\n  Lab:         %.*s\n  the program: %.*s\n", command, (int)strcspn(ours + start, "\n"),
            ours + start, (int)strcspn(theirs + start, "\n"), theirs + start);
    printf("=== %s\n--- Lab:\n%s\n--- the program:\n%s\n", command, ours, theirs);
}

/* The card has the text of the program for the same command. */
static void compare_text(const look *l) {
    char command[4200], path[1024], *ours, *theirs;
    const char *said;
    int code = -1;
    const int is_step = is_there && l->deeds[0].value == step_there[0].value; /* (the model is another one now) */
    snprintf(command, sizeof command, "%s 2>/dev/null", is_step ? whole_command(l->command, "twin") : from_lab);
    if (l->file) {
        in_dir(path, sizeof path, l->file);
        file_before = SDL_LoadFile(path, &file_size);
        CHECK(file_before && file_size > 0);
        SDL_RemovePath(path);
    }
    CHECK(last()->text != NULL);
    ours = normal(lab_text_of(&last()->written));
    said = in_shell(command, &code);
    CHECK(code == 0);
    theirs = normal(said);
    CHECK(strlen(ours) > 40 || !strcmp(ours, theirs));
    if (strcmp(ours, theirs)) {
        show_difference(command, ours, theirs);
        CHECK(!"the program writes the same");
    }
    free(ours);
    free(theirs);
    if (l->file) {
        size_t size = 0;
        void *after = SDL_LoadFile(path, &size);
        if (!after || size != file_size || memcmp(after, file_before, size)) { /* (to look at, beside the other) */
            SDL_strlcat(path, ".lab", sizeof path);
            SDL_SaveFile(path, file_before, file_size);
            CHECK(!"the program writes the same file");
        }
        SDL_free(after);
        SDL_free(file_before);
    }
}

/* Its JSON has the command, what went through the model, and all of the text. */
static void compare_json(const look *l) {
    char *text = SDL_GetClipboardText(), wanted[2048], folder[1024];
    json *all = json_read(text), *input;
    const json *one = json_at(all, 0), *output = json_get(one, "output"), *given = json_get(one, "input");
    size_t i;
    in_dir(folder, sizeof folder, "");
    snprintf(wanted, sizeof wanted, "%s", with(l->input, "%/", folder));
    input = json_read(wanted);
    CHECK(one && output && given && input && given->kind == input->kind && given->count == input->count);
    if (given && input && input->text) CHECK(same_text(json_text(given), json_text(input)));
    for (i = 0; given && input && i < input->count; i++)
        CHECK(!strcmp(json_text(json_at(given, i)), json_text(json_at(input, i))));
    CHECK(strstr(from_lab, json_text(json_get(one, "mode"))) != NULL && json_get(one, "seed"));
    CHECK(same_text(json_text(json_get(one, "command")), from_lab));
    CHECK(output && !strncmp(json_text(output), lab_text_of(&last()->written), strlen(json_text(output))));
    if (at_look < 2) printf("%s\n", text);
    json_free(input);
    json_free(all);
    SDL_free(text);
}

static int is_each_seen(void) {
    const look *l = this_look();
    if (at_look == now->look_count) return 1;
    if (l->where == (is_there ? HERE : THERE)) {
        at_look++;
        return 0;
    }
    switch (phase) {
    case 0:
        clear_form();
        choose_model(l->model);
        break;
    case 1:
        if (!is_chosen(l->model)) return 0;
        start_deeds(l->deeds);
        break;
    case 2:
        if (!is_done()) return 0;
        if (!may_run()) fprintf(stderr, "  %s: %s\n", l->command, texts(page()->outcome));
        CHECK(may_run());
        copy_command();
        break;
    case 3:
        if (!is_text_copied()) return 0;
        snprintf(from_lab, sizeof from_lab, "%s", copied);
        CHECK(same_text(from_lab, whole_command(l->command, NULL)));
        press_run();
        break;
    case 4:
        if (!is_over()) return 0;
        if (!has(page()->outcome, "Done")) fprintf(stderr, "  %s\n  %s\n", from_lab, texts(last()->card.panel));
        CHECK(has(page()->outcome, "Done"));
        if (!last()->text) {
            at_look++; /* (what is wrong is said) */
            phase = 0;
            return 0;
        }
        compare_text(l);
        SDL_SetClipboardText("");
        activate(button_of(last()->card.head, "Copy"), SDLK_RETURN);
        break;
    default:
        if (page()->results.is_exporting || !has(page()->outcome, "copied")) return 0;
        compare_json(l);
        phase = -1;
        at_look++;
    }
    phase++;
    return 0;
}

/* ------------------------------------------------------------ what is wrong */

DEEDS(no_target, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 1"});
DEEDS(no_sample, {WAY, "", "Trace a sample"});
DEEDS(two_samples, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 1"}, {DATA, "", "day1.csv"},
      {TYPE, "Number of the row", "2"}, {TYPE, "What it shall answer", "1"});
DEEDS(bad_target, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 1"}, {TYPE, "What it shall answer", "x"});
DEEDS(bad_training, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 1"}, {TYPE, "What it shall answer", "1"},
      {TYPE, "Options of the training", "--lr fast"});
DEEDS(bad_word, {WAY, "", "Trace a sample"}, {GIVEN, "", "0.5 1"}, {TYPE, "What it shall answer", "1"},
      {TYPE, "Options of the training", "fast"});
DEEDS(bad_at, {WAY, "", "Trace a sample"}, {DATA, "", "train-images-idx3-ubyte"}, {TYPE, "Number of the row", "2"},
      {TYPE, "Channel, row and column", "1,2"});
DEEDS(no_rank_data, {WAY, "", "Rank its inputs"});
DEEDS(no_group_file, {WAY, "", "Rank its inputs"}, {DATA, "", "day1.csv"}, {TYPE, "Groups of inputs", "@nowhere.txt"});
DEEDS(bad_repeats, {WAY, "", "Rank its inputs"}, {DATA, "", "day1.csv"}, {TYPE, "Shuffles of each group", "0"});
DEEDS(few_drawn, {WAY, "", "Rank its inputs"}, {DATA, "", "day1.csv"}, {TYPE, "Only so many rows, at random", "1"});
DEEDS(no_row, {WAY, "", "Show a row of data"}, {DATA, "", "day1.csv"});
DEEDS(no_csv, {WAY, "", "Weights"}, {TYPE, "Save to", "weights.txt"});
DEEDS(short_text, {WAY, "", "Trace a sample"});
DEEDS(bad_unit, {WAY, "", "Trace a sample"}, {GIVEN, "", "The rain"}, {TYPE, "Number of the unit", "0"});
DEEDS(two_long, {WAY, "", "Gates"}, {GIVEN, "", "The rain"}, {DATA, "", "rain.txt"});
DEEDS(few_chars, {WAY, "", "Gates"}, {DATA, "", "rain.txt"}, {TYPE, "Only so many characters", "1"});
DEEDS(no_compared, {WAY, "", "Compare what models remember"});
static const mistake mistakes[] = {
    {"a", no_target, "What it shall answer", "Say what the model shall answer", 0},
    {"a", no_sample, "given", "Write the 2 numbers that the model reads, or choose a row of data", 0},
    {"a", two_samples, "Number of the row", "The sample is given above already", 1}, /* (the program takes the row) */
    {"a", bad_target, "What it shall answer", "", 0},
    {"a", bad_training, "Options of the training", "", 0},
    {"a", bad_word, "Options of the training", "", 0},
    {"c", bad_at, "Channel, row and column", "", 0},
    {"a", no_rank_data, "data", "", 0},
    {"a", no_group_file, "Groups of inputs", "There is no file nowhere.txt", 0},
    {"a", bad_repeats, "Shuffles of each group", "It needs a whole number, 1 or more, not '0'",
     1}, /* (the program refuses it on this computer; with a server it reads it as the usual number) */
    {"a", few_drawn, "Only so many rows, at random", "It needs a whole number of rows, 2 or more", 0},
    {"a", no_row, "Number of the row", "Say which row it is", 1}, /* (without it, it is another view) */
    {"a", no_csv, "Save to", "The weights are written as a CSV", 0},
    {"g", short_text, "given", "Write a text of two characters or more", 0},
    {"g", bad_unit, "Number of the unit", "It needs the number of a unit", 0},
    {"g", two_long, "data", "The text is given above already", 1}, /* (the program takes the text) */
    {"g", few_chars, "Only so many characters", "It needs a whole number of characters, 2 or more", 0},
    {"g", no_compared, "given", "Write a text that all of them read", 0},
};
static size_t at_mistake;

static int are_all_wrong(void) {
    const mistake *m = &mistakes[at_mistake];
    int code = 0;
    if (at_mistake == COUNT(mistakes)) return 1;
    switch (phase) {
    case 0:
        clear_form();
        if (at_mistake && !strcmp(mistakes[at_mistake - 1].model, m->model)) click(page()->radios[LAB_WAY_PARAMS]);
        else choose_model(m->model);
        break;
    case 1:
        if (!is_chosen(m->model)) return 0;
        start_deeds(m->deeds);
        break;
    case 2:
        if (!is_done()) return 0;
        printf("%s: %s\n", m->field, said_beside(m->field));
        if (may_run() || !*said_beside(m->field) || !strstr(said_beside(m->field), m->why)) {
            fprintf(stderr, "  mistake %d, beside \"%s\": \"%s\"; %s\n", (int)at_mistake, m->field,
                    said_beside(m->field), texts(page()->outcome));
            CHECK(!"the mistake is said where it is");
        }
        copy_command();
        break;
    default:
        if (!is_text_copied()) return 0;
        if (!m->is_only_here) {
            const char *said = in_shell(copied, &code);
            if (!code) fprintf(stderr, "  %s\n  the program says: %s\n", copied, said);
            CHECK(code != 0);
        }
        phase = -1;
        at_mistake++;
    }
    phase++;
    return 0;
}

/* --------------------------------------------------------------- a reader */

/* The project of another user, that this one only reads. */
static void with_reader(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_group();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
}
static void try_step(void) {
    CHECK(!strcmp(app->status->role, "reader"));
    start_deeds(step_there);
}
static void at_no_step(void) {
    CHECK(!may_run() && strstr(said_beside("Model"), "Your role in this project only reads"));
    clear_form();
    start_deeds(trace_all);
}
static void run_trace(void) {
    CHECK(may_run());
    press_run();
}
static void at_trace(void) {
    CHECK(has(page()->outcome, "Done") && strstr(lab_text_of(&last()->written), "TRACE for one sample"));
    clear_form();
    start_deeds(rank);
}
static void at_no_rank(void) {
    CHECK(!may_run() && strstr(said_beside("data"), "so no file can be sent"));
    close_window();
}

/* ------------------------------------------------------ groups of a file, and a stop */

DEEDS(rank_long, {WAY, "", "Rank its inputs"}, {DATA, "", "many.csv"}, {TYPE, "Groups of inputs", "@%/groups.txt"},
      {TYPE, "Shuffles of each group", "40"});
static void with_many_rows(void) {
    in_many = 1;
    with_group();
}
static void rank_many(void) { start_deeds(rank_long); }
static int is_second_group(void) { /* (one group has 40 passes) */
    const char *at = is_running() ? strstr(texts(last()->busy), "pass ") : NULL;
    const int pass = at ? atoi(at + 5) : 0;
    return pass > 40 && pass < 70;
}
static void press_stop(void) {
    CHECK(in_window(page()->stop));
    activate(page()->stop, SDLK_RETURN);
}
/* The group that was ready is ranked, and that one alone. */
static void at_stopped(void) {
    const char *text = lab_text_of(&last()->written);
    printf("%s\n", text);
    CHECK(has(page()->outcome, "Stopped") && !strncmp(text, "Stopped after 1 of 2 group(s)", 29));
    CHECK(strstr(text, "2 group(s)") && strstr(text, "first") && !strstr(text, "second "));
    close_window();
}

int main(int argc, char **argv) {
#define LOOKS(name) \
    {name, with_group, LONG_MS, LONG_MS, \
     {{connected, open_first}, {is_model, open_page}, {is_page, clear_form}, {is_each_seen, close_window}}}
    static const scenario scenarios[] = {
        LOOKS("numbers"), LOOKS("numbers-there"), LOOKS("images"), LOOKS("images-there"), LOOKS("recurrent"),
        LOOKS("recurrent-there"), LOOKS("attention"), LOOKS("attention-there"), LOOKS("others"), LOOKS("others-there"),
        {"wrong", with_group, LONG_MS, LONG_MS,
         {{connected, open_first}, {is_model, open_page}, {is_page, clear_form}, {are_all_wrong, close_window}}},
        {"wrong-there", with_group, LONG_MS, LONG_MS,
         {{connected, open_first}, {is_model, open_page}, {is_page, clear_form}, {are_all_wrong, close_window}}},
        {"reader-there", with_reader, LONG_MS, LONG_MS,
         {{connected, open_first}, {is_model, open_page}, {is_page, try_step}, {is_done, at_no_step},
          {is_done, run_trace}, {is_over, at_trace}, {is_done, at_no_rank}}},
        {"stop", with_many_rows, LONG_MS, LONG_MS,
         {{connected, open_first}, {is_model, open_page}, {is_page, rank_many}, {is_done, run_trace},
          {is_second_group, press_stop}, {is_over, at_stopped}}},
    };
    int code;
    scenario_name = argc > 1 ? argv[1] : "";
    code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
