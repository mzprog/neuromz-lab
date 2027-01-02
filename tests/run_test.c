/* run_test.c — the Run page against the neuromz program: a model is run in every way that the program has, with the
 * mouse and the keyboard; the program is given the command that the page shows. Then both have written the same text,
 * numbers, figures and images. What is wrong is said beside the field, and the program refuses it, too.
 *
 *   run_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR        (see run_scenario) */
#include "backend/jsonread.h"
#include "runpage.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 60000
#define ANN_TOKEN "lab-test-token-of-ann-0123456789"

/* ------------------------------------------------------ a run of every kind */

typedef struct example {
    const char *scenario;
    const char *const *model; /* what `new` gets for it */
    const deed *deeds;
    const char *command;      /* that the page shows then; "%/" is the test's folder */
    const char *files[3];     /* that it writes, in the test's folder */
    const char *shows;        /* among what its card shows */
    const char *json;         /* what its JSON has between the mode and the command, without the space around that */
} example;

MODEL(small, "2", "4", "1");
MODEL(pairs, "2", "4", "2");
MODEL(wide, "2", "4", "700"); /* (its line of outputs has more than 5,000 characters: Lab had 4,000) */
MODEL(writer, "text", "16", "8:embed", "8:gru", "96:out", "--length", "50", "--temperature", "0.9");
MODEL(about, "join( image 1x4x4 8:patch:k=2 + text 8 8:embed )", "8:gru", "96:out", "--length", "30");
MODEL(talker, "text", "32", "8:embed", "8:gru", "99:out", "--vocab", "letters.txt", "--length", "24",
      "--chat-user", "User: ", "--chat-agent", "Agent: ");
MODEL(letters, "text", "16", "8:embed", "8:gru", "99:out", "--vocab", "letters.txt");
MODEL(digits, "1x4x4", "4:relu", "10:softmax");
MODEL(denoiser, "1x2x2", "res( 2:conv:k=1 1:conv:k=1 )", "1:out");
MODEL(drawer, "join( text 8 8:embed + image 1x4x4 8:patch:k=2 )", "8:attn=full", "1:unpatch:k=2", "1:out",
      "--diffusion");

DEEDS(write_deeds, {GIVEN, "", "it's a \\ line\nand \"one\" more"}, {TYPE, "Length", "80"},
      {TYPE, "Temperature", "1.1"},
      {TYPE, "Only the k likeliest", "50"}, {TYPE, "Only up to probability", "0.95"},
      {TYPE, "Repetition penalty", "1.2"}, {TYPE, "Seed", "7"},
      {TYPE, "Sees so much at once, or a collection", "12"},
      {CHOOSE, "Ends at", "this text"}, {MORE, "Ends at", "\\n\\n"},
      {TYPE, "Also ends at these texts, one in each line", "zzz\nq#q"}, {CHOOSE, "Device", "cpu"});
DEEDS(letters_deeds, {GIVEN, "", "é \"日\"\n\\😀"}, {TYPE, "Length", "40"}, {TYPE, "Seed", "2"});
DEEDS(several_deeds, {TYPE, "How many", "3"}, {TYPE, "Seed", "5"}, {TYPE, "Save to", "text-{n}.txt"},
      {TYPE, "Then run a command", "wc -c {out}"}, {TICK, "Without the given text", ""}, {GIVEN, "", "The rain"});
DEEDS(names_deeds, {TYPE, "How many", "4"}, {TYPE, "Seed", "5"}, {TYPE, "Length", "12"});
DEEDS(about_deeds, {TYPE, "Image that it reads", "picture-3.png"}, {TICK, "Resize the images", ""},
      {TYPE, "Seed", "2"}, {TYPE, "Length", "6"});
DEEDS(draw_deeds, {GIVEN, "", "a red"}, {TYPE, "Steps", "5"}, {TYPE, "Guidance by the text", "2.5"},
      {TYPE, "Seed", "4"}, {TYPE, "How many", "2"}, {TYPE, "Save to", "drawn-{n}.png"});
DEEDS(image_deeds, {TYPE, "Image that it reads", "picture-3.png"}, {TICK, "Resize the images", ""},
      {TYPE, "Save to", "made.png"});
DEEDS(numbers_deeds, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5, -1.25"},
      {TYPE, "Keep the GPU after it", "5m"});
DEEDS(wide_deeds, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5, -1.25"});
DEEDS(classes_deeds, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0 1 0 1  0.5 1 0 1\n0 1 0 1  0 1 0 1"});
DEEDS(rows_deeds, {WAY, "", "Predict rows of numbers"}, {TYPE, "File with the rows", "rows.txt"});
DEEDS(sample_deeds, {WAY, "", "Predict one row of data"}, {DATA, "", "train-images-idx3-ubyte"},
      {TYPE, "Number of the row", "3"});
DEEDS(file_deeds, {WAY, "", "Predict all rows of data"}, {DATA, "", "day1.csv"}, {TYPE, "Only so many rows", "10"},
      {TYPE, "Input columns", "b,a"}, {TYPE, "Save to", "out.csv"}, {TYPE, "Tags, with commas", "try, two"});
DEEDS(dataset_deeds, {WAY, "", "Test it on data"}, {DATASET, "", "points"}, {TYPE, "Rows at once", "16"});
DEEDS(test_deeds, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"}, {TYPE, "Input columns", "b,a"},
      {TYPE, "Target columns", "y"});
DEEDS(table_deeds, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"}, {TYPE, "Save to", "rows.csv"});
DEEDS(digits_deeds, {WAY, "", "Test it on data"}, {DATA, "", "train-images-idx3-ubyte"});
DEEDS(noise_deeds, {WAY, "", "Test it on data"}, {DATA, "", "images.csv"}, {TICK, "Resize the images", ""},
      {TYPE, "Noise: sigma, 0 to 255", "25"}, {TYPE, "Seed", "9"});

static const example examples[] = {
    {"write", writer, write_deeds,
     "neuromz -m lab.a generate 'it'\"'\"'s a \\\\ line\\nand \"one\" more' --length 80 --temperature 1.1 --top-k 50 "
     "--top-p 0.95 --repetition-penalty 1.2 --seed 7 --context 12 --end '\\n\\n' --stop zzz --stop 'q#q' --device cpu",
     {NULL}, NULL,
     "\"input\": \"it's a \\\\ line\\nand \\\"one\\\" more\",\"length\": 80,\"temperature\": 1.1,\"top-k\": 50,"
     "\"top-p\": 0.95,\"repetition-penalty\": 1.2,\"context\": 12,\"end\": \"\\\\n\\\\n\",\"stop\": [\"zzz\","
     "\"q#q\"],\"device\": \"cpu\",\"seed\": 7"},
    {"letters", letters, letters_deeds, "neuromz -m lab.a generate 'é \"日\"\\n\\\\😀' --length 40 --seed 2",
     {NULL}, NULL,
     "\"input\": \"é \\\"日\\\"\\n\\\\😀\",\"length\": 40,\"seed\": 2"},
    {"several", writer, several_deeds,
     "neuromz -m lab.a generate 'The rain' --seed 5 --count 3 --continuation --out '%/text-{n}.txt' --run "
     "'wc -c {out}'", {"text-1.txt", "text-2.txt", "text-3.txt"}, "Wrote",
     "\"input\": \"The rain\",\"count\": 3,\"continuation\": true,\"out\": \"%/text-{n}.txt\","
     "\"run\": \"wc -c {out}\",\"seed\": 5"},
    {"names", writer, names_deeds, "neuromz -m lab.a generate --length 12 --seed 5 --count 4", {NULL}, NULL,
     "\"input\": \"\",\"length\": 12,\"count\": 4,\"seed\": 5"},
    {"about", about, about_deeds, "neuromz -m lab.a generate --image %/picture-3.png --resize --length 6 --seed 2",
     {NULL}, NULL,
     "\"input\": \"\",\"image\": \"%/picture-3.png\",\"resize\": true,\"length\": 6,\"seed\": 2"},
    {"draw", drawer, draw_deeds,
     "neuromz -m lab.a generate 'a red' --steps 5 --guidance 2.5 --seed 4 --count 2 --out '%/drawn-{n}.png'",
     {"drawn-1.png", "drawn-2.png"}, "Wrote",
     "\"input\": \"a red\",\"steps\": 5,\"guidance\": 2.5,\"count\": 2,\"out\": \"%/drawn-{n}.png\","
     "\"seed\": 4"},
    {"image", denoiser, image_deeds, "neuromz -m lab.a generate --image %/picture-3.png --resize --out %/made.png",
     {"made.png"}, "Wrote",
     "\"input\": \"%/picture-3.png\",\"image\": \"%/picture-3.png\",\"resize\": true,"
     "\"out\": \"%/made.png\",\"seed\": 1"},
    {"numbers", small, numbers_deeds, "neuromz -m lab.a predict 0.5 -1.25 --keep-alive 5m", {NULL}, NULL,
     "\"input\": [0.5,-1.25],\"keep-alive\": \"5m\",\"seed\": 1"},
    {"wide", wide, wide_deeds, "neuromz -m lab.a predict 0.5 -1.25", {NULL}, NULL,
     "\"input\": [0.5,-1.25],\"seed\": 1"},
    {"classes", digits, classes_deeds, "neuromz -m lab.a predict 0 1 0 1 0.5 1 0 1 0 1 0 1 0 1 0 1", {NULL}, NULL,
     "\"input\": [0,1,0,1,0.5,1,0,1,0,1,0,1,0,1,0,1],\"seed\": 1"},
    {"rows", pairs, rows_deeds, "neuromz -m lab.a predict --rows %/rows.txt", {NULL}, NULL,
     "\"input\": \"%/rows.txt\",\"rows\": \"%/rows.txt\",\"seed\": 1"},
    {"sample", digits, sample_deeds, "neuromz -m lab.a predict --data %/train-images-idx3-ubyte --sample 3", {NULL},
     NULL, "\"input\": \"%/train-images-idx3-ubyte\",\"data\": \"%/train-images-idx3-ubyte\",\"sample\": 3,"
     "\"seed\": 1"},
    {"file", small, file_deeds,
     "neuromz -m lab.a predict --data %/day1.csv --limit 10 --out %/out.csv --inputs b,a --tag try --tag two",
     {"out.csv"}, "predict -> ", /* (the program's words for the file that it wrote) */
     "\"input\": \"%/day1.csv\",\"data\": \"%/day1.csv\",\"limit\": 10,\"out\": \"%/out.csv\",\"inputs\": \"b,"
     "a\",\"tag\": [\"try\",\"two\"],\"seed\": 1"},
    {"dataset", small, dataset_deeds, "neuromz -m lab.a test points --batch 16", {NULL}, "Loss",
     "\"input\": \"points\",\"batch\": 16,\"seed\": 1"},
    {"test", small, test_deeds, "neuromz -m lab.a test %/day1.csv --inputs b,a --targets y", {NULL}, "Loss",
     "\"input\": \"%/day1.csv\",\"inputs\": \"b,a\",\"targets\": \"y\",\"seed\": 1"},
    {"table", small, table_deeds, "neuromz -m lab.a test %/day1.csv --out %/rows.csv", {"rows.csv"}, "Loss",
     "\"input\": \"%/day1.csv\",\"out\": \"%/rows.csv\",\"seed\": 1"},
    {"digits", digits, digits_deeds, "neuromz -m lab.a test %/train-images-idx3-ubyte", {NULL}, "Accuracy",
     "\"input\": \"%/train-images-idx3-ubyte\",\"seed\": 1"},
    {"noise", denoiser, noise_deeds, "neuromz -m lab.a test %/images.csv --noise 25 --resize --seed 9", {NULL}, "PSNR",
     "\"input\": \"%/images.csv\",\"noise\": 25,\"resize\": true,\"seed\": 9"},
};

static const example *now; /* the scenario's */
static const char *scenario_name;

static void with_music(void) {
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    write_file("client.state", "gpu = music\n");
    with_files();
}

/* a dataset on the server, `points`, and it is stopped */
static void with_points(void) {
    char path[1024], pattern[80], first[200];
    int count = 0;
    char **found;
    in_dir(path, sizeof path, "day1.csv");
    cli_in_music("datasets", "upload", path, NULL);
    in_dir(path, sizeof path, "gpu/datasets/.projects/music");
    snprintf(pattern, sizeof pattern, "day1*.data");
    found = SDL_GlobDirectory(path, pattern, 0, &count);
    CHECK(found && count == 1);
    snprintf(first, sizeof first, "%s", count ? found[0] : "");
    first[strlen(first) - (count ? strlen(".data") : 0)] = '\0';
    SDL_free(found);
    stop_server(&gpu);
    copy_dataset(first, "points");
}

static void with_example(void) {
    for (now = examples; strcmp(now->scenario, scenario_name);) now++;
    with_music();
    make_model("lab.a", now->model);
    if (strcmp(now->scenario, "dataset")) return;
    with_points();
    start_server(&gpu);
}

static const lab_model_view *model_view(void) { return &app->models.one; }
static void open_lab(void) { lab_app_open_model(app, "lab.a"); }
static int is_model(void) { return is_laid_out(model_view()->known); }
/* as a user does: the button of the model's page */
static void open_page(void) { activate(model_view()->actions[LAB_MODEL_RUN], SDLK_RETURN); }
static int is_page(void) { return app->pages.current == LAB_PAGE_RUN && is_checked(); }

static void do_example(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.a|›|Run"));
    start_deeds(now->deeds);
}

/* ------------------------------------------ what the user chooses in a dialog of the system */

static char chosen[1024]; /* a path; "": the dialog is closed */
static int dialogs;       /* that were opened */
#ifndef _WIN32
/* in the place of SDL's: no dialog opens */
void SDL_ShowFileDialogWithProperties(SDL_FileDialogType type, SDL_DialogFileCallback fn, void *user,
                                      SDL_PropertiesID props) {
    const char *const list[] = {*chosen ? chosen : NULL, NULL};
    (void)type, (void)props;
    dialogs++;
    fn(user, list, -1);
}
#endif
/* the folder "saved" */
static void folder_for_images(void) {
    in_dir(chosen, sizeof chosen, "saved");
    CHECK(SDL_CreateDirectory(chosen));
}

static char from_lab[4096], written[65536];
static void *before[3]; /* the files that Lab wrote */
static size_t sizes[3];

static void at_example(void) {
    CHECK(may_run());
    printf("%s\n", texts(page()->outcome));
    copy_command();
}
static void at_command(void) {
    char expected[2048], folder[1024];
    in_dir(folder, sizeof folder, "");
    snprintf(expected, sizeof expected, "%s", with(now->command, "%/", folder));
    CHECK(same_text(copied, expected));
    snprintf(from_lab, sizeof from_lab, "%s", copied);
    press_run();
}
/* what it wrote is copied, as a user does it */
static void copy_result(void) {
    if (last()->text) copy_text(last()->text);
    else SDL_SetClipboardText("-");
}

/* Every figure of the card is in what the program said. */
static void compare_figures(const nodis_node *n, const char *said) {
    const nodis_node *c;
    if (!strcmp(nodis_node_tag(n), "figure")) {
        const char *value = "";
        nodis_node_get_string(nodis_node_next_sibling(nodis_node_first_child((nodis_node *)n)), "text", &value);
        if (!*value || !strstr(said, value)) {
            fprintf(stderr, "  the figure \"%s\" is not in: %s\n", texts(n), said);
            CHECK(!"the program has the same figure");
        }
        return;
    }
    for (c = nodis_node_first_child((nodis_node *)n); c; c = nodis_node_next_sibling((nodis_node *)c))
        compare_figures(c, said);
}

/* The program is given the same command: it says and writes the same. */
static void at_result(void) {
    char path[1024];
    const char *said, *shown;
    int code = -1;
    size_t i;
    { /* (all of it: a line of outputs may be longer than `copied`) */
        char *text = SDL_GetClipboardText();
        snprintf(written, sizeof written, "%s", last()->text && text ? text : "");
        SDL_free(text);
    }
    shown = texts(last()->card.panel);
    printf("%s\n%s\n", shown, written);
    if (now->shows) CHECK(strstr(shown, now->shows) != NULL);
    if (!strcmp(now->scenario, "wide")) CHECK(strcspn(written, "\n") > 5000); /* (one line) */
    CHECK(has(page()->outcome, "Done") && has(last()->card.title, "lab.a · "));
    CHECK(is_laid_out(last()->card.panel) && (!last()->text || is_laid_out(last()->text)));
    for (i = 0; i < COUNT(now->files) && now->files[i]; i++) {
        in_dir(path, sizeof path, now->files[i]);
        before[i] = SDL_LoadFile(path, &sizes[i]);
        CHECK(before[i] && sizes[i] > 0);
        SDL_RemovePath(path);
    }
    said = in_shell(from_lab, &code);
    printf("--- the program:\n%s\n", said);
    CHECK(code == 0);
    if (*written && !strstr(said, written)) {
        fprintf(stderr, "  \"%s\"\n  is not in what the program says: \"%s\"\n", written, said);
        CHECK(!"the program writes the same");
    }
    CHECK(*written || now->shows);
    compare_figures(last()->card.panel, said);
    for (i = 0; i < COUNT(now->files) && now->files[i]; i++) {
        size_t size = 0;
        void *after;
        in_dir(path, sizeof path, now->files[i]);
        after = SDL_LoadFile(path, &size);
        CHECK(after && size == sizes[i] && !memcmp(after, before[i], size));
        SDL_free(after);
    }
    folder_for_images();
    SDL_SetClipboardText("");
    activate(button_of(last()->card.head, "Copy"), SDLK_RETURN);
}

/* The JSON without the space around what is in it. */
static const char *dense(const char *text) {
    static char out[65536];
    size_t n = 0;
    int in_string = 0;
    for (; *text && n + 1 < sizeof out; text++) {
        if (*text == '"') in_string = !in_string;
        if (in_string || !strchr(" \n", *text) || (*text == ' ' && text[-1] == ':')) out[n++] = *text;
        if (in_string && *text == '\\') out[n++] = *++text;
    }
    out[n] = '\0';
    return out;
}

static char clip[262144]; /* what was copied, all of it */
static int is_exported(const char *told) {
    char *text;
    if (page()->results.is_exporting || !has(page()->outcome, told)) return 0;
    text = SDL_GetClipboardText();
    snprintf(clip, sizeof clip, "%s", text);
    SDL_free(text);
    return 1;
}
static int is_copied(void) { return is_exported("copied"); }
static int is_saved(void) { return is_exported(" in "); }

/* Every text and number of it is what the program said, or is in this file that it wrote. */
static void compare_values(const json *j, const char *said) {
    size_t i;
    if (j->text && !strstr(said, j->text)) {
        fprintf(stderr, "  \"%s\" is not in what the program says or writes\n", j->text);
        CHECK(!"the JSON has what the program has");
    }
    for (i = 0; i < j->count; i++) compare_values(j->items[i], said);
}

/* The images are the ones that the run wrote, and the output has their paths in this folder. */
static void check_saved_images(const json *output, const char *folder) {
    size_t i, size;
    for (i = 0; i < COUNT(now->files) && now->files[i]; i++) {
        const char *path = json_text(json_at(output, i));
        void *bytes = SDL_LoadFile(path, &size);
        CHECK(!strncmp(path, folder, strlen(folder)) && strstr(path, now->files[i]));
        CHECK(bytes && size == sizes[i] && !memcmp(bytes, before[i], size));
        SDL_free(bytes);
    }
    CHECK(output->count == i);
}

/* a row for each of the file, in its order: with the names of its columns the file's text comes out again */
static void check_rows_of(const json *output, const char *file) {
    static char all[6000];
    size_t i, k, n = 0;
    const json *first = json_at(output, 0);
    for (k = 0; first && k < first->count; k++)
        n += (size_t)snprintf(all + n, sizeof all - n, "%s%s", k ? "," : "", first->items[k]->key);
    for (i = 0; i < output->count; i++)
        for (k = 0; k < output->items[i]->count; k++)
            n += (size_t)snprintf(all + n, sizeof all - n, "%s%s", k ? "," : "\n",
                                  json_text(json_at(output->items[i], k)));
    snprintf(all + n, sizeof all - n, "\n");
    CHECK(same_text(all, file));
}

static const char *mode_of(const char *command) {
    return strstr(command, " chat") ? "chat" : strstr(command, " generate") ? "generate" :
           strstr(command, " predict") ? "predict" : "test";
}

/* its fields, in their order */
static void check_fields(const json *one, const char *text, const char *wanted) {
    char start[3000], folder[1024];
    in_dir(folder, sizeof folder, "");
    snprintf(start, sizeof start, "[{\"model\": \"lab.a\",\"version\": null,\"mode\": \"%s\",%s,\"command\": ",
             mode_of(from_lab), with(wanted, "%/", folder));
    if (strncmp(dense(text), start, strlen(start))) same_text(dense(text), start);
    CHECK(!strncmp(dense(text), start, strlen(start)));
    CHECK(!strncmp(text, "[\n  {\n    \"model\": \"lab.a\",\n    \"version\": null,\n", 47));
    CHECK(same_text(json_text(json_get(one, "command")), from_lab));
    CHECK(!strcmp(one->items[one->count - 1]->key, "output"));
}

static void at_json(void) {
    json *all = json_read(clip);
    const json *one = json_at(all, 0), *output = json_get(one, "output");
    char folder[1024];
    int code;
    size_t i;
    printf("%s\n", clip);
    CHECK(all && all->kind == '[' && all->count == 1 && output);
    if (!output) return;
    check_fields(one, clip, now->json);
    if (!strcmp(now->scenario, "wide")) /* (all 700 of the one line: Lab took 4,000 bytes and 256 words of it) */
        CHECK(output->count == 1 && json_get(output->items[0], "Output 700") &&
              !json_get(output->items[0], "Output 701"));
    in_dir(folder, sizeof folder, "saved/");
    if (page()->way == LAB_WAY_DRAW || page()->way == LAB_WAY_IMAGE) check_saved_images(output, folder);
    else if (page()->way == LAB_WAY_FILE) check_rows_of(output, before[0]);
    else if (page()->way == LAB_WAY_WRITE && now->files[0]) { /* (each text is in its file) */
        for (i = 0; i < output->count; i++)
            CHECK(before[i] && same_text(json_text(json_get(output->items[i], "text")), before[i]));
        CHECK(output->count == 3);
    } else compare_values(output, in_shell(from_lab, &code));
    if (!strcmp(now->scenario, "write") || !strcmp(now->scenario, "letters")) { /* (it shows after its text) */
        char whole[4096];
        snprintf(whole, sizeof whole, "%s%s", json_text(json_get(one, "input")), json_text(output));
        CHECK(same_text(whole, written));
    }
    json_free(all);
    in_dir(chosen, sizeof chosen, "exported");
    activate(page()->results.save, SDLK_RETURN);
}

/* The file has the same, but for the folder of the images; its name got the ending. */
static void at_file(void) {
    char path[1024], folder[1024], *text;
    size_t i;
    json *all;
    in_dir(path, sizeof path, "exported.json");
    text = SDL_LoadFile(path, NULL);
    CHECK(text && has(page()->outcome, path));
    all = json_read(text ? text : "");
    CHECK(all && all->count == 1);
    in_dir(folder, sizeof folder, "");
    if (page()->way == LAB_WAY_DRAW || page()->way == LAB_WAY_IMAGE) {
        check_saved_images(json_get(json_at(all, 0), "output"), folder);
    } else {
        snprintf(clip + strlen(clip), sizeof clip - strlen(clip), "\n");
        CHECK(same_text(text, clip));
    }
    json_free(all);
    SDL_free(text);
    for (i = 0; i < COUNT(before); i++) SDL_free(before[i]);
    close_window();
}

/* ----------------------------------------------------------------- a chat */

static void with_talker(void) {
    with_music();
    make_model("lab.a", talker);
}
DEEDS(chat_deeds, {WAY, "", "Chat"}, {TYPE, "Length", "30"}, {TYPE, "Seed", "3"}, {TYPE, "Only the k likeliest", "20"});
static void type_chat(void) { start_deeds(chat_deeds); }

static const char *const lines[] = {"hello \"you\" \\n", "and now?", "/reset", "it's é 日"};
static size_t at_line;
static int waited;
static void say_line(void) { write_in(page()->talk.input, lines[at_line]); }
/* All are said, each with Enter once the one before is answered. */
static int are_all_said(void) {
    static int is_typed;
    if (page()->talk.waits || waited++ < 4) return 0;
    waited = 0;
    if (at_line == COUNT(lines)) return 1;
    if (is_typed) {
        press(SDLK_RETURN);
        at_line++;
    } else say_line();
    is_typed = !is_typed;
    return 0;
}
static void at_talk_form(void) {
    CHECK(!in_window(page()->start) && has(page()->outcome, "Ready: write a line above"));
    CHECK(!in_window(page()->talk.end) && !page()->talk.is_open);
    waited = 0;
}
static void at_talk(void) {
    CHECK(page()->talk.is_open && in_window(page()->talk.end) && in_window(page()->talk.anew));
    CHECK(has(page()->talk.said, "A new conversation") && has(page()->talk.said, "|it's é 日"));
    CHECK(nodis_node_state(page()->model.panel) & NODIS_STATE_DISABLED); /* (the options hold for all of it) */
    printf("%s\n", page()->talk.all.s);
    copy_command();
}
static void end_talk(void) {
    snprintf(from_lab, sizeof from_lab, "%s", copied);
    CHECK(same_text(copied, page()->subject.is_local ? copied :
                    "neuromz -m lab.a chat --length 30 --top-k 20 --seed 3 --say 'hello \"you\" \\\\n' --say "
                    "'and now?' --say /reset --say 'it'\"'\"'s é 日'"));
    activate(page()->talk.end, SDLK_RETURN);
}
/* Every answer is one of the program's, in the same order. */
static void at_talk_end(void) {
    const char *said, *at;
    char *all = SDL_strdup(last()->text ? copied : ""), *answer, *end;
    static char all_said[sizeof copied];
    snprintf(all_said, sizeof all_said, "%s", all);
    int code = -1, count = 0;
    CHECK(!page()->talk.is_open && !in_window(page()->talk.end) && has(last()->card.title, " · Chat"));
    said = in_shell(from_lab, &code);
    printf("--- the program:\n%s\n", said);
    CHECK(code == 0);
    for (at = said, answer = all; (answer = strstr(answer, "Model: ")) != NULL; answer = end + 1) {
        answer += strlen("Model: ");
        end = strstr(answer, "\n\nYou: ");
        if (strstr(answer, "\n(A new") && (!end || strstr(answer, "\n(A new") < end)) end = strstr(answer, "\n(A new");
        if (end) *end = '\0';
        at = strstr(at, answer);
        if (!at) {
            fprintf(stderr, "  the program does not answer \"%s\"\n", answer);
            CHECK(!"the program answers the same");
            break;
        }
        at += strlen(answer);
        count++;
        if (!end) break;
    }
    CHECK(count == 3);
    snprintf(written, sizeof written, "%s", all_said);
    SDL_free(all);
    SDL_SetClipboardText("");
    activate(button_of(last()->card.head, "Copy"), SDLK_RETURN);
}
/* All messages in their order, with who wrote them: the conversation's text comes out of them again. */
static void at_talk_json(void) {
    static const struct {
        const char *from, *before;
    } who[] = {{"user", "You: "}, {"model", "Model: "}, {"note", "("}};
    json *all = json_read(clip);
    const json *one = json_at(all, 0), *output = json_get(one, "output"), *input = json_get(one, "input");
    char again[4096];
    size_t i, k, n = 0, at = 0;
    printf("%s\n", clip);
    CHECK(one && all->count == 1 && output && output->count == 7 && input && input->count == 3);
    CHECK(!strcmp(json_text(json_get(one, "mode")), "chat") && !strcmp(json_text(json_get(one, "seed")), "3"));
    CHECK(!strcmp(json_text(json_get(one, "length")), "30") && !strcmp(json_text(json_get(one, "top-k")), "20"));
    CHECK(json_get(one, "version")->kind == 'n' && same_text(json_text(json_get(one, "command")), from_lab));
    for (i = 0; output && i < output->count; i++) {
        const char *from = json_text(json_get(output->items[i], "from"));
        const char *text = json_text(json_get(output->items[i], "text"));
        for (k = 0; k < COUNT(who) - 1 && strcmp(from, who[k].from); k++) {
        }
        CHECK(!strcmp(from, who[k].from));
        if (k == 0) CHECK(same_text(json_text(json_at(input, at++)), text));
        n += (size_t)snprintf(again + n, sizeof again - n, "%s%s%s%s", k ? "" : "\n", who[k].before, text,
                              k == 2 ? ")\n" : "\n");
    }
    CHECK(at == 3 && strstr(written, "\n\nYou: "));
    again[n ? n - 1 : 0] = '\0';
    CHECK(same_text(again, strstr(written, "\nYou: ")));
    json_free(all);
    close_window();
}

/* -------------------------------------------------------------- stopping */

static void with_writer(void) {
    with_music();
    make_model("lab.a", writer);
}
DEEDS(long_deeds, {GIVEN, "", "The rain"}, {TYPE, "Length", "1000000"}, {TYPE, "Seed", "1"});
static void type_long(void) { start_deeds(long_deeds); }
static void start_run(void) {
    CHECK(may_run());
    press_run();
}
/* the page shows all of n, over what is under it */
static int has_place(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n), page_rect = nodis_node_rect(page()->scroll);
    return r.h > 0 && r.y >= page_rect.y && r.y + r.h <= page_rect.y + page_rect.h;
}
/* its text is coming, and the page went to it */
static int is_writing(void) {
    return is_running() && last()->text && last()->written.n > 2000 && has_place(last()->text);
}
/* The user scrolls up in it, and selects a line: both stay while more is written under that. */
static char line_there[sizeof copied];
static size_t bytes_then;
static void scroll_up(void) {
    CHECK(in_window(last()->text));
    turn_wheel(last()->text, 2);
}
static int is_scrolled(void) {
    static int laid_out;
    return laid_out++ > 3;
}
static void select_line(void) {
    nodis_rect r = nodis_node_rect(last()->text);
    SDL_SetClipboardText("");
    click_at(r.x + 30, r.y + r.h / 2, 3, SDL_KMOD_NONE);
    press_with(SDLK_C, SDL_KMOD_CTRL);
}
static void keep_line(void) {
    memcpy(line_there, copied, sizeof copied);
    bytes_then = last()->written.n;
}
static int is_more_written(void) { return is_running() && last()->written.n > bytes_then + 500; }
static void copy_line(void) {
    SDL_SetClipboardText("");
    press_with(SDLK_C, SDL_KMOD_CTRL);
}
static void at_same_line(void) {
    CHECK(same_text(copied, line_there));
    select_line();
}
static void press_stop(void) {
    if (line_there[0]) CHECK(same_text(copied, line_there));
    CHECK(in_window(page()->stop) && !in_window(page()->start) && in_window(last()->busy));
    activate(page()->stop, SDLK_RETURN);
}
/* All of it shows, in its lines: none ended where a piece did. */
static void at_stopped(void) {
    const char *all = lab_text_of(&last()->written), *at;
    size_t shown = 0, count = last()->written.n && all[last()->written.n - 1] != '\n';
    CHECK(has(page()->outcome, "Stopped") && has(last()->time, "Stopped after") && last()->text && may_run());
    CHECK(!strncmp(all, "The rain", 8));
    for (at = all; (at = strchr(at, '\n')) != NULL; at++) count++;
    lab_check(nodis_textview_get_line_count(last()->text, &shown));
    printf("%d bytes in %d lines\n", (int)last()->written.n, (int)shown);
    CHECK(shown == count);
    SDL_SetClipboardText("");
    activate(button_of(last()->card.head, "Copy"), SDLK_RETURN);
}
/* What it wrote until then is copied (the step's text: without the line the stop added), and that it was
 * stopped. */
static void at_stopped_json(void) {
    char *text = SDL_GetClipboardText();
    json *all = json_read(text);
    const json *one = json_at(all, 0);
    const char *all_out = lab_text_of(&last()->written), *said = json_text(json_get(one, "output")), *at, *seg;
    const char *stop = NULL;
    CHECK(one && json_get(one, "stopped") && json_get(one, "stopped")->kind == 't');
    CHECK(!strcmp(json_text(json_get(one, "input")), "The rain"));
    /* the last "Stopped" line, in all of the text (a model's text may have a NUL: not where a string ends) */
    for (seg = all_out; seg < all_out + last()->written.n; seg += strlen(seg) + 1)
        for (at = seg; (at = strstr(at, "\nStopped")) != NULL; at++) stop = at;
    CHECK(stop && stop > all_out + 8 && !strncmp(all_out + 8, said, (size_t)(stop - all_out - 8)) &&
          !said[stop - all_out - 8]);
    json_free(all);
    SDL_free(text);
    close_window();
}

/* Pieces that end within a character, or have what is none; and a text that goes on after its first one. */
static nodis_node *view;
static void write_pieces(void) {
    static const char said[] = "a \xc3\xa9\n\n\xe2\x82\xac \xf0\x9f\x98\x80 b\xff c";
    static lab_text all; /* (its bytes are the test's until it ends) */
    char piece[2] = "";
    size_t i;
    lab_app_show(app, LAB_PAGE_RUN);
    view = lab_node(page()->content, "textview");
    for (i = 0; said[i]; i++) {
        piece[0] = said[i];
        lab_text_add(&all, piece, 1);
        lab_write_piece(view, &all, piece);
    }
    lab_end_writing(view, &all);
    lab_text_free(&all);
    lab_check(nodis_textview_append(view, "another", (nodis_color){0, 0, 0, 0}));
    copy_text(view);
}
static void at_pieces(void) {
    size_t count = 0;
    CHECK(same_text(copied, "a \xc3\xa9\n\n\xe2\x82\xac \xf0\x9f\x98\x80 b\xef\xbf\xbd c\nanother"));
    CHECK(nodis_textview_get_line_count(view, &count) == NODIS_OK && count == 4);
    close_window();
}

/* A job of the server: another one is in its way, so it waits until it is let go. */
static void with_busy_server(void) {
    char path[1024];
    gpu.max_running = 1;
    gpu.max_epochs = 100000000;
    with_music();
    make_model("lab.a", small);
    make_model("lab.b", small);
    in_dir(path, sizeof path, "day1.csv");
    {
        const char *const args[] = {"-m", "lab.b", "train", path, "--epochs", "100000000", "--target-loss", "1e-30",
                                    "--detach", NULL};
        run_in_music(args);
    }
}
DEEDS(queue_deeds, {WAY, "", "Predict all rows of data"}, {DATA, "", "day1.csv"});
static void type_queue(void) { start_deeds(queue_deeds); }
static int is_queued(void) {
    char *job = is_running() ? load_job(2) : NULL;
    SDL_free(job);
    return job && in_window(page()->stop) && has(last()->busy, "Job j2 waits for its turn");
}
static void at_let_go(void) {
    const char *shown = texts(last()->card.panel);
    char *job = load_job(2), want[200];
    printf("%s\n", shown);
    CHECK(strstr(shown, "j2") && has(last()->card.head, "Open job") && !strcmp(last()->job, "j2"));
    /* (A3: the server, as the layer names it: round 5c said "goes on, on the server") */
    snprintf(want, sizeof want, "Job j2 goes on on server " HOST ":%d: its page has the rows when it is done", gpu.port);
    CHECK(strstr(texts(last()->card.panel), want) != NULL); /* (texts' own: has() used it meanwhile) */
    if (!strstr(texts(last()->card.panel), want)) fprintf(stderr, "  expected: %s\n", want);
    CHECK(job && !strstr(job, "cancel")); /* (it goes on) */
    SDL_free(job);
    activate(nodis_node_next_sibling(last()->time), SDLK_RETURN);
}
static int is_job(void) { return app->pages.current == LAB_PAGE_JOBS && is_laid_out(app->jobs.one.known); }
static void at_job(void) {
    CHECK(!strcmp(app->jobs.one.id, "j2"));
    cli_in_music("jobs", "cancel", "j1", NULL);
    cli_in_music("jobs", "wait", "j2", NULL);
    close_window();
}

/* --------------------------------------------------------- what is wrong */

DEEDS(no_length, {GIVEN, "", "The"});
DEEDS(bad_length, {TYPE, "Length", "0"});
DEEDS(bad_temperature, {TYPE, "Temperature", "0"});
DEEDS(bad_top_k, {TYPE, "Only the k likeliest", "x"});
DEEDS(bad_top_p, {TYPE, "Only up to probability", "2"});
DEEDS(bad_penalty, {TYPE, "Repetition penalty", "0.5"});
DEEDS(bad_seed, {TYPE, "Seed", "-1"});
DEEDS(bad_count, {TYPE, "How many", "0"});
DEEDS(bad_context, {TYPE, "Sees so much at once, or a collection", "0"});
DEEDS(two_texts, {GIVEN, "", "The"}, {TYPE, "Or the text of a file", "rain.txt"});
DEEDS(no_text, {TYPE, "Or the text of a file", "nowhere.txt"});
DEEDS(like_option, {GIVEN, "", "--seed"});
DEEDS(one_file, {TYPE, "How many", "2"}, {TYPE, "Save to", "text.txt"});
DEEDS(no_out, {TYPE, "Then run a command", "cat {out}"});
DEEDS(no_noun, {GIVEN, "", "red"});
DEEDS(bad_steps, {TYPE, "Save to", "a.png"}, {TYPE, "Steps", "0"});
DEEDS(bad_guidance, {TYPE, "Save to", "a.png"}, {TYPE, "Guidance by the text", "-1"}); /* (round 5c: 101) */
DEEDS(no_image, {TYPE, "Save to", "a.png"});
DEEDS(lost_image, {TYPE, "Image that it reads", "nowhere.png"}, {TYPE, "Save to", "a.png"});
DEEDS(no_numbers, {WAY, "", "Predict from numbers"});
DEEDS(one_number, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5"});
DEEDS(three_numbers, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5 1 2"});
DEEDS(no_number, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5 one"});
DEEDS(no_rows, {WAY, "", "Predict rows of numbers"});
DEEDS(bad_rows, {WAY, "", "Predict rows of numbers"}, {TYPE, "File with the rows", "bad-rows.txt"});
DEEDS(no_sample, {WAY, "", "Predict one row of data"}, {DATA, "", "day1.csv"});
DEEDS(no_data, {WAY, "", "Test it on data"});
DEEDS(lost_data, {WAY, "", "Test it on data"}, {DATA, "", "nowhere.csv"});
DEEDS(bad_batch, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"}, {TYPE, "Rows at once", "0"});
DEEDS(bad_limit, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"}, {TYPE, "Only so many rows", "0"});
DEEDS(no_window, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"}, {TYPE, "Rows between windows", "2"});
DEEDS(no_noise, {WAY, "", "Test it on data"}, {DATA, "", "images.csv"}, {TICK, "Resize the images", ""});
DEEDS(bad_noise, {WAY, "", "Test it on data"}, {DATA, "", "images.csv"}, {TYPE, "Noise: sigma, 0 to 255", "0"});

static const mistake mistakes[] = {
    {"lab.short", no_length, "Length", "This model keeps no length", 0},
    {"lab.w", bad_length, "Length", "It needs a whole number, 1 or more, not '0'", 0},
    {"lab.w", bad_temperature, "Temperature", "It needs a number above 0, not '0'", 0},
    {"lab.w", bad_top_k, "Only the k likeliest", "It needs a whole number, 0 or more, not 'x'", 0},
    {"lab.w", bad_top_p, "Only up to probability", "It needs a number from 0 to 1", 0},
    {"lab.w", bad_penalty, "Repetition penalty", "It needs a number, 1 or more (1: off)", 0},
    {"lab.w", bad_seed, "Seed", "It needs a whole number, 0 or more", 0},
    {"lab.w", bad_count, "How many", "It needs a whole number, 1 or more, not '0'", 0},
    {"lab.w", bad_context, "Sees so much at once, or a collection",
     "It needs a whole number, 1 or more, or a collection's name, not '0'", 0},
    {"lab.w", two_texts, "Or the text of a file", "The text is given above already", 0},
    {"lab.w", no_text, "Or the text of a file", "There is no file ", 0},
    {"lab.w", like_option, "given", "A text cannot start with --", 0},
    {"lab.w", one_file, "Save to", "Each of several results has its own file: put {n}", 0},
    {"lab.w", no_out, "Then run a command", "{out} is the file that a result is written to", 0},
    {"lab.d", no_noun, "Save to", "Name the file that the image is written to", 0},
    {"lab.d", bad_steps, "Steps", "It needs a whole number, 1 or more, not '0'", 0},
    {"lab.d", bad_guidance, "Guidance by the text", "It needs a number, 0 or more", 0},
    {"lab.i", no_image, "Image that it reads", "Choose the image that the model reads", 0},
    {"lab.i", lost_image, "Image that it reads", "There is no file ", 0},
    {"lab.i", no_noise, "Noise: sigma, 0 to 255", "", 0},
    {"lab.i", bad_noise, "Noise: sigma, 0 to 255", "It needs the noise's sigma", 0},
    {"lab.a", no_numbers, "given", "Write the 2 numbers that the model reads", 0},
    {"lab.a", one_number, "given", "The model reads 2 numbers, and this is 1", 0},
    {"lab.a", three_numbers, "given", "The model reads 2 numbers, and these are 3", 0},
    {"lab.a", no_number, "given", "'one' is not a number", 0},
    {"lab.a", no_rows, "File with the rows", "Choose the file with the rows", 0},
    {"lab.a", bad_rows, "File with the rows", "bad-rows.txt, line 2: the model reads 2 numbers, and this line has 1",
     0},
    {"lab.a", no_sample, "Number of the row", "Say which row it is", 1}, /* (without it, it is another way) */
    {"lab.a", no_data, "data", "", 0},
    {"lab.a", lost_data, "data", "There is no file ", 0},
    {"lab.a", bad_batch, "Rows at once", "It needs a whole number of rows, 1 or more, not '0'", 0},
    {"lab.a", bad_limit, "Only so many rows", "It needs a whole number of rows, 1 or more, not '0'",
     1}, /* (the program refuses it on this computer; with a server it reads any text there as "all") */
    {"lab.a", no_window, "Rows between windows", "It is about windows of rows, which need a size", 0},
};

MODEL(brief, "text", "16", "8:embed", "8:gru", "96:out");
static void with_all_models(void) {
    with_music();
    make_model("lab.a", small);
    make_model("lab.w", writer);
    make_model("lab.short", brief);
    make_model("lab.d", drawer);
    make_model("lab.i", denoiser);
}

static size_t at_mistake;
static int phase;

static int are_all_wrong(void) {
    const mistake *m = &mistakes[at_mistake];
    char text[1300];
    int code = 0;
    if (at_mistake == COUNT(mistakes)) return 1;
    switch (phase) {
    case 0:
        clear_form();
        if (!strcmp(lab_or_none(page()->subject.chosen), m->model)) break;
        choose_in(page()->subject.model.control, m->model);
        break;
    case 1:
        if (strcmp(lab_or_none(page()->subject.current), m->model) || !page()->subject.knows_model || !is_checked())
            return 0;
        snprintf(text, sizeof text, "|Models|›|%s|›|Run", m->model); /* (it was opened from lab.a) */
        CHECK(has(page()->subject.way, text));
        start_deeds(m->deeds);
        break;
    case 2:
        if (!is_done()) return 0;
        snprintf(text, sizeof text, "%s", said_beside(m->field));
        printf("%s: %s\n  %s\n", m->field, text, texts(page()->outcome) + 1);
        if (may_run() || !*text || !strstr(text, m->why) || !strncmp(text, "--", 2)) {
            fprintf(stderr, "  mistake %d, beside \"%s\": \"%s\"\n", (int)at_mistake, m->field, text);
            CHECK(!"the mistake is said where it is");
        }
        CHECK(strlen(texts(page()->outcome)) > 10);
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

/* ----------------------------------------------------------- who may what */

static void with_reader(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_music();
    make_model("lab.a", small);
    with_points();
    start_server(&gpu);
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
}
DEEDS(own_file, {WAY, "", "Test it on data"}, {DATA, "", "day1.csv"});
DEEDS(points, {DATASET, "", "points"});
static void at_reader(void) {
    CHECK(!strcmp(app->status->role, "reader"));
    start_deeds(own_file);
}
/* A reader sends no files: there is no button for that, and a path that is typed is refused in plain words. */
static void at_own_file(void) {
    CHECK(!may_run() && !in_window(page()->data.add_files) && in_window(page()->data.add_name));
    CHECK(!in_window(page()->options[lab_run_find("--no-compress")].view));
    CHECK(strstr(said_beside("data"), "Your role in this project only reads, so no file can be sent") != NULL);
    lab_sourcelist_clear(&page()->data);
    start_deeds(points);
}
static void at_reader_result(void) {
    CHECK(has(last()->card.panel, "|Loss|"));
    close_window();
}

/* ------------------------------------------------------- two versions */

static void with_versions(void) {
    with_music();
    make_model("lab.a", writer);
    make_model("lab.b", small);
    stop_server(&gpu);
    copy_stored("lab.a", "lab.a@v1");
    start_server(&gpu);
}
static void show_run(void) { click(app->sidemenu.entries[LAB_PAGE_RUN].button); }
/* no model is loaded, and none is chosen */
static void at_no_model(void) {
    CHECK(!may_run() && has(page()->subject.way, "|Models|›|Run") && !has(page()->subject.way, "lab"));
    CHECK(has(page()->outcome, "Model: Choose the model that runs") && !in_window(page()->ways));
    choose_in(page()->subject.model.control, "lab.a");
}
static int is_a(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.a") && is_checked(); }
DEEDS(short_deeds, {GIVEN, "", "The rain"}, {TYPE, "Seed", "6"});
static void at_a(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.a|›|Run")); /* (the way has the model that is chosen now) */
    /* (what the model keeps shows) */
    CHECK(says(field_of("Length")->control, "placeholder", "50"));
    CHECK(says(field_of("Temperature")->control, "placeholder", "0.9"));
    CHECK(in_window(page()->radios[LAB_WAY_WRITE]) && in_window(page()->radios[LAB_WAY_TEST]));
    CHECK(!in_window(page()->radios[LAB_WAY_CHAT]) && !in_window(page()->radios[LAB_WAY_NUMBERS]));
    start_deeds(short_deeds);
}
static void choose_v1(void) {
    CHECK(page()->results.count == 1);
    choose_in(page()->subject.version.control, "v1");
}
static int is_v1(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.a@v1") && is_checked(); }
static int are_two(void) { return !is_running() && page()->results.count == 2; }
static void at_two(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.a@v1|›|Run"));
    const lab_results *r = &page()->results;
    CHECK(has(r->all[0]->card.title, "lab.a@v1 · Write text") && has(r->all[1]->card.title, "lab.a · Write text"));
    CHECK(has(r->all[0]->card.panel, "neuromz -m lab.a@v1 generate 'The rain' --seed 6"));
    CHECK(!strcmp(r->all[0]->written.s, r->all[1]->written.s)); /* (they are the same model) */
    chosen[0] = '\0';
    CHECK(!dialogs);
    activate(page()->results.save, SDLK_RETURN);
}
/* The dialog is closed without a file: nothing is written, and all can be copied. */
static int is_dialog_closed(void) { return dialogs == 1 && !page()->results.is_exporting; }
static void copy_all(void) {
    CHECK(!has(page()->outcome, "result"));
    SDL_SetClipboardText("");
    activate(page()->results.copy, SDLK_RETURN);
}
/* the newest first, as they show */
static void at_all_copied(void) {
    json *all = json_read(clip);
    const json *first = json_at(all, 0), *second = json_at(all, 1);
    printf("%s\n", clip);
    CHECK(all && all->kind == '[' && all->count == 2 && first && second);
    CHECK(!strcmp(json_text(json_get(first, "model")), "lab.a"));
    CHECK(!strcmp(json_text(json_get(first, "version")), "v1"));
    CHECK(!strcmp(json_text(json_get(second, "model")), "lab.a") && json_get(second, "version")->kind == 'n');
    CHECK(!strcmp(json_text(json_get(first, "seed")), "6"));
    CHECK(!strcmp(json_text(json_get(first, "output")), json_text(json_get(second, "output"))));
    json_free(all);
    chosen[0] = '\0';
    in_dir(chosen, sizeof chosen, "nowhere/all.json");
    activate(page()->results.save, SDLK_RETURN);
}
static int is_unsaved(void) { return is_exported("cannot be written"); }
static void at_unsaved(void) {
    CHECK(page()->results.count == 2);
    choose_in(page()->subject.model.control, "lab.b");
}
/* Another model, that runs in other ways; the results stay, until they are removed. */
static int is_b(void) { return !strcmp(lab_or_none(page()->subject.current), "lab.b") && is_checked(); }
static void at_b(void) {
    CHECK(has(page()->subject.way, "|Models|›|lab.b|›|Run"));
    CHECK(!in_window(page()->radios[LAB_WAY_WRITE]) && in_window(page()->radios[LAB_WAY_NUMBERS]));
    CHECK(!in_window(page()->talk.card.panel) && !in_window(page()->options[lab_run_find("--length")].view));
    CHECK(page()->results.count == 2);
    activate(nodis_node_last_child(last()->card.head), SDLK_RETURN);
}
static int is_one_left(void) { return page()->results.count == 1; }
static void remove_all(void) { activate(nodis_node_last_child(page()->results.head), SDLK_RETURN); }
static int is_none_left(void) { return page()->results.count == 0 && !in_window(page()->results.head); }

/* ---------------------------------------- another profile while it runs */

static void to_local(void) { lab_app_switch(app, "local"); }
static int is_local(void) { return app->status && app->status->local && connected() && !is_running(); }
static void at_lost(void) {
    CHECK(has(last()->card.panel, "Another profile is used now") && last()->text);
    CHECK(in_window(page()->subject.file.view) && !in_window(page()->subject.model.view));
    close_window();
}

/* ------------------------------------------------------ on this computer */

static void make_file(const char *name, const char *const *model) {
    const char *args[20] = {cli_program, "new"};
    char path[1024];
    size_t i = 2;
    in_dir(path, sizeof path, name);
    while (*model) args[i++] = in_test_folder(*model++);
    args[i++] = "-o";
    args[i++] = path;
    args[i] = NULL;
    cli_run(args);
}
static void with_local_model(const char *const *model) {
    with_local();
    with_files();
    make_file("lab.nmz", model);
}
static void with_local_small(void) { with_local_model(small); }
static void with_local_talker(void) { with_local_model(talker); }
static void with_local_writer(void) { with_local_model(writer); }
static void open_file(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, "");
    folder[strlen(folder) - 1] = '\0';
    lab_app_open_file(app, folder, "lab");
}

/* one way after the other: each is compared with the program's */
DEEDS(here_numbers, {WAY, "", "Predict from numbers"}, {GIVEN, "", "0.5 1"});
DEEDS(here_rows, {WAY, "", "Predict rows of numbers"}, {TYPE, "File with the rows", "rows.txt"});
DEEDS(here_sample, {WAY, "", "Predict one row of data"}, {DATA, "", "day1.csv"}, {TYPE, "Number of the row", "2"});
DEEDS(here_file, {WAY, "", "Predict all rows of data"}, {TYPE, "Save to", "out.csv"},
      {TICK, "No names of columns", ""});
DEEDS(here_test, {WAY, "", "Test it on data"}, {CHOOSE, "Kernels of the CPU", "reference"});
static const deed *const here[] = {here_numbers, here_rows, here_sample, here_file, here_test};
static size_t at_way;
static int is_each_done(void) {
    int code = -1;
    const char *said;
    if (at_way == COUNT(here)) return 1;
    switch (phase) {
    case 0:
        lab_str(page()->given, "value", "");
        start_deeds(here[at_way]);
        break;
    case 1:
        if (!is_done()) return 0;
        CHECK(may_run());
        copy_command();
        break;
    case 2:
        if (!is_text_copied()) return 0;
        snprintf(from_lab, sizeof from_lab, "%s", copied);
        CHECK(!strncmp(from_lab, "neuromz -m /", 12)); /* (that computer is the default profile) */
        press_run();
        break;
    case 3:
        if (is_running() || page()->results.count != at_way + 1) return 0;
        SDL_SetClipboardText("");
        activate(button_of(last()->card.head, "Copy"), SDLK_RETURN);
        break;
    case 4: {
        json *all;
        const json *output;
        if (!is_copied()) return 0;
        all = json_read(clip);
        output = json_get(json_at(all, 0), "output");
        CHECK(!strcmp(json_text(json_get(json_at(all, 0), "model")), "lab.nmz"));
        CHECK(output && output->count == (size_t)(at_way == 1 ? 3 : at_way == 3 ? 64 : 1));
        if (output && at_way != 3) compare_values(output, in_shell(from_lab, &code));
        if (output && at_way == 3) /* (also without a header) */
            CHECK(!strcmp(output->items[0]->items[0]->key, "out0"));
        json_free(all);
        copy_result();
        break;
    }
    default:
        if (!is_text_copied()) return 0;
        CHECK(has(page()->outcome, "The result is copied"));
        { /* (all of it: a line of outputs may be longer than `copied`) */
        char *text = SDL_GetClipboardText();
        snprintf(written, sizeof written, "%s", last()->text && text ? text : "");
        SDL_free(text);
    }
        said = in_shell(from_lab, &code);
        printf("%s\n--- the program:\n%s\n", texts(last()->card.panel), said);
        CHECK(code == 0 && strstr(said, written));
        compare_figures(last()->card.panel, said);
        phase = -1;
        at_way++;
    }
    phase++;
    return 0;
}

/* ------------------------------------------------- sizes past 32 bits */

/* Rows, lengths and the like past 2^31 - 1 and 2^32 are taken as they are (round 5b: every size is 64-bit), and only
 * what the program and a server do with them bounds them: nothing is made of them here. A server that reads them whole
 * (NeuroMZ 2.3 on) runs the test; an older one (round 4a's) is not sent them, and Lab says why, as the protocol words it,
 * without the server's port; what fits in 32 bits runs there as before. */
static int is_wide; /* the server reads them */
static size_t runs; /* the results so far */

static void with_sizes(void) {
    with_music();
    make_model("lab.a", small);
    make_model("lab.w", writer);
    with_points();
    start_server(&gpu);
    is_wide = reads_wide_sizes(&gpu);
}
DEEDS(past_31_deeds, {WAY, "", "Test it on data"}, {DATASET, "", "points"}, {TYPE, "Only so many rows", "3000000000"});
DEEDS(past_32_deeds, {TYPE, "Only so many rows", "5000000000"});
DEEDS(fitting_deeds, {TYPE, "Only so many rows", "10"});
DEEDS(length_deeds, {WAY, "", "Write text"}, {GIVEN, "", "The rain"}, {TYPE, "Length", "5000000000"});
static void type_past_31(void) { start_deeds(past_31_deeds); }
static void at_past_31(void) {
    CHECK(may_run() && !*said_beside("Only so many rows"));
    copy_command();
}
static void at_past_31_command(void) {
    printf("%s\n", copied);
    CHECK(same_text(copied, "neuromz -m lab.a test points --limit 3000000000"));
    start_deeds(past_32_deeds);
}
static void at_past_32(void) {
    CHECK(may_run() && !*said_beside("Only so many rows"));
    copy_command();
}
static void run_past_32(void) {
    CHECK(same_text(copied, "neuromz -m lab.a test points --limit 5000000000"));
    runs = page()->results.count;
    press_run();
}
static int is_run(void) { return is_over() && page()->results.count == runs + 1; }
/* the protocol's words for a size that the server cannot read, as they are: with the server's port (round 5c: Lab
 * left the port out) */
static void check_too_large(const char *size) {
    char said[200];
    const char *shown = texts(last()->card.panel);
    printf("%s\n", shown);
    snprintf(said, sizeof said, "%s is past 2^31-1 (2147483647), which the server at 127.0.0.1:%d (", size, gpu.port);
    CHECK(strstr(shown, said) != NULL);
    CHECK(strstr(shown, "cannot read: the server does not have the capability wide-sizes") != NULL);
    CHECK(has(page()->outcome, "It failed: the reason is under Results"));
}
static void at_past_32_run(void) {
    if (is_wide) CHECK(has(last()->card.panel, "|Loss|"));
    else check_too_large("--limit of 5000000000");
    start_deeds(fitting_deeds);
}
static void run_fitting(void) {
    CHECK(may_run());
    runs = page()->results.count;
    press_run();
}
static void at_fitting(void) {
    printf("%s\n", texts(last()->card.panel));
    CHECK(has(last()->card.panel, "|Loss|")); /* (with every server) */
    choose_in(page()->subject.model.control, "lab.w");
}
static int is_w(void) {
    return !strcmp(lab_or_none(page()->subject.current), "lab.w") && page()->subject.knows_model && is_checked();
}
static void type_length(void) { start_deeds(length_deeds); }
static void at_length(void) {
    CHECK(may_run() && !*said_beside("Length"));
    copy_command();
}
/* (a server that reads it would write that much: it is not asked) */
static void at_length_command(void) {
    CHECK(same_text(copied, "neuromz -m lab.w generate 'The rain' --length 5000000000"));
    runs = page()->results.count;
    if (!is_wide) press_run();
}
static int is_length_over(void) { return is_wide || is_run(); }
static void at_length_end(void) {
    if (!is_wide) check_too_large("--length of 5000000000");
    close_window();
}

/* ---------------------------------------------- a model's name past 255 bytes */

/* Round 5d: a name of 300 bytes is asked for whole, on the server and on this computer, and the refusal is shown as
 * the program says it for the same name. Lab cut it at 255 bytes before (lab_training's and lab_subject's
 * char[LAB_NAME_SIZE]), and then asked for another model: on this computer, a file of those 255 bytes is there, and
 * Lab took it for the one named. */
#define LONG_NAME 300
static char long_name[LONG_NAME + 1], long_path[1024 + LONG_NAME];
static void name_long(void) {
    memset(long_name, 'a', LONG_NAME); /* (a to z: a name) */
    long_name[LONG_NAME] = '\0';
}
static void with_long_name(void) {
    with_music();
    make_model("lab.a", small);
    name_long();
}
static void with_long_file(void) {
    char head[LAB_NAME_SIZE], made[1024];
    with_local_model(small);
    name_long();
    snprintf(head, sizeof head, "%.255s", long_name); /* (its first 255 bytes: a file of this computer) */
    make_file("head.nmz", small); /* (the program writes NAME.tmp first: then it is named so) */
    in_dir(made, sizeof made, "head.nmz");
    in_dir(long_path, sizeof long_path, head);
    CHECK(SDL_RenamePath(made, long_path) && SDL_GetPathInfo(long_path, NULL)); /* (it is there) */
    in_dir(long_path, sizeof long_path, long_name);
}
static void open_long(void) { lab_app_open_run(app, long_name); }
static void type_long_file(void) { write_in(page()->subject.file.control, long_path); }
static int is_long_refused(void) {
    return app->pages.current == LAB_PAGE_RUN && page()->subject.refusal && is_checked() && page()->checked.error;
}
/* what the program says when it runs it, and what Lab shows: byte for byte */
static void check_refused(const char *const *args, const char *name) {
    const char *refusal = page()->subject.refusal;
    const lab_model *m = app->status->model;
    char *said;
    int code = 0;
    printf("%s\n", refusal);
    CHECK(m && m->name && !strcmp(m->name, name)); /* (the whole name was asked for) */
    CHECK(!page()->subject.knows_model && !may_run()); /* (and not the model of its first 255 bytes) */
    CHECK(!strcmp(page()->checked.error, refusal) && has(page()->outcome, refusal));
    said = run_program(args, NULL, &code);
    CHECK(code != 0 && said && strstr(said, refusal));
    if (said && !strstr(said, refusal)) fprintf(stderr, "  the program says: %.400s\n", said);
    SDL_free(said);
}
static void at_long_refused(void) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", long_name, "predict", "0.5",
                                "1", NULL};
    if (server_has(&gpu, "no-fixed-limits")) { /* (NeuroMZ 2.3 on: it counts what it was sent) */
        check_refused(args, long_name);
        CHECK(strstr(page()->subject.refusal, "300 characters") != NULL);
    } else { /* (an older one: Lab sends it whole, and the server refuses it; the program keeps to 64 itself) */
        const lab_model *m = app->status->model;
        CHECK(m && m->name && !strcmp(m->name, long_name) && !page()->subject.knows_model && !may_run());
    }
    close_window();
}
static void at_long_file(void) {
    const char *const args[] = {cli_program, "-m", long_path, "predict", "0.5", "1", NULL};
    check_refused(args, long_name);
    CHECK(strstr(page()->subject.refusal, long_path) != NULL); /* (the whole path) */
    close_window();
}

int main(int argc, char **argv) {
#define EXAMPLE(name) \
    {name, with_example, LONG_MS, LONG_MS, \
     {{connected, open_lab}, {is_model, open_page}, {is_page, do_example}, {is_done, at_example}, \
      {is_text_copied, at_command}, {is_over, copy_result}, {is_text_copied, at_result}, \
      {is_copied, at_json}, {is_saved, at_file}}}
    static const scenario scenarios[] = {
        EXAMPLE("write"), EXAMPLE("letters"), EXAMPLE("several"), EXAMPLE("names"), EXAMPLE("about"), EXAMPLE("draw"),
        EXAMPLE("image"), EXAMPLE("numbers"), EXAMPLE("wide"), EXAMPLE("classes"), EXAMPLE("rows"), EXAMPLE("sample"),
        EXAMPLE("file"), EXAMPLE("dataset"), EXAMPLE("test"), EXAMPLE("table"), EXAMPLE("digits"), EXAMPLE("noise"),
        {"chat", with_talker, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_chat}, {is_done, at_talk_form},
          {are_all_said, at_talk}, {is_text_copied, end_talk}, {is_over, copy_result}, {is_text_copied, at_talk_end},
          {is_copied, at_talk_json}}},
        {"stop", with_writer, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_long}, {is_done, start_run},
          {is_writing, scroll_up}, {is_scrolled, select_line}, {is_text_copied, keep_line},
          {is_more_written, copy_line}, {is_text_copied, at_same_line}, {is_text_copied, press_stop},
          {is_over, at_stopped}, {is_copied, at_stopped_json}}},
        {"pieces", with_local, LONG_MS, LONG_MS, {{connected, write_pieces}, {is_text_copied, at_pieces}}},
        {"follow", with_busy_server, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_queue}, {is_done, start_run},
          {is_queued, press_stop}, {is_over, at_let_go}, {is_job, at_job}}},
        {"wrong", with_all_models, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, clear_form}, {are_all_wrong, close_window}}},
        {"reader", with_reader, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, at_reader}, {is_done, at_own_file},
          {is_done, start_run}, {is_over, at_reader_result}}},
        {"choose", with_versions, LONG_MS, LONG_MS,
         {{connected, show_run}, {is_page, at_no_model}, {is_a, at_a}, {is_done, start_run}, {is_over, choose_v1},
          {is_v1, start_run}, {are_two, at_two}, {is_dialog_closed, copy_all}, {is_copied, at_all_copied},
          {is_unsaved, at_unsaved}, {is_b, at_b}, {is_one_left, remove_all}, {is_none_left, close_window}}},
        {"switch", with_writer, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_long}, {is_done, start_run},
          {is_writing, to_local}, {is_local, at_lost}}},
        {"sizes", with_sizes, LONG_MS, LONG_MS,
         {{connected, open_lab}, {is_model, open_page}, {is_page, type_past_31}, {is_done, at_past_31},
          {is_text_copied, at_past_31_command}, {is_done, at_past_32}, {is_text_copied, run_past_32},
          {is_run, at_past_32_run}, {is_done, run_fitting}, {is_run, at_fitting}, {is_w, type_length},
          {is_done, at_length}, {is_text_copied, at_length_command}, {is_length_over, at_length_end}}},
        {"local", with_local_small, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_model, open_page}, {is_page, clear_form}, {is_each_done, close_window}}},
        {"local-chat", with_local_talker, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_model, open_page}, {is_page, type_chat}, {is_done, at_talk_form},
          {are_all_said, at_talk}, {is_text_copied, end_talk}, {is_over, copy_result}, {is_text_copied, at_talk_end},
          {is_copied, at_talk_json}}},
        {"long-name", with_long_name, LONG_MS, LONG_MS, {{connected, open_long}, {is_long_refused, at_long_refused}}},
        {"local-long-name", with_long_file, LONG_MS, LONG_MS,
         {{connected, show_run}, {is_page, type_long_file}, {is_long_refused, at_long_file}}},
        {"local-stop", with_local_writer, LONG_MS, LONG_MS,
         {{connected, open_file}, {is_model, open_page}, {is_page, type_long}, {is_done, start_run},
          {is_writing, scroll_up}, {is_scrolled, select_line}, {is_text_copied, keep_line},
          {is_more_written, copy_line}, {is_text_copied, at_same_line}, {is_text_copied, press_stop},
          {is_over, at_stopped}, {is_copied, at_stopped_json}}},
    };
    int code;
    scenario_name = argc > 1 ? argv[1] : "";
    code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
