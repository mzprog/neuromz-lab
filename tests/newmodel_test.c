/* newmodel_test.c — the New model page against the neuromz program: a model of every kind is built as a user does it,
 * with the mouse and the keyboard; the program makes one with the command that the page shows, and both are the same to
 * the last bit. What is wrong with a model is said beside it, and then nothing can be created.
 *
 *   newmodel_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR        (see run_scenario) */
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 60000
#define PHASE_MS 100000 /* a part of the making of a model, also under Valgrind */
#define ANN_TOKEN "lab-test-token-of-ann-0123456789"

static lab_newmodel *page(void) { return &app->new_model; }

/* ------------------------------------------------------------- the server */

static void with_music(void) {
    char state[1024];
    gpu.others = "ann train " ANN_TOKEN "\n";
    with_server();
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

static void write_text(const char *name) {
    static const char line[] = "The rain in Spain fell %d times, %d times in the plain. \xc3\xa9t\xc3\xa9\n";
    char path[1024], *text = SDL_malloc(200 * (sizeof line + 8)), *to = text;
    int i;
    for (i = 0; i < 200; i++) to += sprintf(to, line, i * 7 % 200, i * i % 97);
    in_dir(path, sizeof path, name);
    CHECK(write_private(path, text) == 0);
    SDL_free(text);
}
static void with_text(void) {
    with_music();
    write_text("rain.txt");
}

/* ------------------------------------------------------- what the user does */

typedef enum what {
    END = 0,
    TYPE,   /* into the field with this name; one that is a path: of a file in the test's folder */
    MORE,   /* into the field beside a choice */
    CHOOSE, /* in the dropdown with this name */
    TICK,   /* the checkbox */
    ROW,    /* the layer that has this number in the list "image", "text" or "" */
    ADD,    /* to that list, a layer of this kind */
    INSIDE, /* to the chosen group */
    PRESS   /* the button with this text, of the chosen layer */
} what;

typedef struct deed {
    what what;
    const char *where, *value;
} deed;

static const deed *deeds; /* those to do */
static int at_deed, waited, is_picking;

static lab_layerlist *list_of(const char *name) {
    return &page()->layers.lists[!strcmp(name, "image") ? LAB_LAYERS_IMAGE : !strcmp(name, "text") ? LAB_LAYERS_TEXT
                                                                                                   : LAB_LAYERS_MAIN];
}

static nodis_node *row_of(const char *list, const char *number) {
    nodis_node *n = nodis_node_first_child(list_of(list)->rows);
    int i = atoi(number);
    while (n && --i > 0) n = nodis_node_next_sibling(n);
    CHECK(n != NULL);
    return n;
}

static int is_called(const lab_entry *e, const char *name) {
    const char *label = e->field->label;
    if (e == &page()->size) nodis_node_get_string(nodis_node_first_child(e->view), "text", &label);
    return e->view && in_window(e->view) && !strcmp(label, name);
}

/* the field with this name, of the chosen layer before all others */
static lab_entry *field_of(const char *name) {
    lab_newmodel *p = page();
    lab_entry *const model[] = {&p->kind, &p->preset, &p->name, &p->folder, &p->size, &p->image, &p->first,
                                &p->overwrite};
    size_t i;
    for (i = 0; i < (size_t)p->layers.entry_count; i++)
        if (is_called(&p->layers.entries[i], name)) return &p->layers.entries[i];
    for (i = 0; i < COUNT(model); i++)
        if (is_called(model[i], name)) return model[i];
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        if (is_called(&p->options[i], name)) return &p->options[i];
    fprintf(stderr, "  there is no field \"%s\"\n", name);
    CHECK(!"the field is there");
    return &p->name;
}

static void press_button(const char *text) {
    const lab_layerform *f = &page()->layers;
    nodis_node *const all[] = {f->up, f->down, f->repeat, f->remove, f->inside};
    size_t i;
    for (i = 0; i < COUNT(all); i++) {
        if (!all[i] || strcmp(texts(all[i]) + 1, text)) continue;
        activate(all[i], SDLK_RETURN);
        return;
    }
    CHECK(!"the button is there");
}

static void pick_kind(lab_layerlist *l, const char *name) {
    nodis_node *n = nodis_node_first_child(l->menu);
    press(SDLK_HOME);
    for (; n && strcmp(texts(n) + 1, name); n = nodis_node_next_sibling(n)) press(SDLK_DOWN);
    CHECK(n != NULL);
    press(SDLK_RETURN);
}

static void act_out(const deed *d) {
    static char path[1024];
    lab_entry *e;
    switch (d->what) {
    case TYPE:
        if (!strcmp(d->where, "times")) {
            write_in(page()->layers.times, d->value);
            return;
        }
        e = field_of(d->where);
        in_dir(path, sizeof path, d->value);
        write_in(e->control, e->field->type == LAB_FIELD_FILE && *d->value ? path : d->value);
        break;
    case MORE: write_in(field_of(d->where)->more, d->value); break;
    case CHOOSE: choose_in(field_of(d->where)->control, d->value); break;
    case TICK: activate(field_of(d->where)->control, SDLK_SPACE); break;
    case ROW: activate(nodis_node_first_child(row_of(d->where, d->value)), SDLK_RETURN); break;
    case ADD: activate(list_of(d->where)->add, SDLK_RETURN); break;
    case INSIDE: activate(page()->layers.inside, SDLK_RETURN); break;
    default: press_button(d->value); break;
    }
}

/* Do them, one after the other, each when the window has shown what the one before did. */
static void start_deeds(const deed *all) {
    deeds = all;
    at_deed = waited = is_picking = 0;
}
static int are_deeds_done(void) {
    const deed *d = &deeds[at_deed];
    lab_layerlist *l;
    if (waited++ < 4) return 0;
    if (d->what == END) return 1;
    waited = 0;
    if (is_picking) {
        l = d->what == ADD ? list_of(d->where) : &page()->layers.lists[page()->layers.at];
        CHECK(nodis_node_state(l->menu) & NODIS_STATE_OPEN);
        pick_kind(l, d->value);
        is_picking = 0;
        at_deed++;
        return 0;
    }
    act_out(d);
    is_picking = d->what == ADD || d->what == INSIDE;
    at_deed += !is_picking;
    return 0;
}

/* ------------------------------------------------------- what the page says */

static int is_checked(void) { return page()->is_known && !page()->timer && !nodis_node_parent(page()->busy); }
static int may_create(void) {
    return in_window(page()->create) && !(nodis_node_state(page()->create) & NODIS_STATE_DISABLED);
}

static void copy_command(void) { copy_text(page()->command.text); }

/* the parameters that the page says, as "17 " of "17 parameters", which the program says, too */
static void read_count(char *out, size_t n) {
    const char *text = "";
    nodis_node_get_string(page()->outcome, "text", &text);
    snprintf(out, n, "%.*s", (int)strcspn(text, "p"), text);
}
/* Give the program's own prompt this line; what it says is valid until the next call. */
static const char *at_prompt(const char *line) {
    static char *said;
    const char *const remote[] = {cli_program, "--profile", "gpu", "--project", "music", NULL};
    const char *const local[] = {cli_program, NULL};
    char input[4300];
    int code = -1;
    SDL_free(said);
    snprintf(input, sizeof input, "%s\n", line);
    said = run_program(app->status->local ? local : remote, input, &code);
    CHECK(said && code == 0);
    if (said && (code || strstr(said, "error:"))) fprintf(stderr, "  %s\n  the program says: %s\n", line, said);
    return said ? said : "";
}

/* ------------------------------------------------- a model of every kind */

typedef struct example {
    const char *kind;
    const deed *deeds;
    const char *command; /* that the page shows then, without its name */
} example;

static const deed small_deeds[] = {{ROW, "", "1"}, {TYPE, "times", "2"}, {PRESS, "", "Repeat"}, {TYPE, "Seed", "7"},
                                   {END, NULL, NULL}};
static const deed numbers_deeds[] = {
    {TYPE, "Numbers in a row of data", "4"},
    {ROW, "", "1"}, {TYPE, "Neurons", "16"}, {CHOOSE, "Activation", "leaky_relu"}, {MORE, "Activation", "0.1"},
    {CHOOSE, "First weights", "he"},
    {ADD, "", "Batch normalization"}, {TYPE, "Momentum", "0.2"}, {TYPE, "Epsilon", "1e-4"},
    {ADD, "", "Dropout"}, {TYPE, "Rate", "0.25"},
    {ADD, "", "Residual group"}, {INSIDE, "", "Dense"}, {CHOOSE, "Activation", "relu"}, {ADD, "", "Dense"},
    {ROW, "", "7"}, {TYPE, "Neurons", "3"}, {CHOOSE, "Activation", "softmax"},
    {CHOOSE, "Loss", "ce: cross entropy"}, {CHOOSE, "Optimizer", "adamw"}, {TYPE, "Learning rate", "0.01"},
    {CHOOSE, "Schedule", "warmup-cosine"}, {TYPE, "Warm-up: batches, or 5%", "5%"},
    {TYPE, "Lowest rate, or 10%", "10%"}, {TICK, "Decay all weights", ""}, {TYPE, "Weight decay", "0.01"},
    {CHOOSE, "Shuffle", "off"}, {CHOOSE, "Normalization of inputs", "zscore"}, {TYPE, "Batch size", "8"},
    {TYPE, "Epochs", "20"}, {TYPE, "Part for validation", "0.25"}, {TYPE, "Epochs without progress", "3"},
    {TYPE, "Largest gradient", "1"}, {TYPE, "Seed", "7"}, {END, NULL, NULL}};
static const deed image_deeds[] = {
    {CHOOSE, "Kind", "Image"}, {TYPE, "Channels x height x width", "3x32x32"},
    {ROW, "", "1"}, {TYPE, "Filters", "16"}, {TYPE, "Zeros around", "same"}, {CHOOSE, "Activation", "relu"},
    {ADD, "", "Batch normalization"},
    {ROW, "", "3"}, {TYPE, "Channels", "16"}, {TYPE, "Stride", "2"}, {CHOOSE, "Takes", "the mean"},
    {TYPE, "Seed", "7"}, {END, NULL, NULL}};
static const deed squares_deeds[] = {
    {CHOOSE, "Kind", "Image"}, {TYPE, "Channels x height x width", "3x32x32"},
    {ROW, "", "1"}, {PRESS, "", "Delete"}, {ROW, "", "1"}, {PRESS, "", "Delete"},
    {ROW, "", "1"}, {ADD, "", "Squares of the image"}, {TYPE, "Width", "64"}, {CHOOSE, "Positions", "sine waves"},
    {PRESS, "", "Move up"}, {ADD, "", "Transformer block"}, {TYPE, "Heads", "2"},
    {CHOOSE, "A position sees", "full: all of them"}, {ADD, "", "The mean of the steps"}, {TYPE, "Seed", "7"},
    {END, NULL, NULL}};
static const deed drawing_deeds[] = {
    {CHOOSE, "Kind", "Image"}, {TYPE, "Channels x height x width", "3x16x16"},
    {ROW, "", "3"}, {PRESS, "", "Delete"}, {ROW, "", "2"}, {PRESS, "", "Delete"}, {ROW, "", "1"},
    {ADD, "", "Convolution"}, {TYPE, "Filters", "3"}, {ADD, "", "Residual group"},
    {PRESS, "", "Move up"}, {PRESS, "", "Move up"},
    {ROW, "", "2"}, {PRESS, "", "Move up"}, {ROW, "", "3"}, {PRESS, "", "Move up"}, {ROW, "", "1"},
    {ADD, "", "Output: an image"}, {TYPE, "Channels", "3"}, {CHOOSE, "Loss", "l1: absolute error"},
    {TYPE, "Seed", "7"}, {END, NULL, NULL}};
static const deed series_deeds[] = {
    {CHOOSE, "Kind", "Time series"}, {TYPE, "Steps x features", "12x5"},
    {ROW, "", "1"}, {PRESS, "", "Delete"}, {ROW, "", "1"}, {ADD, "", "Projection of the steps"},
    {PRESS, "", "Move up"}, {ADD, "", "Transformer block"}, {ADD, "", "GRU"}, {CHOOSE, "First weights", "orthogonal"},
    {ROW, "", "4"}, {ADD, "", "Dense"}, {TYPE, "Neurons", "16"}, {CHOOSE, "Activation", "relu"},
    {CHOOSE, "Loss", "huber"}, {MORE, "Loss", "2"}, {TYPE, "Seed", "7"}, {END, NULL, NULL}};
static const deed text_deeds[] = {
    {CHOOSE, "Kind", "Text"}, {TYPE, "Longest text", "64"},
    {ROW, "", "3"}, {PRESS, "", "Delete"}, {ROW, "", "2"}, {PRESS, "", "Delete"},
    {ROW, "", "1"}, {TYPE, "Width", "32"}, {CHOOSE, "Positions", "sine waves"},
    {ADD, "", "Transformer block"}, {ADD, "", "LSTM"}, {TYPE, "Forget bias", "2"}, {ADD, "", "RNN"},
    {ROW, "", "5"}, {TICK, "A table of its own", ""},
    {TYPE, "Length", "50"}, {TYPE, "Temperature", "0.5"}, {TYPE, "Stops at this text", "it's over"},
    {TYPE, "Before a user's message", "User:\\n"}, {TYPE, "Before its answer", "Model: #"}, {TYPE, "Seed", "7"},
    {END, NULL, NULL}};
static const deed about_deeds[] = {
    {CHOOSE, "Kind", "Text about an image"}, {TYPE, "Longest text", "20"}, {TYPE, "Image: channels x h x w", "1x16x16"},
    {ROW, "image", "2"}, {TYPE, "Heads", "2"}, {TYPE, "Dropout", "0.1"}, {ADD, "image", "Residual group"},
    {INSIDE, "", "Transformer block"},
    {ROW, "text", "1"}, {CHOOSE, "First weights", "xavier"},
    {ROW, "", "1"}, {TYPE, "Inner width", "100"}, {CHOOSE, "Activation", "relu"}, {TYPE, "times", "3"},
    {PRESS, "", "Repeat"}, {ROW, "", "4"}, {TICK, "No bias", ""}, {TYPE, "Seed", "7"}, {END, NULL, NULL}};
static const deed diffusion_deeds[] = {
    {CHOOSE, "Kind", "Image from a text"}, {TYPE, "Longest text", "20"},
    {TYPE, "Image: channels x h x w", "1x16x16"},
    {CHOOSE, "Comes first", "The image"}, {ADD, "", "Transformer block"},
    {CHOOSE, "A position sees", "full: all of them"}, {TYPE, "Width of a head", "32"},
    {ROW, "", "3"}, {TYPE, "Channels", "1"}, {ROW, "", "4"}, {TYPE, "Channels", "1"}, {TYPE, "Seed", "7"},
    {END, NULL, NULL}};

static const example examples[] = {
    {"Numbers", small_deeds, "new 2 4 4 1 --seed 7"},
    {"Numbers", numbers_deeds,
     "new 4 16:leaky_relu=0.1:he 16:bn:momentum=0.2:eps=1e-4 16:dropout:rate=0.25 'res( 16:relu 16 )' 3:softmax --loss "
     "ce --normalize zscore --seed 7 --optimizer adamw --weight-decay 0.01 --decay-all --clip 1 --lr 0.01 --schedule "
     "warmup-cosine --warmup 5% --min-lr 10% --batch 8 --epochs 20 --no-shuffle --val 0.25 --patience 3"},
    {"Image", image_deeds,
     "new 3x32x32 16:conv:k=3:pad=same:relu 16:bn 16:pool:k=2:stride=2:avg 10:softmax --seed 7"},
    {"Image", squares_deeds,
     "new 3x32x32 64:patch:k=8:pos=sin 64:heads=2:attn=full 64:mean 10:softmax --seed 7"},
    {"Image", drawing_deeds, "new 3x16x16 'res( 8:conv:k=3 3:conv:k=3 )' 3:out --loss l1 --seed 7"},
    {"Time series", series_deeds,
     "new 12x5 32:proj 32 32:gru:orthogonal 32:last 16:relu 1 --loss huber:delta=2 --seed 7"},
    {"Text", text_deeds,
     "new text 64 32:embed:pos=sin 32 32:lstm:forget_bias=2 32:rnn 96:out:untied --length 50 --temperature 0.5 "
     "--end 'it'\"'\"'s over' --chat-user 'User:\\n' --chat-agent 'Model: #' --seed 7"},
    {"Text about an image", about_deeds,
     "new 'join( image 1x16x16 64:patch:k=8 64:heads=2:dropout=0.1:attn=full res( 64 ) + text 20 64:embed:xavier )' "
     "64:ff=100:relu:attn=prefix 64:ff=100:relu:attn=prefix 64:ff=100:relu:attn=prefix 96:out:nobias --seed 7"},
    {"Image from a text", diffusion_deeds,
     "new 'join( image 1x16x16 64:patch:k=8 + text 20 64:embed )' 64:attn=full 64:head_dim=32:attn=full "
     "1:unpatch:k=8 1:out --diffusion --seed 7"},
};

static size_t at_example, last_example;
static int phase;
static Uint64 phase_since;
static char count_shown[40];
static deed naming[2]; /* the name, at the end */

static void open_page(void) {
    lab_app_show_top(app, LAB_PAGE_MODELS);
    activate(app->models.new_model, SDLK_RETURN);
}

/* what is there at first: no field has anything, and the model is the small one of its kind */
static void start_example(void) {
    lab_spec_free(&page()->spec);
    CHECK(!lab_spec_init(&page()->spec));
    page()->layers.is_chosen = 0;
    lab_entry_set(&page()->kind, "0", ""); /* (as the spec has it) */
    choose_in(page()->kind.control, "Text");
}

static int is_model_shown(const char *name) {
    const lab_model_view *v = &app->models.one;
    return app->pages.current == LAB_PAGE_MODELS && !strcmp(v->name, name) && is_laid_out(v->known);
}

/* the program's text has the count, with or without the commas */
static int says_count(const char *said, const char *count) {
    char plain[80], *to = plain;
    const char *at;
    for (at = count; *at; at++)
        if (*at != ',') *to++ = *at;
    *to = '\0';
    if (strstr(said, count) || strstr(said, plain)) return 1;
    fprintf(stderr, "  \"%s\" is not in: %s\n", count, said);
    return 0;
}

/* the model that the program makes from the same line, under another name */
static void compare(const example *x, const char *name) {
    char line[4200], other[80], params[80];
    const char *said;
    snprintf(line, sizeof line, "%s --name %s", x->command, name);
    CHECK(same_text(copied, line));
    snprintf(other, sizeof other, "%s-cli", name);
    snprintf(line, sizeof line, "%s --name %s", x->command, other);
    said = at_prompt(line);
    snprintf(params, sizeof params, "%sparameters", count_shown);
    CHECK(says_count(said, params));
    CHECK(same_models(name, other));
}

/* from the first of the examples of this kind on, all of them */
static void start_kind(const char *kind) {
    for (at_example = 0; strcmp(examples[at_example].kind, kind);) at_example++;
    for (last_example = at_example; last_example < COUNT(examples) && !strcmp(examples[last_example].kind, kind);)
        last_example++;
    phase_since = SDL_GetTicks();
}
static void make_numbers(void) { start_kind("Numbers"); }
static void make_images(void) { start_kind("Image"); }
static void make_series(void) { start_kind("Time series"); }
static void make_text(void) { start_kind("Text"); }
static void make_about(void) { start_kind("Text about an image"); }
static void make_drawing(void) { start_kind("Image from a text"); }

/* each: build it, look at it, create it, and compare it with the program's; one part at a time */
static int are_all_made(void) {
    static char name[40];
    const example *x = &examples[at_example];
    if (at_example == last_example) return 1;
    if (SDL_GetTicks() > phase_since + PHASE_MS) {
        fprintf(stderr, "  %s: it does not go on at %d.%d; the page says %s\n", x->command, phase, at_deed,
                texts(page()->outcome));
        CHECK(!"the next part comes in time");
        return 1;
    }
    snprintf(name, sizeof name, "made-%d", (int)at_example);
    switch (phase) {
    case 0: open_page(); break;
    case 1:
        if (app->pages.current != LAB_PAGE_NEW_MODEL) return 0;
        start_example();
        break;
    case 2:
        if (page()->spec.kind != LAB_MODEL_TEXT || !is_checked()) return 0;
        choose_in(page()->kind.control, x->kind);
        break;
    case 3:
        if (strcmp(lab_model_kind_name(page()->spec.kind), x->kind) || !is_checked()) return 0;
        lab_check(nodis_node_set_state(page()->training, NODIS_STATE_OPEN));
        start_deeds(x->deeds);
        break;
    case 4:
        if (!are_deeds_done()) return 0;
        naming[0].what = TYPE;
        naming[0].where = "Name";
        naming[0].value = name;
        start_deeds(naming);
        break;
    case 5:
        if (!are_deeds_done() || !is_checked()) return 0;
        CHECK(may_create());
        if (!may_create()) fprintf(stderr, "  %s: %s\n", x->command, texts(page()->outcome));
        read_count(count_shown, sizeof count_shown);
        copy_command();
        break;
    case 6:
        if (!is_text_copied()) return 0;
        activate(page()->create, SDLK_RETURN);
        break;
    default:
        if (!is_model_shown(name)) return 0;
        compare(x, name);
        phase = -1;
        at_example++;
    }
    phase++;
    phase_since = SDL_GetTicks();
    return 0;
}

/* ----------------------------------------------- one thing after the other */

/* Do these, with all fields in view, then wait for the check. */
static int is_doing;
static void do_these(const deed *all) {
    lab_check(nodis_node_set_state(page()->training, NODIS_STATE_OPEN));
    is_doing = 1;
    start_deeds(all);
}
static int is_done(void) {
    if (is_doing && !are_deeds_done()) return 0;
    is_doing = 0;
    return is_checked();
}

/* a command that the page shows after these deeds */
typedef struct change {
    const deed *deeds;
    const char *command;
} change;
static const change *changes;
static size_t at_change, change_count;
static int is_told; /* the command is being copied */
static void start_changes(const change *all, size_t count) {
    changes = all;
    change_count = count;
    at_change = 0;
    is_told = 0;
    do_these(all->deeds);
}
static int are_changes_done(void) {
    if (at_change == change_count) return 1;
    if (!is_told) {
        if (!is_done()) return 0;
        copy_command();
        is_told = 1;
        return 0;
    }
    if (!is_text_copied()) return 0;
    CHECK(same_text(copied, changes[at_change].command));
    is_told = 0;
    if (++at_change < change_count) do_these(changes[at_change].deeds);
    return 0;
}

/* ------------------------------------------------------------- the layers */

static const deed go_down[] = {{ROW, "", "1"}, {ADD, "", "Residual group"}, {INSIDE, "", "Dense"},
                               {TYPE, "Neurons", "7"}, {END, NULL, NULL}};
static const deed up_and_out[] = {{PRESS, "", "Move up"}, {END, NULL, NULL}};
static const deed up_again[] = {{PRESS, "", "Move up"}, {END, NULL, NULL}};
static const deed at_top[] = {{PRESS, "", "Move up"}, {PRESS, "", "Move up"}, {END, NULL, NULL}};
static const deed back_in[] = {{PRESS, "", "Move down"}, {PRESS, "", "Move down"}, {END, NULL, NULL}};
static const deed group_up[] = {{ROW, "", "2"}, {PRESS, "", "Move up"}, {END, NULL, NULL}};
static const deed group_twice[] = {{PRESS, "", "Repeat"}, {END, NULL, NULL}};
static const deed group_gone[] = {{PRESS, "", "Delete"}, {END, NULL, NULL}};
static const deed nested[] = {{ROW, "", "1"}, {INSIDE, "", "Residual group"}, {INSIDE, "", "Dense"},
                              {PRESS, "", "Move down"}, {END, NULL, NULL}};
static const change moves[] = {
    {go_down, "new 2 4 'res( 7 )' 1"},
    {up_and_out, "new 2 4 7 'res( )' 1"},
    {up_again, "new 2 7 4 'res( )' 1"},
    {at_top, "new 2 7 4 'res( )' 1"},
    {back_in, "new 2 4 'res( 7 )' 1"},
    {group_up, "new 2 'res( 7 )' 4 1"},
    {group_twice, "new 2 'res( 7 )' 'res( 7 )' 4 1"},
    {group_gone, "new 2 'res( 7 )' 4 1"},
    {nested, "new 2 'res( 7 res( ) 7 )' 4 1"},
};
static void start_moves(void) { start_changes(moves, COUNT(moves)); }

/* a model with a thousand layers: the window does not wait for it */
static const deed thousand[] = {{ROW, "", "1"}, {PRESS, "", "Delete"}, {ROW, "", "1"}, {TYPE, "times", "1000"},
                                {PRESS, "", "Repeat"}, {END, NULL, NULL}};
static const deed in_thousand[] = {{TYPE, "Seed", "7"}, {TYPE, "Neurons", "1"}, {END, NULL, NULL}};
static void make_thousand(void) { do_these(thousand); }
static void edit_thousand(void) {
    CHECK(page()->spec.bodies[LAB_MODEL_NUMBERS].layers[LAB_LAYERS_MAIN].count == 1001);
    measure_passes();
    do_these(in_thousand);
}
static void at_thousand(void) {
    printf("a thousand layers: %.0f ms\n", longest_pass_ms());
    CHECK(longest_pass_ms() < 4 * SMOOTH_MS && may_create());
    close_window();
}

/* -------------------------------------------------------- what is wrong */

typedef struct mistake {
    const deed *deeds;
    const char *field; /* beside this one it is said; "3": beside this layer; NULL: only under the form */
    const char *why;
    int is_only_here;  /* the program is not asked: it has no such state */
} mistake;

#define WRONG(name, ...) static const deed name[] = {__VA_ARGS__, {END, NULL, NULL}}
WRONG(no_size, {TYPE, "Numbers in a row of data", ""});
WRONG(bad_size, {TYPE, "Numbers in a row of data", "2x"});
WRONG(bad_shape, {CHOOSE, "Kind", "Text about an image"}, {TYPE, "Image: channels x h x w", "3x32"});
WRONG(no_number, {ROW, "", "1"}, {TYPE, "Neurons", ""});
WRONG(no_whole, {ROW, "", "1"}, {TYPE, "Neurons", "4.5"});
WRONG(empty_group, {ROW, "", "1"}, {ADD, "", "Residual group"});
WRONG(no_output, {ROW, "", "2"}, {PRESS, "", "Delete"}, {ROW, "", "1"}, {ADD, "", "Batch normalization"});
WRONG(other_width, {ROW, "", "1"}, {ADD, "", "Batch normalization"}, {TYPE, "Width", "5"});
WRONG(no_rate, {ROW, "", "1"}, {ADD, "", "Dropout"}, {TYPE, "Rate", ""});
WRONG(bad_rate, {ROW, "", "1"}, {ADD, "", "Dropout"}, {TYPE, "Rate", "1.5"});
WRONG(bad_slope, {ROW, "", "1"}, {CHOOSE, "Activation", "leaky_relu"}, {MORE, "Activation", "x"});
WRONG(large_kernel, {CHOOSE, "Kind", "Image"}, {ROW, "", "1"}, {TYPE, "Kernel", "40"}, {TYPE, "Zeros around", "0"});
WRONG(bad_heads, {CHOOSE, "Kind", "Text"}, {ROW, "", "2"}, {TYPE, "Heads", "3"});
WRONG(no_out, {CHOOSE, "Kind", "Text"}, {ROW, "", "4"}, {PRESS, "", "Delete"});
WRONG(few_outputs, {CHOOSE, "Kind", "Text"}, {ROW, "", "4"}, {TYPE, "Vocabulary", "95"});
WRONG(bad_rate_of_learning, {TYPE, "Learning rate", "fast"});
WRONG(odd_gauss, {CHOOSE, "Loss", "gauss: mean, variance"});
WRONG(no_heads, {CHOOSE, "Loss", "heads: one by group"});
WRONG(other_heads, {CHOOSE, "Loss", "heads: one by group"}, {MORE, "Loss", "mse:0-5"});
WRONG(bad_steps, {CHOOSE, "Schedule", "steps"}, {TYPE, "Steps: 0.1x30,0.01x20", "x"});
WRONG(no_text, {CHOOSE, "Kind", "Text"}, {TYPE, "Text with its characters", "nowhere.txt"});
WRONG(bpe_alone, {CHOOSE, "Kind", "Text"}, {TYPE, "Tokens to learn from it", "300"});
WRONG(few_tokens, {CHOOSE, "Kind", "Text"}, {TYPE, "Text with its characters", "rain.txt"},
      {TYPE, "Tokens to learn from it", "200"});
WRONG(long_sequence, {CHOOSE, "Kind", "Text"}, {TYPE, "Length of a sequence", "1000"});
WRONG(carried, {CHOOSE, "Kind", "Text"}, {CHOOSE, "Carry the state on", "on"});
WRONG(causal, {CHOOSE, "Kind", "Image from a text"}, {ROW, "", "1"}, {CHOOSE, "A position sees", "Default: causal"});
WRONG(other_branch, {CHOOSE, "Kind", "Text about an image"}, {ROW, "text", "1"}, {TYPE, "Width", "32"});
WRONG(no_name, {TYPE, "Name", "a b"});
WRONG(taken_name, {TYPE, "Name", "xor"});
WRONG(own_name, {TYPE, "Name", "hers"});

static const mistake mistakes[] = {
    {no_size, "Numbers in a row of data", "The size of the input is needed", 1},
    {bad_size, "Numbers in a row of data", "the input must be a size like 784", 0},
    {bad_shape, "Image: channels x h x w", "", 0},
    {no_number, "1", "Dense needs a whole number, 1 or more, for “Neurons”", 1},
    {no_whole, "1", "Dense needs a whole number, 1 or more, for “Neurons”", 1},
    {empty_group, "2", "Residual group has no layer in it yet", 1},
    {no_output, "2", "the last layer must be a dense layer (the output)", 0},
    {other_width, "2", "5:bn: the layer keeps the width it receives, 4 (from the dense layer 4); write 4:bn", 0},
    {no_rate, "2", "Dropout needs a number for “Rate”", 1},
    {bad_rate, "2", "dropout's rate must be in [0, 1) (e.g. 64:dropout:rate=0.25)", 0},
    {bad_slope, "1", "", 0},
    {large_kernel, "1", "", 0},
    {bad_heads, "2", "3 heads do not split the width 64 evenly", 0},
    {no_out, NULL, "a text model ends with its output layer", 0},
    {few_outputs, "4", "95:out: the vocabulary has 96 characters", 0},
    {bad_rate_of_learning, "Learning rate", "--lr needs a positive number, got 'fast'", 0},
    {odd_gauss, "Loss", "odd width 1", 0},
    {no_heads, "Loss", "Loss: say which outputs have which loss", 1},
    {other_heads, "Loss", "lies outside the ", 0},
    {bad_steps, "Steps: 0.1x30,0.01x20", "", 0},
    {no_text, "Text with its characters", "There is no file ", 0},
    {bpe_alone, "Tokens to learn from it", "--bpe N learns the tokenizer from a text: --vocab FILE", 0},
    {few_tokens, "Tokens to learn from it", "--bpe N: a byte-level tokenizer has 257 .. ", 0}, /* (.. the library's most) */
    {long_sequence, "Length of a sequence", "is longer than the model's text length 128", 0},
    {carried, "Carry the state on", "--carry does not apply to attention", 0},
    {causal, "1", "blocks see every position", 0},
    {other_branch, NULL, "join: the branches end at different widths", 0},
    {no_name, "Name", "", 0},
    {taken_name, "Name", "sam has a model of that name: choose another", 0},
    {own_name, "Name", "There is a model of that name: choose another, or overwrite it", 0},
};

static size_t at_mistake;
static void nothing(void) { phase = 0; }
static void with_names(void) {
    static const char *const new_xor[] = {"new", "2", "3", "1", "--name", "xor", NULL};
    static const char *const new_hers[] = {"new", "2", "3", "1", "--name", "hers", NULL};
    const char *const ann[] = {"name", "music", "user", "ann", "role", "trainer", NULL};
    with_text();
    run_in_music(new_xor);
    as_admin(&gpu, "projects.grant", ann, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
    run_in_music(new_hers);
}

/* what is said beside the field, or the layer */
static const char *said_beside(const mistake *m) {
    const char *text = "";
    const nodis_node *n;
    if (!m->field) return "";
    if (SDL_isdigit((unsigned char)*m->field)) {
        n = nodis_node_next_sibling(nodis_node_first_child(row_of("", m->field)));
        if (n) nodis_node_get_string(n, "text", &text);
        return text;
    }
    n = field_of(m->field)->problem;
    if (in_window(n)) nodis_node_get_string(n, "text", &text);
    return text;
}

/* What the library says of a model shows as it is: the program has the same words. (Lab itself says it of a name, of a
 * file that is not there, and of what the form has and a command has not.) */
static char library_says[1200];
static void keep_words(const mistake *m, const char *said) {
    const char *under = strstr(texts(page()->outcome), m->why);
    int is_labs = m->is_only_here || m->deeds == no_text || (m->field && !strcmp(m->field, "Name"));
    snprintf(library_says, sizeof library_says, "%s", is_labs ? "" : m->field ? said : under ? under : "");
}
static int is_refused_by_program(void) {
    char input[4200];
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", NULL};
    int code = 0;
    char *said;
    snprintf(input, sizeof input, "%s%s\n", copied, strstr(copied, " --name ") ? "" : " --name wrong");
    said = run_program(args, input, &code);
    if (said && !strstr(said, "error")) fprintf(stderr, "  %s: the program says %s\n", copied, said);
    if (said && !strstr(said, library_says))
        fprintf(stderr, "  Lab says %s\n  the program says %s\n", library_says, said);
    code = said && strstr(said, "error") && strstr(said, library_says);
    SDL_free(said);
    return code;
}

static int are_all_wrong(void) {
    const mistake *m = &mistakes[at_mistake];
    const char *said;
    if (at_mistake == COUNT(mistakes)) return 1;
    switch (phase) {
    case 0: start_example(); break;
    case 1:
        if (page()->spec.kind != LAB_MODEL_TEXT || !is_checked()) return 0;
        choose_in(page()->kind.control, "Numbers");
        break;
    case 2:
        if (page()->spec.kind != LAB_MODEL_NUMBERS || !is_checked()) return 0;
        lab_entry_set(&page()->name, "", "");
        do_these(m->deeds);
        break;
    case 3:
        if (!is_done()) return 0;
        said = said_beside(m);
        if (may_create() || (m->field && (!*said || !strstr(said, m->why))) ||
            (!m->field && !strstr(texts(page()->outcome), m->why))) {
            fprintf(stderr, "  mistake %d, beside \"%s\": \"%s\"; under the form: %s\n", (int)at_mistake,
                    m->field ? m->field : "", said, texts(page()->outcome));
            CHECK(!"the mistake is said where it is");
        }
        if (m->field && strcmp(m->field, "Name")) CHECK(strlen(texts(page()->outcome)) > 10);
        printf("%s\n  %s\n", said, texts(page()->outcome));
        keep_words(m, said);
        copy_command();
        break;
    default:
        if (!is_text_copied()) return 0;
        if (!m->is_only_here) CHECK(is_refused_by_program());
        phase = -1;
        at_mistake++;
    }
    phase++;
    return 0;
}

/* ------------------------------------------------------- a vocabulary's text */

WRONG(with_file, {CHOOSE, "Kind", "Text"}, {TYPE, "Text with its characters", "rain.txt"},
      {CHOOSE, "The text has", "one item in a line"}, {TYPE, "Seed", "7"});
WRONG(with_tokens, {CHOOSE, "The text has", "Default: by its look"}, {TYPE, "Tokens to learn from it", "300"});
static char made[2][LAB_NAME_SIZE];
static void type_file(void) { do_these(with_file); }
/* the output layer has as many as the text needs; the name is the server's choice */
static void create_unnamed(void) {
    CHECK(may_create() && !*lab_entry_text(&page()->name));
    copy_command();
}
static void create_it(void) { activate(page()->create, SDLK_RETURN); }
static int is_random_shown(void) {
    const char *name = app->models.one.name;
    return !strncmp(name, "model-", 6) && strcmp(name, made[0]) && is_model_shown(name);
}
static void check_random(int i, const char *outputs) {
    char line[4200], other[24];
    snprintf(made[i], sizeof made[i], "%s", app->models.one.name);
    CHECK(strstr(copied, outputs) && strstr(copied, "rain.txt"));
    snprintf(other, sizeof other, "cli-%d", i);
    snprintf(line, sizeof line, "%s --name %s", copied, other);
    at_prompt(line);
    if (!same_models(made[i], other)) {
        fprintf(stderr, "  %s is not the same as by: %s\n", made[i], line);
        CHECK(!"the program makes the same model");
    }
}
static void at_file_made(void) {
    check_random(0, ":out --vocab ");
    open_page();
}
static int is_page(void) { return app->pages.current == LAB_PAGE_NEW_MODEL && is_checked(); }
static void type_tokens(void) { do_these(with_tokens); }
static void at_tokens_made(void) {
    check_random(1, " 300:out ");
    close_window();
}

/* A tokenizer of more tokens than a text that stands in for it can have (round 5a: Lab said "A vocabulary has at most
 * 1000000 characters or tokens", but the library takes up to 2^24): the model may be made, and is not counted here. */
WRONG(many_tokens, {CHOOSE, "The text has", "Default: by its look"}, {TYPE, "Tokens to learn from it", "2000000"});
static void type_many_tokens(void) { do_these(many_tokens); }
static void at_many_tokens(void) {
    const char *command = page()->command.line ? page()->command.line : "";
    CHECK(strstr(command, "--bpe 2000000") && strstr(command, " 2000000:out"));
    CHECK(may_create() && has(page()->outcome, "A vocabulary of more than 1000000 tokens is not counted here"));
    if (!may_create()) fprintf(stderr, "  %s: %s\n", command, texts(page()->outcome));
    close_window();
}

/* (round 6a) The rules of a BPE vocabulary are there only with --bpe N: the program makes the same model with them. */
WRONG(with_bpe_size, {CHOOSE, "The text has", "Default: by its look"}, {TYPE, "Tokens to learn from it", "300"});
WRONG(with_bpe, {TYPE, "Numbers: grouped, runs or N", "runs"}, {TYPE, "Longest run of one symbol", "2"},
      {CHOOSE, "Symbols in tokens", "with letters and digits"},
      {TYPE, "Tokens it must have, one in each line", "rain"});
static int is_bpe_shown(void) {
    size_t i;
    int shown = 0, all = 0;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        if (!lab_option_needs_bpe(i)) continue;
        all++;
        shown += nodis_node_parent(page()->options[i].view) != NULL;
    }
    CHECK(all == 5);
    return shown == all ? 1 : shown ? -1 : 0;
}
static void at_no_bpe(void) {
    CHECK(is_bpe_shown() == 0);
    do_these(with_file);
}
static void type_bpe(void) {
    CHECK(is_bpe_shown() == 0); /* (a vocabulary of characters) */
    do_these(with_bpe_size);
}
static void type_rules(void) { /* (they come with --bpe N) */
    if (server_has(&gpu, "vocab-review")) do_these(with_bpe);
}
static void at_bpe_typed(void) {
    const char *command = page()->command.line ? page()->command.line : "";
    if (!server_has(&gpu, "vocab-review")) { /* (an older server: the rules are not offered, nor sent) */
        CHECK(is_bpe_shown() == 0 && strstr(command, "--bpe 300") && !strstr(command, "--digits"));
        create_unnamed();
        return;
    }
    CHECK(is_bpe_shown() == 1);
    CHECK(strstr(command, "--bpe 300 --digits runs --max-repeat 2 --no-symbols-apart --require rain"));
    if (!strstr(command, "--require rain")) fprintf(stderr, "  %s\n", command);
    if (!may_create()) fprintf(stderr, "  %s: %s\n", command, texts(page()->outcome));
    create_unnamed();
}
static void at_bpe_made(void) {
    char model[LAB_NAME_SIZE];
    const char *args[] = {"-m", model, "show", "vocab", "--full", NULL};
    check_random(0, " 300:out ");
    snprintf(model, sizeof model, "%s", made[0]);
    run_in_music(args);
    if (server_has(&gpu, "vocab-review"))
        CHECK(cli_says("rules: digits runs, max-repeat 2, symbols with letters") && cli_says("1 required token"));
    close_window();
}

/* ----------------------------------------------------- sizes past 32 bits */

/* A model whose sizes pass 2^31 - 1 and 2^32 is checked by the library as it is, in 64 bits, and nothing of it is made
 * here: its weights pass the memory that the check may take, so they are counted without being there (round 5b). */
WRONG(past_31, {TYPE, "Numbers in a row of data", "3000000000"});
WRONG(past_32, {TYPE, "Numbers in a row of data", "2"}, {ROW, "", "1"}, {TYPE, "Neurons", "5000000000"});
WRONG(past_64, {TYPE, "Numbers in a row of data", "3000000000"}); /* (3e9 x 5e9 weights: past 2^63) */
static void type_past_31(void) { do_these(past_31); }
static void at_past_31(void) {
    const char *command = page()->command.line ? page()->command.line : "";
    printf("%s\n%s\n", command, texts(page()->outcome));
    CHECK(same_text(command, "new 3000000000 4 1"));
    /* ((3e9 x 4 + 4 + 4 + 1) x 4 bytes) */
    CHECK(may_create() && has(page()->outcome, "Too large to be counted on this computer · 44.70 GiB of weights"));
    do_these(past_32);
}
static void at_past_32(void) {
    const char *command = page()->command.line ? page()->command.line : "";
    printf("%s\n%s\n", command, texts(page()->outcome));
    CHECK(same_text(command, "new 2 5000000000 1"));
    CHECK(may_create() && has(page()->outcome, "Too large to be counted on this computer · 74.51 GiB of weights"));
    do_these(past_64);
}
static void at_past_64(void) {
    printf("%s\n", texts(page()->outcome));
    CHECK(!may_create() && has(page()->outcome, "tensor too large: 3000000000 x 5000000000 values"));
    close_window();
}

/* -------------------------------------------------------------- a reader */

static void with_reader(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_music();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    write_profile(gpu.port, "token = " ANN_TOKEN);
}
static void show_page(void) {
    lab_app_show(app, LAB_PAGE_MODELS);
    CHECK(!in_window(app->models.new_model));
    lab_app_show(app, LAB_PAGE_NEW_MODEL);
}
static void at_reader(void) {
    CHECK(!strcmp(app->status->role, "reader") && !in_window(page()->create));
    CHECK(has(page()->outcome, "17 parameters") && has(page()->outcome, "it cannot make models"));
    close_window();
}

/* --------------------------------------------------------- when it is refused */

WRONG(named, {TYPE, "Name", "late"});
static void type_named(void) { do_these(named); }
/* the name is taken since the list was read */
static void take_name(void) {
    static const char *const args[] = {"new", "2", "3", "1", "--name", "late", NULL};
    CHECK(may_create());
    run_in_music(args);
    create_it();
    is_doing = 0;
}
static int is_refused(void) { return !page()->is_creating && is_checked() && page()->checked.error[0]; }
static void at_refused(void) {
    CHECK(app->pages.current == LAB_PAGE_NEW_MODEL && has(page()->outcome, "late"));
    stop_server(&gpu);
    lab_entry_set(&page()->name, "", "");
    page()->checked.error[0] = '\0';
    create_it();
}
static void at_unreached(void) {
    CHECK(has(page()->outcome, "|") && !in_window(page()->busy));
    printf("%s\n", texts(page()->outcome));
    close_window();
}

/* ----------------------------------------------------------- this computer */

static void with_folder(void) {
    char path[1024];
    with_local();
    in_dir(path, sizeof path, "presets");
    CHECK(SDL_CreateDirectory(path));
    in_dir(path, sizeof path, "presets/small.preset");
    CHECK(write_private(path, "# a small one\n4\n8:relu\n# and its output\n3:softmax\n--lr\n0.01\n") == 0);
    in_dir(path, sizeof path, "models");
    CHECK(SDL_CreateDirectory(path));
}
WRONG(from_preset, {CHOOSE, "Start from a preset", "small"}, {TYPE, "Folder of its file", "models"},
      {TYPE, "Seed", "7"});
static void type_preset(void) {
    CHECK(!may_create() && has(page()->outcome, "It needs a name"));
    do_these(from_preset);
}
WRONG(first_name, {TYPE, "Name", "first"});
static void name_it(void) { do_these(first_name); }
static int is_first_shown(void) { return is_model_shown("first"); }
static void at_first(void) {
    char path[1024];
    const char *const second[] = {cli_program, "new", "4", "8:relu", "3:softmax", "--seed", "7", "--lr", "0.01", "-o",
                                  path, NULL};
    const lab_model_view *v = &app->models.one;
    int code = -1;
    CHECK(same_text(copied, "new 4 8:relu 3:softmax --seed 7 --lr 0.01 --name first"));
    CHECK(has(v->hero.facts, "|67 parameters · ") && !strstr(texts(v->hero.facts), "owner"));
    CHECK(!strcmp(texts(v->hero.buttons), "|Run|Train|Copy…|Grow…|Reinitialize…"));
    CHECK(!in_window(v->tab[LAB_MODEL_JOBS]) && !in_window(v->tab[LAB_MODEL_VERSIONS]) &&
          has(v->tab[LAB_MODEL_LAYERS], "relu"));
    in_dir(path, sizeof path, "models");
    snprintf(path + strlen(path), sizeof path - strlen(path), "/second.nmz");
    SDL_free(run_program(second, "", &code));
    CHECK(code == 0);
    CHECK(same_files("models/first.nmz", "models/second.nmz"));
    open_page();
}
static void at_taken(void) {
    CHECK(!may_create() && in_window(page()->name.problem) &&
          has(page()->name.problem, "There is a model of that name: choose another, or overwrite it"));
    activate(page()->overwrite.control, SDLK_SPACE);
}
static int is_allowed(void) { return is_checked() && may_create(); }
static void at_overwritten(void) {
    CHECK(app->pages.current == LAB_PAGE_MODELS);
    click(app->models.one.back);
}
static int is_message(void) { return is_laid_out(app->models.message.view); }

/* --------------------------------------------------------------- the list */

int main(int argc, char **argv) {
    static const scenario scenarios[] = {
        {"numbers", with_music, LONG_MS, LONG_MS, {{connected, make_numbers}, {are_all_made, close_window}}},
        {"image", with_music, LONG_MS, LONG_MS, {{connected, make_images}, {are_all_made, close_window}}},
        {"series", with_music, LONG_MS, LONG_MS, {{connected, make_series}, {are_all_made, close_window}}},
        {"text", with_music, LONG_MS, LONG_MS, {{connected, make_text}, {are_all_made, close_window}}},
        {"about", with_music, LONG_MS, LONG_MS, {{connected, make_about}, {are_all_made, close_window}}},
        {"drawing", with_music, LONG_MS, LONG_MS, {{connected, make_drawing}, {are_all_made, close_window}}},
        {"wrong", with_names, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, nothing}, {are_all_wrong, close_window}}},
        {"layers", with_music, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, start_moves}, {are_changes_done, make_thousand}, {is_done, edit_thousand},
          {is_done, at_thousand}}},
        {"vocabulary", with_text, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, type_file}, {is_done, create_unnamed},
          {is_text_copied, create_it}, {is_random_shown, at_file_made}, {is_page, type_tokens},
          {is_done, create_unnamed}, {is_text_copied, create_it}, {is_random_shown, at_tokens_made}}},
        {"bpe", with_text, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, at_no_bpe}, {is_done, type_bpe}, {is_done, type_rules}, {is_done, at_bpe_typed},
          {is_text_copied, create_it}, {is_random_shown, at_bpe_made}}},
        {"many-tokens", with_text, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, type_file}, {is_done, type_many_tokens}, {is_done, at_many_tokens}}},
        {"reader", with_reader, LONG_MS, LONG_MS, {{connected, show_page}, {is_page, at_reader}}},
        {"sizes", with_music, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, type_past_31}, {is_done, at_past_31}, {is_done, at_past_32},
          {is_done, at_past_64}}},
        {"refused", with_music, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, type_named}, {is_done, take_name}, {is_refused, at_refused},
          {is_refused, at_unreached}}},
        {"local", with_folder, LONG_MS, LONG_MS,
         {{connected, open_page}, {is_page, type_preset}, {is_done, name_it}, {is_done, copy_command},
          {is_text_copied, create_it}, {is_first_shown, at_first}, {is_page, name_it}, {is_done, at_taken},
          {is_allowed, create_it}, {is_first_shown, at_overwritten}, {is_message, close_window}}},
    };
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
