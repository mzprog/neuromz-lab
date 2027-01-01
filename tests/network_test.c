/* network_test.c — (round 6c) the network explorer, the Network tab of a model's page: what it shows is what the
 * neuromz program's `show stages`, `show weights --stage` and `show values` show for the same model, here and on a
 * server (which sends only the slices asked for); it is there only where the user's role and the server let it be; it
 * holds no more than its setting lets it, freeing what the view has left. One scenario of those at the end, as
 * connect_test.
 *
 *   network_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define ANN_TOKEN "ann-" TOKEN
#define SENTENCE "The rain\\nin Spain" /* as it is typed: the explorer reads \n as the program does, a line break */
#define SMALL_KB "8" /* a setting that is reached: what is near the view is not all read */

static lab_model_view *one(void) { return &app->models.one; }
static lab_net_view *net(void) { return &one()->net; }
static int has_tab(lab_model_tab tab) { return nodis_node_parent(one()->tab[tab]) != NULL; }
static int said(const char *text) { return outcome_of(&one()->changer, text); }

/* ------------------------------------------------------------- the models */

static char rain[1024], words_file[1024];

static void write_rain(void) {
    static const char line[] = "The rain in Spain fell %d times, %d times in the plain.\n";
    char path[1024], *text = SDL_malloc(200 * (sizeof line + 8)), *to = text;
    int i;
    for (i = 0; i < 200; i++) to += sprintf(to, line, i * 7 % 200, i * i % 97);
    in_dir(path, sizeof path, "rain.txt");
    CHECK(write_private(path, text) == 0);
    SDL_free(text);
    in_dir(rain, sizeof rain, "rain.txt");
}

/* the words of `new` for the model: a BPE text model with two Transformer blocks, whose parts are stages */
#define WORDS_NEW "new", "text", "16", "16:embed", "16", "16", "300:out", "--vocab", rain, "--bpe", "300", \
                  "--seed", "3"

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

/* sam's model `words` in music */
static void with_words(void) {
    const char *const words[] = {WORDS_NEW, "--name", "words", NULL};
    with_server();
    write_rain();
    run_in_music(words);
    work_in_music("token = " TOKEN);
}
/* ann, who only reads in music */
static void with_reader_words(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_words();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
}
/* the same model as a file of this computer */
static void with_local_words(void) {
    const char *args[] = {cli_program, "--profile", "local", "-o", words_file, WORDS_NEW, NULL};
    with_local();
    write_rain();
    in_dir(words_file, sizeof words_file, "words.nmz");
    cli_run(args);
}
/* the same, with a setting that is smaller than what every stage needs together */
static void with_small_setting(void) {
    char *text;
    lab_text both = {0};
    with_local_words();
    text = SDL_LoadFile(conf, NULL);
    CHECK(text != NULL);
    lab_text_say(&both, "explore_memory_kb = " SMALL_KB "\n%s", text ? text : "");
    CHECK(write_private(conf, lab_text_of(&both)) == 0);
    lab_text_free(&both);
    SDL_free(text);
}

/* the program's own words about the model, here or in music */
static void ask_program(const char *const *words) {
    const char *args[24];
    size_t i = 0;
    if (app->status->local) {
        args[i++] = cli_program, args[i++] = "--profile", args[i++] = "local", args[i++] = "-m", args[i++] = words_file;
    } else {
        args[i++] = cli_program, args[i++] = "--profile", args[i++] = "gpu", args[i++] = "--project", args[i++] = "music";
        args[i++] = "-m", args[i++] = "words";
    }
    while (*words && i < COUNT(args) - 1) args[i++] = *words++;
    args[i] = NULL;
    cli_run(args);
}

/* --------------------------------------------------------------- the steps */

static int without_net; /* an older server: the tab is not there, and the steps after go by */

static void go_to_models(void) { click(app->sidemenu.entries[LAB_PAGE_MODELS].button); }
static int is_list(void) { return is_laid_out(app->models.items.table.view) && app->models.items.table.count; }
static void open_words(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, ".");
    if (app->status->local) lab_app_open_file(app, folder, "words");
    else lab_models_page_open(&app->models, "words");
}
static int is_words(void) {
    return !strcmp(one()->name, "words") && is_laid_out(one()->known) &&
           (!app->status->model || !app->status->model->is_partial);
}
static void to_tab(lab_model_tab tab) {
    nodis_node *n = one()->tab[tab];
    int i = 0;
    while ((n = nodis_node_prev_sibling(n)) != NULL) i++;
    lab_check(nodis_node_set_int(one()->tabs, "selected", i ? i - 1 : 1));
    lab_focus(one()->tabs);
    press(i ? SDLK_RIGHT : SDLK_LEFT);
}

static long long loads_before;
static int downloads_before; /* (the page's own: the model's structure, without its weights) */
/* a stage in the bar (which may be scrolled out of view: the focus brings it in), with the keyboard */
static void to_stage(int column) {
    loads_before = net()->loads;
    lab_focus(net()->stage_buttons[column]);
    press(SDLK_RETURN);
}
/* the tab: after Settings, before the text model's tabs; only where the server can */
static void at_words(void) {
    without_net = !app->status->local && !server_has(&gpu, "explore");
    if (without_net) { /* (an older server: the tab is not offered, and the rest is as before) */
        CHECK(!has_tab(LAB_MODEL_NETWORK) && has_tab(LAB_MODEL_SETTINGS));
        return;
    }
    CHECK(has_tab(LAB_MODEL_NETWORK));
    CHECK(nodis_node_prev_sibling(one()->tab[LAB_MODEL_NETWORK]) == one()->tab[LAB_MODEL_SETTINGS]);
    CHECK(!net()->is_open && !net()->is_opening); /* (nothing is read before the tab is chosen) */
    if (!app->status->local) downloads_before = requests_of(&gpu, "models.download");
    to_tab(LAB_MODEL_NETWORK);
}
static int is_drawn(void) { return net()->is_open && net()->jump_to < 0 && net()->dot_count > 0; }
static int is_net_open(void) { return without_net || is_drawn(); }

/* the bar names every stage as the program does, the input first; the view begins at the input */
static void at_open(void) {
    lab_net_view *x = net();
    char line[512];
    int s;
    const char *const words[] = {"show", "stages", NULL};
    if (without_net) return;
    CHECK(x->stage_count > 3 && x->first_column == 0 && x->last_column >= 1);
    CHECK(x->reads_text && in_window(x->sentence));
    CHECK(!nodis_node_parent(x->loader) && x->jump_ms >= 0);
    ask_program(words);
    CHECK(says(x->stage_buttons[0], "text", "input"));
    for (s = 0; s < x->stage_count; s++) {
        CHECK(says(x->stage_buttons[s + 1], "text", x->stages[s].name));
        snprintf(line, sizeof line, "%s", x->stages[s].name);
        CHECK(cli_says(line));
    }
    CHECK(has(x->facts, "explore_memory_kb"));
    to_stage(x->stage_count); /* (the last one) */
}
static int is_jumped(void) {
    return without_net || (is_drawn() && net()->loads > loads_before && net()->last_column == net()->stage_count);
}

/* a dot of this column that is drawn: its graph node, -1: none */
static int dot_of(int column) {
    size_t i;
    for (i = 0; i < net()->dot_count; i++)
        if (net()->dots[i].column == column) return (int)i;
    return -1;
}
static void click_dot(int id) {
    nodis_rect r = nodis_node_rect(net()->graph);
    double px = 0, py = 0, d = theme->spacing[6];
    CHECK(nodis_graph_get_node_position(net()->graph, id, &px, &py) == NODIS_OK);
    click_at((float)(r.x + px + d / 2), (float)(r.y + py + d / 2), 1, SDL_KMOD_NONE);
}

static int chosen_stage = -1;
static long long chosen_unit;
/* the stage that it went to is in view, a third of the view in: its sources before it; a neuron of it is clicked */
static void at_jumped(void) {
    lab_net_view *x = net();
    int id;
    if (without_net) return;
    CHECK(x->first_column < x->stage_count && !nodis_node_parent(x->loader));
    CHECK(x->jump_ms >= 0);
    chosen_stage = x->stage_count - 1;
    id = dot_of(x->stage_count);
    CHECK(id >= 0);
    chosen_unit = x->dots[id].unit;
    click_dot(id);
}
static int is_neuron_shown(void) {
    return without_net || (net()->chosen.column == chosen_stage + 1 && has(net()->info, "Neuron"));
}
/* its bias, as the program shows it */
static void at_neuron(void) {
    lab_net_view *x = net();
    const lab_net_stage *st;
    char units[64], want[128];
    if (without_net) return;
    st = &x->stages[chosen_stage];
    snprintf(want, sizeof want, "Neuron %lld of %lld of %s: ", chosen_unit + 1, st->units, st->name);
    CHECK(has(x->info, want));
    if (st->has_bias) {
        char stage[32];
        const char *words[] = {"show", "weights", "--stage", stage, "--units", units, NULL};
        const char *text = texts(x->info), *b = strstr(text, "bias ");
        snprintf(stage, sizeof stage, "%d", chosen_stage + 1);
        snprintf(units, sizeof units, "%lld-%lld", chosen_unit + 1, chosen_unit + 1);
        CHECK(b != NULL);
        ask_program(words);
        if (b) {
            snprintf(want, sizeof want, " %.*s", (int)strcspn(b + 5, " ·"), b + 5);
            CHECK(cli_says(want));
        }
    } else {
        CHECK(has(x->info, "no bias"));
    }
}

/* the middle of a line that is drawn, into a column whose source shows: the one clicked */
static size_t line_clicked;
static void click_line(void) {
    lab_net_view *x = net();
    nodis_rect r = nodis_node_rect(x->graph);
    double d = theme->spacing[6], ax, ay, bx, by, p0x, p0y, p6x, p6y, pull, mx, my;
    size_t i;
    for (i = 0; i < x->line_count; i++)
        if (x->stages[x->lines[i].stage].links != LAB_LINKS_NONE) break;
    CHECK(i < x->line_count);
    if (i >= x->line_count) return;
    line_clicked = i;
    CHECK(nodis_graph_get_node_position(x->graph, x->lines[i].from, &ax, &ay) == NODIS_OK);
    CHECK(nodis_graph_get_node_position(x->graph, x->lines[i].to, &bx, &by) == NODIS_OK);
    p0x = ax + d, p0y = ay + d / 2, p6x = bx - 8, p6y = by + d / 2; /* (the arrowhead of a line 2 wide: 8) */
    pull = fmax((p6x - p0x) / 2, 40 - (p6x - p0x) / 2);
    mx = 0.125 * p0x + 0.375 * (p0x + pull) + 0.375 * (p6x - pull) + 0.125 * p6x; /* (the curve at its middle) */
    my = 0.5 * p0y + 0.5 * p6y;
    click_at((float)(r.x + mx), (float)(r.y + my), 1, SDL_KMOD_NONE);
}
static void to_start(void) {
    if (without_net) return;
    to_stage(1);
}
static int is_at_start(void) { return without_net || (is_drawn() && net()->first_column <= 1); }
static void at_start(void) {
    if (without_net) return;
    click_line();
}
static int is_line_shown(void) { return without_net || (net()->has_chosen_line && has(net()->info, "The line from")); }
/* its weight, as the program shows it */
static void at_line(void) {
    lab_net_view *x = net();
    const lab_net_line *l = &x->chosen_line;
    const lab_net_stage *st;
    char stage[32], units[64], inputs[64], want[128];
    const char *text, *w;
    if (without_net) return;
    st = &x->stages[l->stage];
    snprintf(stage, sizeof stage, "%d", l->stage + 1);
    snprintf(units, sizeof units, "%lld-%lld", l->unit + 1, l->unit + 1);
    if (st->links == LAB_LINKS_TABLE) snprintf(inputs, sizeof inputs, "%lld-%lld", l->input, l->input);
    else snprintf(inputs, sizeof inputs, "%lld-%lld", l->input + 1, l->input + 1);
    {
        const char *with_inputs[] = {"show", "weights", "--stage", stage, "--units", units,
                                     st->links == LAB_LINKS_TABLE ? "--tokens" : "--inputs", inputs, NULL};
        const char *alone[] = {"show", "weights", "--stage", stage, "--units", units, NULL};
        ask_program(st->links == LAB_LINKS_ONE_TO_ONE ? alone : with_inputs);
    }
    text = texts(x->info);
    w = strstr(text, "weight ");
    CHECK(w != NULL);
    if (w) {
        snprintf(want, sizeof want, " %s", w + 7);
        CHECK(cli_says(want));
    }
    write_in(x->sentence, SENTENCE);
    click(x->run);
}

/* the values of the first neuron of a stage that has them: it is chosen */
static int values_stage = -1;
static long long values_unit;
static int are_values(void) {
    lab_net_view *x = net();
    size_t i;
    if (without_net) return 1;
    if (!x->label_count || x->values_tag || !x->lit) return 0;
    for (i = 0; i < x->dot_count; i++)
        if (x->dots[i].column > 0 && x->stages[x->dots[i].column - 1].has_values) return 1;
    return 0;
}
static void at_values(void) {
    lab_net_view *x = net();
    size_t i;
    char line[1024];
    lab_text tokens = {0};
    const char *const words[] = {"show", "stages", NULL};
    if (without_net) return;
    (void)words;
    CHECK(x->text && memchr(x->text, '\n', x->text_n) && !strstr(x->text, "\\n")); /* (as the program reads it) */
    for (i = 0; i < x->label_count; i++) lab_text_say(&tokens, " %s", x->labels[i]);
    snprintf(line, sizeof line, "The text in %zu tokens:%s", x->label_count, lab_text_of(&tokens));
    lab_text_free(&tokens);
    {
        char stage[32];
        const char *show[] = {"show", "values", "--text", SENTENCE, "--stage", stage, NULL};
        for (i = 0; i < x->dot_count; i++)
            if (x->dots[i].column > 0 && x->stages[x->dots[i].column - 1].has_values) break;
        values_stage = x->dots[i].column - 1;
        values_unit = x->dots[i].unit;
        snprintf(stage, sizeof stage, "%d", values_stage + 1);
        ask_program(show);
        CHECK(cli_says(line));
        click_dot((int)i);
    }
    CHECK(x->read_pos == (long long)x->label_count - 1); /* (the last token, at first) */
}
static int is_values_shown(void) { return without_net || (net()->chosen.column == values_stage + 1 && has(net()->info, " A ")); }
/* the Input, Z and A of the neuron, as the program shows them at the last token; then another token */
static void check_values(const char *pos) {
    lab_net_view *x = net();
    char stage[32], units[64], want[256];
    const char *text = texts(x->info), *at = strstr(text, "Input ");
    double in = 0, z = 0, a = 0;
    const char *show[] = {"show", "values", "--text", SENTENCE, "--pos", pos, "--stage", stage, "--units", units, NULL};
    snprintf(stage, sizeof stage, "%d", values_stage + 1);
    snprintf(units, sizeof units, "%lld-%lld", values_unit + 1, values_unit + 1);
    CHECK(at && sscanf(at, "Input %lf, Z %lf, A %lf", &in, &z, &a) == 3);
    ask_program(show);
    snprintf(want, sizeof want, " %12.6g %12.6g %12.6g", in, z, a);
    CHECK(cli_says(want));
}
static void at_values_shown(void) {
    if (without_net) return;
    check_values("-1");
    choose_in(net()->pick, "0. The");
}
static int is_first_token(void) {
    return without_net || (net()->read_pos == 0 && !net()->values_tag && has(net()->info, "at token 0 "));
}
static void at_first_token(void) {
    if (without_net) { /* (an older server: nothing was shown, and nothing was asked) */
        CHECK(requests_of(&gpu, "models.stages") == 0);
        close_window();
        return;
    }
    check_values("0");
    if (!app->status->local) { /* the server sent slices: the model never came whole */
        CHECK(requests_of(&gpu, "models.stages") >= 1);
        CHECK(requests_of(&gpu, "models.stage_weights") >= 2);
        CHECK(requests_of(&gpu, "models.stage_values") >= 2);
        CHECK(requests_of(&gpu, "models.download") == downloads_before);
    }
    close_window();
}

/* --- the walk through every stage, within a setting smaller than all of them need */

static int walked, shorts;
static size_t most_seen;
/* nothing is held of a stage that is not near the view */
static void check_held(void) {
    lab_net_view *x = net();
    const lab_net_held *h;
    int near = x->last_column - x->first_column + 1;
    CHECK(x->held_numbers <= x->most_numbers && x->peak_numbers <= x->most_numbers);
    CHECK(x->most_numbers == (size_t)atoi(SMALL_KB) * 1024 / sizeof(float));
    for (h = x->held; h; h = h->next) /* (what is on its way is freed when it comes) */
        if (!h->tag) CHECK(h->slice.stage + 1 >= x->first_column - near && h->slice.stage + 1 <= x->last_column + near);
    if (x->held_numbers > most_seen) most_seen = x->held_numbers;
    if (x->is_short) CHECK(has(x->facts, "not all that is in view fits")), shorts++;
}
static void at_walk_open(void) {
    if (without_net) return;
    check_held();
    walked = 1;
    to_stage(walked);
}
static int is_walked(void) {
    return is_drawn() && net()->loads > loads_before && net()->first_column <= walked && net()->last_column >= walked;
}
static void walk_on(void);
static int is_walk_over(void) { return walked > net()->stage_count; }
static void walk_on(void) {
    check_held();
    if (++walked > net()->stage_count) return;
    to_stage(walked);
}
static int walk_step(void) {
    if (is_walk_over()) return 1;
    if (!is_walked()) return 0;
    walk_on();
    return is_walk_over();
}
/* every stage was in view, and no more than the setting was held at any time; what it left was freed */
static void at_walked(void) {
    lab_net_view *x = net();
    CHECK(walked == x->stage_count + 1);
    CHECK(x->peak_numbers <= x->most_numbers && most_seen > 0);
    CHECK(x->peak_numbers * 2 > x->most_numbers); /* (the setting was reached: what was near was not all read) */
    CHECK(has(x->facts, "explore_memory_kb"));
    fprintf(stderr, "network-memory: %d stages walked; it held at most %zu numbers, %zu at a time were let; %d views "
                    "did not fit\n", x->stage_count, x->peak_numbers, x->most_numbers, shorts);
    close_window();
}

/* --- a reader may look too */

static void at_reader_open(void) {
    if (!without_net) CHECK(net()->stage_count > 3 && net()->dot_count > 0);
    close_window();
}

static const scenario scenarios[] = {
    {"network", with_words, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_list, open_words}, {is_words, at_words}, {is_net_open, at_open},
      {is_jumped, at_jumped}, {is_neuron_shown, at_neuron}, {is_neuron_shown, to_start}, {is_at_start, at_start},
      {is_line_shown, at_line}, {are_values, at_values}, {is_values_shown, at_values_shown},
      {is_first_token, at_first_token}}},
    {"network-local", with_local_words, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_words}, {is_net_open, at_open}, {is_jumped, at_jumped},
      {is_neuron_shown, at_neuron}, {is_neuron_shown, to_start}, {is_at_start, at_start}, {is_line_shown, at_line},
      {are_values, at_values}, {is_values_shown, at_values_shown}, {is_first_token, at_first_token}}},
    {"network-memory", with_small_setting, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, at_words}, {is_net_open, at_walk_open}, {walk_step, at_walked}}},
    {"network-reader", with_reader_words, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_list, open_words}, {is_words, at_words}, {is_net_open, at_reader_open}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    (void)said;
    return code;
}
