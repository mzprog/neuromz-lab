/* spec.c — a new model as the user writes it, and the command that says the same. */
#include "spec.h"

#include "backend/text.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])

/* ------------------------------------------------------------- the tables */

#define N (1u << LAB_MODEL_NUMBERS)
#define I (1u << LAB_MODEL_IMAGE)
#define S (1u << LAB_MODEL_SERIES)
#define T (1u << LAB_MODEL_TEXT)
#define J (1u << LAB_MODEL_JOIN)
#define D (1u << LAB_MODEL_DIFFUSION)
#define ALL (N | I | S | T | J | D)

static const char *const kind_names[LAB_MODEL_KIND_COUNT] = {
    [LAB_MODEL_NUMBERS] = "Numbers",
    [LAB_MODEL_IMAGE] = "Image",
    [LAB_MODEL_SERIES] = "Time series",
    [LAB_MODEL_TEXT] = "Text",
    [LAB_MODEL_JOIN] = "Text about an image",
    [LAB_MODEL_DIFFUSION] = "Image from a text",
};

static const char *const input_names[LAB_MODEL_KIND_COUNT] = {
    [LAB_MODEL_NUMBERS] = "Numbers in a row of data",
    [LAB_MODEL_IMAGE] = "Channels x height x width",
    [LAB_MODEL_SERIES] = "Steps x features",
    [LAB_MODEL_TEXT] = "Longest text",
    [LAB_MODEL_JOIN] = "Longest text",
    [LAB_MODEL_DIFFUSION] = "Longest text",
};

/* the model that the form starts with */
static const char *const examples[LAB_MODEL_KIND_COUNT] = {
    [LAB_MODEL_NUMBERS] = "2 4 1",
    [LAB_MODEL_IMAGE] = "1x28x28 8:conv:k=3 8:pool:k=2 10:softmax",
    [LAB_MODEL_SERIES] = "64x4 32:lstm 32:last 1",
    [LAB_MODEL_TEXT] = "text 128 64:embed 64 64 96:out",
    [LAB_MODEL_JOIN] = "join( image 3x32x32 64:patch:k=8 64:attn=full + text 40 64:embed ) 64:attn=prefix 96:out",
    [LAB_MODEL_DIFFUSION] = "join( text 40 64:embed + image 3x32x32 64:patch:k=8 ) 64:attn=full 3:unpatch:k=8 3:out",
};

static const lab_choice activations[] = {
    {"linear", "linear", NULL, NULL},
    {"sigmoid", "sigmoid", NULL, NULL},
    {"tanh", "tanh", NULL, NULL},
    {"relu", "relu", NULL, NULL},
    {"leaky_relu", "leaky_relu", "Slope below 0", "leaky_relu="},
    {"softmax", "softmax", NULL, NULL},
    {"gelu", "gelu", NULL, NULL},
    {"gelu_tanh", "gelu_tanh", NULL, NULL},
    {NULL, NULL, NULL, NULL}};

static const lab_choice block_activations[] = {{"gelu", "gelu", NULL, NULL},
                                               {"gelu_tanh", "gelu_tanh", NULL, NULL},
                                               {"relu", "relu", NULL, NULL},
                                               {NULL, NULL, NULL, NULL}};

static const lab_choice inits[] = {{"auto", "auto", NULL, NULL},
                                   {"xavier", "xavier", NULL, NULL},
                                   {"he", "he", NULL, NULL},
                                   {NULL, NULL, NULL, NULL}};

static const lab_choice recurrent_inits[] = {{"auto", "auto", NULL, NULL},
                                             {"xavier", "xavier", NULL, NULL},
                                             {"he", "he", NULL, NULL},
                                             {"orthogonal", "orthogonal", NULL, NULL},
                                             {NULL, NULL, NULL, NULL}};

static const lab_choice poolings[] = {{"max", "the largest", NULL, NULL},
                                      {"avg", "the mean", NULL, NULL},
                                      {NULL, NULL, NULL, NULL}};

static const lab_choice positions[] = {{"learned", "learned", NULL, NULL},
                                       {"sin", "sine waves", NULL, NULL},
                                       {"none", "none", NULL, NULL},
                                       {NULL, NULL, NULL, NULL}};

static const lab_choice text_positions[] = {{"learned", "learned", NULL, NULL},
                                            {"sin", "sine waves", NULL, NULL},
                                            {NULL, NULL, NULL, NULL}};

static const lab_choice attentions[] = {{"causal", "causal: those before", NULL, NULL},
                                        {"full", "full: all of them", NULL, NULL},
                                        {"prefix", "prefix: the image too", NULL, NULL},
                                        {NULL, NULL, NULL, NULL}};

#define TEXT(key, label, hint, initial) \
    { LAB_FIELD_TEXT, key, label, hint, NULL, initial, NULL, 0 }
#define CHOICE(key, label, hint, choices) \
    { LAB_FIELD_CHOICE, key, label, hint, choices, NULL, NULL, 0 }
#define FLAG(key, label) \
    { LAB_FIELD_FLAG, key, label, NULL, NULL, NULL, NULL, 0 }
#define END \
    { LAB_FIELD_END, NULL, NULL, NULL, NULL, NULL, NULL, 0 }
#define INIT CHOICE("", "First weights", "Default", inits)
#define RECURRENT_INIT CHOICE("", "First weights", "Default", recurrent_inits)
#define ACTIVATION(hint) CHOICE("", "Activation", hint, activations)

const lab_layer_type lab_layer_types[LAB_LAYER_KIND_COUNT] = {
    [LAB_LAYER_DENSE] = {"Dense", "", "Neurons", {ACTIVATION("Default"), INIT, END}, {0, 0, N | I | S}},
    [LAB_LAYER_CONV] = {"Convolution", "conv", "Filters",
                        {TEXT("k", "Kernel", "3, or 3x5", "3"), TEXT("stride", "Stride", "1", NULL),
                         TEXT("pad", "Zeros around", "same, or 0", NULL), ACTIVATION("Default: relu"), INIT, END},
                        {0, 0, I}},
    [LAB_LAYER_POOL] = {"Pooling", "pool", "Channels",
                        {TEXT("k", "Window", "2, or 2x1", "2"), TEXT("stride", "Stride", "The window", NULL),
                         CHOICE("", "Takes", "Default: the largest", poolings), END},
                        {0, 0, I}},
    [LAB_LAYER_PATCH] = {"Squares of the image", "patch", "Width",
                         {TEXT("k", "Side of a square", "8", "8"),
                          CHOICE("pos", "Positions", "Default: learned", positions), ACTIVATION("Default: linear"),
                          INIT, END},
                         {J | D, 0, I}},
    [LAB_LAYER_PROJ] = {"Projection of the steps", "proj", "Width",
                        {CHOICE("pos", "Positions", "Default", positions), ACTIVATION("Default: linear"), INIT, END},
                        {0, 0, S}},
    [LAB_LAYER_EMBED] = {"Embedding", "embed", "Width",
                         {CHOICE("pos", "Positions", "Default", text_positions), INIT, END},
                         {0, J | D, T}},
    [LAB_LAYER_BLOCK] = {"Transformer block", "", "Width",
                         {TEXT("heads", "Heads", "One for 64 of width", NULL),
                          TEXT("head_dim", "Width of a head", "Width / heads", NULL),
                          TEXT("ff", "Inner width", "4 x width", NULL),
                          CHOICE("", "Activation", "Default: gelu", block_activations),
                          TEXT("dropout", "Dropout", "0", NULL),
                          CHOICE("attn", "A position sees", "Default: causal", attentions), END},
                         {J | D, 0, I | S | T | J | D}},
    [LAB_LAYER_RNN] = {"RNN", "rnn", "Width", {RECURRENT_INIT, END}, {J | D, 0, I | S | T | J}},
    [LAB_LAYER_LSTM] = {"LSTM", "lstm", "Width",
                        {TEXT("forget_bias", "Forget bias", "1", NULL), RECURRENT_INIT, END},
                        {J | D, 0, I | S | T | J}},
    [LAB_LAYER_GRU] = {"GRU", "gru", "Width", {RECURRENT_INIT, END}, {J | D, 0, I | S | T | J}},
    [LAB_LAYER_BN] = {"Batch normalization", "bn", "Width",
                      {TEXT("momentum", "Momentum", "0.1", NULL), TEXT("eps", "Epsilon", "1e-5", NULL), END},
                      {0, 0, N | I | S}},
    [LAB_LAYER_DROPOUT] = {"Dropout", "dropout", "Width", {TEXT("rate", "Rate", "0.1", "0.1"), END}, {J | D, 0, ALL}},
    [LAB_LAYER_RES] = {"Residual group", "res", NULL, {END}, {J | D, 0, N | I | S}},
    [LAB_LAYER_LAST] = {"The last step", "last", "Width", {END}, {0, 0, I | S}},
    [LAB_LAYER_MEAN] = {"The mean of the steps", "mean", "Width", {END}, {0, 0, I | S}},
    [LAB_LAYER_UNPATCH] = {"Squares back to an image", "unpatch", "Channels",
                           {TEXT("k", "Side of a square", "8", "8"), END},
                           {0, 0, D}},
    [LAB_LAYER_OUT] = {"Output: the next character", "out", "Vocabulary",
                       {FLAG("untied", "A table of its own"), FLAG("nobias", "No bias"), END},
                       {0, 0, T | J}},
    [LAB_LAYER_IMAGE_OUT] = {"Output: an image", "out", "Channels", {END}, {0, 0, I | D}},
};

static const lab_choice losses[] = {{"mse", "mse: squared error", NULL, NULL},
                                    {"ce", "ce: cross entropy", NULL, NULL},
                                    {"huber", "huber", "Delta", "huber:delta="},
                                    {"gauss", "gauss: mean, variance", NULL, NULL},
                                    {"bce", "bce: yes or no", NULL, NULL},
                                    {"l1", "l1: absolute error", NULL, NULL},
                                    {"heads", "heads: one by group", "Groups: mse:0-3,ce:4-6", ""},
                                    {NULL, NULL, NULL, NULL}};

static const lab_choice normalizations[] = {{"none", "none", NULL, NULL},
                                            {"minmax", "minmax", NULL, NULL},
                                            {"zscore", "zscore", NULL, NULL},
                                            {NULL, NULL, NULL, NULL}};

static const lab_choice optimizers[] = {{"sgd", "sgd", NULL, NULL},
                                        {"adam", "adam", NULL, NULL},
                                        {"adamw", "adamw", NULL, NULL},
                                        {NULL, NULL, NULL, NULL}};

static const lab_choice schedules[] = {{"constant", "constant", NULL, NULL},
                                       {"step", "step", NULL, NULL},
                                       {"cosine", "cosine", NULL, NULL},
                                       {"warmup-cosine", "warmup-cosine", NULL, NULL},
                                       {"steps", "steps", NULL, NULL},
                                       {NULL, NULL, NULL, NULL}};

static const lab_choice items[] = {{"--items", "one item in a line", NULL, NULL},
                                   {"--no-items", "running text", NULL, NULL},
                                   {NULL, NULL, NULL, NULL}};

static const lab_choice symbols[] = {{"--symbols-apart", "apart", NULL, NULL},
                                     {"--no-symbols-apart", "with letters and digits", NULL, NULL},
                                     {NULL, NULL, NULL, NULL}};

static const lab_choice shuffles[] = {{"--shuffle", "on", NULL, NULL},
                                      {"--no-shuffle", "off", NULL, NULL},
                                      {NULL, NULL, NULL, NULL}};

static const lab_choice carries[] = {{"--carry", "on", NULL, NULL},
                                     {"--no-carry", "off", NULL, NULL},
                                     {NULL, NULL, NULL, NULL}};

#define VOCABULARY "Vocabulary"
#define WRITING "Writing"
#define TRAINING "Training"
#define RATE "Learning rate"
#define DATA "Batches and epochs"
#define OPTION(type, key, label, hint, choices, group, kinds) \
    { type, key, label, hint, choices, NULL, group, kinds }

const lab_field lab_options[] = {
    OPTION(LAB_FIELD_FILE, "--vocab", "Text with its characters", "Printable ASCII", NULL, VOCABULARY,
           T | J | D),
    OPTION(LAB_FIELD_TEXT, "--bpe", "Tokens to learn from it", "None: characters", NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_FILE, "--tokenizer", "Tokenizer: folder or .nmz", "None", NULL, VOCABULARY, T | J | D),
    /* (round 6a) only with --bpe: lab_option_fits */
    OPTION(LAB_FIELD_TEXT, "--digits", "Numbers: grouped, runs or N", "grouped", NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_TEXT, "--max-repeat", "Longest run of one symbol", "4; 0: any", NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_CHOICE, "", "Symbols in tokens", "Default: apart", symbols, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_FILE, "--required", "Tokens it must have: a file", "None; one in each line", NULL, VOCABULARY,
           T | J | D),
    OPTION(LAB_FIELD_LINES, "--require", "Tokens it must have, one in each line", "None", NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_CHOICE, "", "The text has", "Default: by its look", items, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_FLAG, "--strip-diacritics", "Strip Arabic diacritics", NULL, NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_FLAG, "--unify-alef", "One form of alef", NULL, NULL, VOCABULARY, T | J | D),
    OPTION(LAB_FIELD_TEXT, "--length", "Length", "None", NULL, WRITING, T | J),
    OPTION(LAB_FIELD_TEXT, "--temperature", "Temperature", "0.7", NULL, WRITING, T | J),
    OPTION(LAB_FIELD_TEXT, "--end", "Stops at this text", "None", NULL, WRITING, T | J),
    OPTION(LAB_FIELD_TEXT, "--chat-user", "Before a user's message", "None", NULL, WRITING, T | J),
    OPTION(LAB_FIELD_TEXT, "--chat-agent", "Before its answer", "None", NULL, WRITING, T | J),
    OPTION(LAB_FIELD_CHOICE, "--loss", "Loss", "Default", losses, TRAINING, ALL),
    OPTION(LAB_FIELD_CHOICE, "--normalize", "Normalization of inputs", "Default", normalizations, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--seed", "Seed", "Random each time", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_CHOICE, "--optimizer", "Optimizer", "Default", optimizers, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--momentum", "Momentum", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--beta1", "Beta 1", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--beta2", "Beta 2", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--eps", "Epsilon", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--weight-decay", "Weight decay", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_FLAG, "--decay-all", "Decay all weights", NULL, NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--clip", "Largest gradient", "", NULL, TRAINING, ALL),
    OPTION(LAB_FIELD_TEXT, "--lr", "Learning rate", "", NULL, RATE, ALL),
    OPTION(LAB_FIELD_CHOICE, "--schedule", "Schedule", "Default", schedules, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--warmup", "Warm-up: batches, or 5%", "", NULL, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--min-lr", "Lowest rate, or 10%", "", NULL, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--step-size", "Epochs of a step", "", NULL, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--gamma", "Factor of a step", "", NULL, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--lr-steps", "Steps: 0.1x30,0.01x20", "None", NULL, RATE, ALL),
    OPTION(LAB_FIELD_TEXT, "--batch", "Batch size", "", NULL, DATA, ALL),
    OPTION(LAB_FIELD_TEXT, "--accumulate", "Batches for an update", "1", NULL, DATA, ALL),
    OPTION(LAB_FIELD_TEXT, "--epochs", "Epochs", "", NULL, DATA, ALL),
    OPTION(LAB_FIELD_TEXT, "--target-loss", "Stops at this loss", "", NULL, DATA, ALL),
    OPTION(LAB_FIELD_CHOICE, "", "Shuffle", "Default", shuffles, DATA, ALL),
    OPTION(LAB_FIELD_CHOICE, "", "Carry the state on", "Default", carries, DATA, N | I | S | T),
    OPTION(LAB_FIELD_TEXT, "--val", "Part for validation", "", NULL, DATA, ALL),
    OPTION(LAB_FIELD_TEXT, "--patience", "Epochs without progress", "", NULL, DATA, ALL),
    OPTION(LAB_FIELD_TEXT, "--seq-len", "Length of a sequence", "", NULL, DATA, ALL),
    END};

_Static_assert(COUNT(lab_options) == LAB_OPTION_COUNT + 1, "LAB_OPTION_COUNT is how many options there are");

#undef N
#undef I
#undef S
#undef T
#undef J
#undef D

const char *lab_model_kind_name(lab_model_kind kind) { return kind_names[kind]; }
const char *lab_model_input_name(lab_model_kind kind) { return input_names[kind]; }
int lab_model_has_join(lab_model_kind kind) { return kind == LAB_MODEL_JOIN || kind == LAB_MODEL_DIFFUSION; }

int lab_layer_fits(const lab_spec *s, lab_layers_at at, lab_layer_kind kind, int depth) {
    static const lab_layer_kind only_outside[] = {LAB_LAYER_PATCH, LAB_LAYER_PROJ, LAB_LAYER_EMBED,
                                                  LAB_LAYER_LAST,  LAB_LAYER_MEAN, LAB_LAYER_UNPATCH,
                                                  LAB_LAYER_OUT,   LAB_LAYER_IMAGE_OUT};
    size_t i;
    for (i = 0; depth && i < COUNT(only_outside); i++)
        if (only_outside[i] == kind) return 0;
    return (lab_layer_types[kind].kinds[at] >> s->kind & 1) != 0;
}

/* (round 6a) the options of a BPE vocabulary: there with --bpe N */
int lab_option_needs_bpe(size_t option) {
    const lab_field *f = &lab_options[option];
    return f->choices == symbols || !strcmp(f->key, "--digits") || !strcmp(f->key, "--max-repeat") ||
           !strcmp(f->key, "--required") || !strcmp(f->key, "--require");
}

static size_t bpe_option(void) {
    size_t i = 0;
    while (i < LAB_OPTION_COUNT && strcmp(lab_options[i].key, "--bpe")) i++;
    return i;
}

int lab_option_fits(const lab_spec *s, size_t option) {
    if (!(lab_options[option].kinds >> s->kind & 1)) return 0;
    if (lab_option_needs_bpe(option) && s->lacks_bpe_rules) return 0;
    return !lab_option_needs_bpe(option) || lab_or_none(s->options[bpe_option()].text)[0] != '\0';
}

const char *lab_option_name(size_t option) {
    const lab_field *f = &lab_options[option];
    return (f->key[0] ? f->key : f->choices[0].value) + 2;
}

/* ------------------------------------------------------------ the layers */

lab_spec_layers *lab_spec_layers_at(lab_spec *s, lab_layers_at at) { return &s->bodies[s->kind].layers[at]; }

size_t lab_layers_span(const lab_spec_layers *l, size_t i) {
    size_t end = i + 1;
    while (end < l->count && l->all[end].depth > l->all[i].depth) end++;
    return end - i;
}

/* (a layer holds its texts: each copy of it holds them again, and lets go of them when it goes) */
static void hold_layer(lab_spec_layer *x) {
    int k;
    x->number = lab_hold(x->number);
    for (k = 0; k < LAB_LAYER_FIELDS; k++) {
        x->values[k].text = lab_hold(x->values[k].text);
        x->values[k].more = lab_hold(x->values[k].more);
    }
}

static void let_go_layer(lab_spec_layer *x) {
    int k;
    lab_let_go(x->number);
    for (k = 0; k < LAB_LAYER_FIELDS; k++) {
        lab_let_go(x->values[k].text);
        lab_let_go(x->values[k].more);
    }
    memset(x, 0, sizeof *x);
}

/* room for so many more at the place i; 0 = no memory */
static int open_gap(lab_spec_layers *l, size_t i, size_t count) {
    if (l->count + count > l->room) {
        size_t room = (l->count + count) * 2;
        lab_spec_layer *all = realloc(l->all, room * sizeof *all);
        if (!all) return 0;
        l->all = all;
        l->room = room;
    }
    memmove(l->all + i + count, l->all + i, (l->count - i) * sizeof *l->all);
    l->count += count;
    return 1;
}

int lab_layers_insert(lab_spec_layers *l, size_t i, lab_layer_kind kind, int depth) {
    const lab_field *f = lab_layer_types[kind].fields;
    lab_spec_layer x = {0};
    size_t before = i;
    int k;
    x.kind = kind;
    x.depth = depth;
    while (before > 0 && !lab_or_none(l->all[before - 1].number)[0]) before--;
    if (lab_layer_types[kind].number) x.number = lab_hold(before ? l->all[before - 1].number : "16");
    for (k = 0; f[k].type; k++) x.values[k].text = lab_hold(f[k].initial ? f[k].initial : "");
    if (!open_gap(l, i, 1)) {
        let_go_layer(&x);
        return -1;
    }
    l->all[i] = x;
    return 0;
}

int lab_layers_repeat(lab_spec_layers *l, size_t i, size_t times) {
    size_t span = lab_layers_span(l, i), k;
    if (times < 2) return 0;
    /* (so many that their bytes cannot be counted are more than any memory: open_gap asks for twice of all) */
    if (times - 1 > (SIZE_MAX / 2 / sizeof *l->all - l->count) / span || !open_gap(l, i + span, span * (times - 1)))
        return -1;
    for (k = span; k < span * times; k++) {
        l->all[i + k] = l->all[i + k % span];
        hold_layer(&l->all[i + k]);
    }
    return 0;
}

void lab_layers_remove(lab_spec_layers *l, size_t i) {
    size_t span = lab_layers_span(l, i), k;
    for (k = i; k < i + span; k++) let_go_layer(&l->all[k]);
    memmove(l->all + i, l->all + i + span, (l->count - i - span) * sizeof *l->all);
    l->count -= span;
}

static void deepen(lab_spec_layers *l, size_t i, size_t span, int by) {
    for (; span > 0; span--) l->all[i++].depth += by;
}

/* The layer before, or after, those from i on goes to their other side. */
static void swap_with_previous(lab_spec_layers *l, size_t i, size_t span) {
    lab_spec_layer x = l->all[i - 1];
    memmove(l->all + i - 1, l->all + i, span * sizeof *l->all);
    l->all[i - 1 + span] = x;
}

static void swap_with_next(lab_spec_layers *l, size_t i, size_t span) {
    lab_spec_layer x = l->all[i + span];
    memmove(l->all + i + 1, l->all + i, span * sizeof *l->all);
    l->all[i] = x;
}

static int move_up(lab_spec_layers *l, size_t *i) {
    size_t span = lab_layers_span(l, *i);
    int depth = l->all[*i].depth;
    const lab_spec_layer *before;
    if (!*i) return 0;
    before = &l->all[*i - 1];
    if (before->depth > depth || (before->depth == depth && before->kind == LAB_LAYER_RES)) {
        deepen(l, *i, span, 1); /* into the group that ends there */
        return 1;
    }
    if (before->depth < depth) deepen(l, *i, span, -1); /* out of the one that starts there */
    swap_with_previous(l, *i, span);
    --*i;
    return 1;
}

static int move_down(lab_spec_layers *l, size_t *i) {
    size_t span = lab_layers_span(l, *i), next = *i + span;
    int depth = l->all[*i].depth;
    if (next == l->count || l->all[next].depth < depth) {
        if (!depth) return 0;
        deepen(l, *i, span, -1); /* out of the group that ends there */
        return 1;
    }
    if (l->all[next].kind == LAB_LAYER_RES) deepen(l, *i, span, 1); /* into the one that starts there */
    swap_with_next(l, *i, span);
    ++*i;
    return 1;
}

int lab_layers_move(lab_spec_layers *l, size_t *i, int by) { return by < 0 ? move_up(l, i) : move_down(l, i); }

/* ------------------------------------------------------ into the command */

/* a value of the field as it stands in the command, without its key: its first part, and *rest ("": none) */
static const char *write_value(const lab_field *f, const char *text, const char *more, const char **rest) {
    const lab_choice *c = f->choices;
    text = lab_or_none(text);
    more = lab_or_none(more);
    while (c && c->value && strcmp(c->value, text)) c++;
    *rest = c && c->value && c->more && *more ? more : "";
    return **rest ? c->written : text;
}

void lab_spec_write_layer(const lab_spec_layer *x, lab_text *out) {
    const lab_layer_type *type = &lab_layer_types[x->kind];
    int i;
    out->n = 0;
    if (x->kind == LAB_LAYER_RES) {
        lab_text_say(out, "res(");
        return;
    }
    lab_text_say(out, "%s%s%s", lab_or_none(x->number), type->tag[0] ? ":" : "", type->tag);
    for (i = 0; type->fields[i].type; i++) {
        const lab_field *f = &type->fields[i];
        const char *rest, *value = write_value(f, x->values[i].text, x->values[i].more, &rest);
        if (!value[0] && !rest[0]) continue;
        if (f->type == LAB_FIELD_FLAG) lab_text_say(out, ":%s", f->key);
        else lab_text_say(out, ":%s%s%s%s", f->key, f->key[0] ? "=" : "", value, rest);
    }
}

/* the layers of a list, the first of which has the number `first` */
static int add_layers(lab_command *c, const lab_spec_layers *l, int first) {
    lab_text text = {0};
    size_t i;
    int k, next;
    for (i = 0; i < l->count; i++) {
        const lab_spec_layer *x = &l->all[i];
        lab_spec_write_layer(x, &text);
        if (text.is_broken) c->is_broken = 1;
        lab_command_add(c, lab_text_of(&text), first + (int)i);
        next = i + 1 < l->count ? l->all[i + 1].depth : 0;
        for (k = x->depth + (x->kind == LAB_LAYER_RES); k > next; k--) lab_command_add(c, ")", first + (int)i);
    }
    lab_text_free(&text);
    return first + (int)l->count;
}

static void add_input(const lab_spec *s, lab_command *c, int *layers) {
    const lab_spec_body *b = &s->bodies[s->kind];
    int i, image = b->image_first ? 0 : 1, first = 0;
    if (!lab_model_has_join(s->kind)) {
        if (s->kind == LAB_MODEL_TEXT) lab_command_add(c, "text", LAB_PART_NONE);
        lab_command_add(c, lab_or_none(b->size), LAB_PART_SIZE);
        return;
    }
    lab_command_add(c, "join(", LAB_PART_NONE);
    for (i = 0; i < 2; i++) {
        int is_image = i == image;
        lab_layers_at at = is_image ? LAB_LAYERS_IMAGE : LAB_LAYERS_TEXT;
        lab_command_add(c, is_image ? "image" : "text", LAB_PART_NONE);
        lab_command_add(c, lab_or_none(is_image ? b->image : b->size), is_image ? LAB_PART_IMAGE : LAB_PART_SIZE);
        /* (the image's are counted first, wherever they are) */
        first = is_image ? 0 : (int)b->layers[LAB_LAYERS_IMAGE].count;
        add_layers(c, &b->layers[at], first);
        lab_command_add(c, i ? ")" : "+", LAB_PART_NONE);
    }
    *layers = (int)(b->layers[LAB_LAYERS_IMAGE].count + b->layers[LAB_LAYERS_TEXT].count);
}

char *lab_option_written(const lab_field *f, const lab_option_value *v) {
    const char *text = lab_or_none(v->text), *more = lab_or_none(v->more);
    size_t n = strlen(text) + strlen(more) + 64; /* (a choice's written part is short) */
    const lab_choice *c = f->choices;
    char *out;
    while (c && c->value && strcmp(c->value, text)) c++;
    if (c && c->value && c->more) n += strlen(c->written);
    out = malloc(n);
    if (out) {
        const char *rest, *first = write_value(f, text, more, &rest);
        snprintf(out, n, "%s%s", first, rest); /* (it fits: n is counted for it) */
    }
    return out;
}

int lab_option_value_set(lab_option_value *v, const char *text, const char *more) {
    char *t = NULL, *m = NULL;
    if (lab_say(&t, "%s", text) || lab_say(&m, "%s", more)) {
        free(t);
        free(m);
        return -1;
    }
    free(v->text);
    free(v->more);
    v->text = t;
    v->more = m;
    return 0;
}

void lab_option_values_free(lab_option_value *all, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        free(all[i].text);
        free(all[i].more);
        all[i].text = all[i].more = NULL;
    }
}

static void add_option(lab_command *c, size_t option, const lab_option_value *v) {
    const lab_field *f = &lab_options[option];
    int part = LAB_PART_OPTION + (int)option;
    char *value = lab_option_written(f, v);
    if (!value) {
        c->is_broken = 1;
        return;
    }
    if (f->type == LAB_FIELD_LINES) { /* (round 6a: --require) the option again for each line */
        const char *at = value, *end;
        for (; *at; at = *end ? end + 1 : end) {
            char *line;
            end = strchr(at, '\n');
            if (!end) end = at + strlen(at);
            if (end == at || (end == at + 1 && *at == '\r')) continue;
            line = malloc((size_t)(end - at) + 1);
            if (!line) {
                c->is_broken = 1;
                break;
            }
            memcpy(line, at, (size_t)(end - at));
            line[end - at] = '\0';
            if (end > at && line[end - at - 1] == '\r') line[end - at - 1] = '\0';
            lab_command_add(c, f->key, part);
            lab_command_add(c, line, part);
            free(line);
        }
        free(value);
        return;
    }
    if (value[0] && f->key[0]) lab_command_add(c, f->key, part);
    if (value[0] && f->type != LAB_FIELD_FLAG) lab_command_add(c, value, part);
    free(value);
}

void lab_spec_command(const lab_spec *s, lab_command *c) {
    int layers = 0;
    size_t i;
    add_input(s, c, &layers);
    add_layers(c, &s->bodies[s->kind].layers[LAB_LAYERS_MAIN], layers);
    if (s->kind == LAB_MODEL_DIFFUSION) lab_command_add(c, "--diffusion", LAB_PART_NONE);
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        if (lab_option_fits(s, i)) add_option(c, i, &s->options[i]);
}

/* A text in quotes, a ' in it in others: as the program's own prompt and the shells of Unix read it. Returns where it
 * ends. */
static char *write_quoted(char *out, const char *text) {
    for (; *text; text++) {
        if (*text == '\'') out += sprintf(out, "'\"'\"'");
        else *out++ = *text;
    }
    return out;
}

char *lab_write_word(char *out, const char *word) {
    *out++ = ' ';
    if (*word && !strpbrk(word, " \t\"'\\#$&|;<>()*?[]{}!`")) return out + sprintf(out, "%s", word);
    *out++ = '\'';
    out = write_quoted(out, word);
    *out++ = '\'';
    return out;
}

/* All from a "join(" or "res(" at i to its ")" is one word: 'res( 8:relu 4 )', as in the program's help. Returns where
 * the next is. */
static size_t write_group(char **out, const lab_command *c, size_t i) {
    int depth = 0;
    *(*out)++ = ' ';
    *(*out)++ = '\'';
    do {
        const char *word = c->args[i++];
        depth += strchr(word, '(') ? 1 : *word == ')' ? -1 : 0;
        *out = write_quoted(*out, word);
        *(*out)++ = depth ? ' ' : '\'';
    } while (depth && i < c->count);
    return i;
}

char *lab_spec_line(const lab_wish *w) {
    const lab_command *c = &w->command;
    size_t i, size = 64 + 5 * strlen(w->name ? w->name : "");
    char *line, *out;
    for (i = 0; i < c->count; i++) size += 5 * strlen(c->args[i]) + 4;
    line = malloc(size);
    if (!line) return NULL;
    out = line + sprintf(line, "new");
    for (i = 0; i < c->count;) {
        if (c->parts[i] < LAB_PART_OPTION && strchr(c->args[i], '(')) i = write_group(&out, c, i);
        else out = lab_write_word(out, c->args[i++]);
    }
    if (w->name && w->name[0]) out = lab_write_word(out + sprintf(out, " --name"), w->name);
    if (w->overwrite) out += sprintf(out, " --overwrite");
    *out = '\0';
    return line;
}

/* ------------------------------------------------------ from a command */

/* the next word of a text; the command may have several in one argument: "res( 8:relu 4 )" */
static const char *next_word(const char *at, lab_text *out) {
    size_t length;
    at += strspn(at, " \t");
    length = strcspn(at, " \t");
    out->n = 0;
    lab_text_add(out, at, length); /* (whole: round 5c, a word kept 63 characters) */
    return at + length;
}

/* `piece` is this field's: "k=3", "relu", "untied"; its value then, whole (held: lab_hold) */
static int read_value(const lab_field *f, const char *piece, lab_value *v) {
    size_t key = strlen(f->key);
    const lab_choice *c;
    if (f->type == LAB_FIELD_FLAG) {
        if (!strcmp(piece, f->key)) lab_held_set(&v->text, "1");
        return !strcmp(piece, f->key);
    }
    if (key && (strncmp(piece, f->key, key) || piece[key] != '=')) return 0;
    piece += key ? key + 1 : 0;
    if (f->type != LAB_FIELD_CHOICE) {
        lab_held_set(&v->text, piece);
        return *v->text || !*piece;
    }
    for (c = f->choices; c->value; c++) {
        size_t written = c->more ? strlen(c->written) : 0;
        int has_more = c->more && !strncmp(piece, c->written, written) && (written || strpbrk(piece, ":,"));
        if (!has_more && strcmp(piece, c->value)) continue;
        lab_held_set(&v->text, c->value);
        if (has_more) lab_held_set(&v->more, piece + written);
        return 1;
    }
    return 0;
}

/* the kinds of a layer with this tag; a block and a dense layer are written alike */
static lab_layer_kind kind_of(const char *tag, lab_model_kind model, int has_steps) {
    int i;
    if (!*tag) return has_steps ? LAB_LAYER_BLOCK : LAB_LAYER_DENSE;
    for (i = 0; i < LAB_LAYER_KIND_COUNT && strcmp(lab_layer_types[i].tag, tag); i++) {
    }
    if (i == LAB_LAYER_OUT && (model == LAB_MODEL_IMAGE || model == LAB_MODEL_DIFFUSION)) return LAB_LAYER_IMAGE_OUT;
    return (lab_layer_kind)i;
}

/* "8:conv:k=3:relu"; 0 = it is no layer that is known here */
static int read_layer(const char *word, lab_model_kind model, int has_steps, lab_spec_layer *x) {
    char tag[16] = "";
    lab_text piece = {0}; /* (whole) */
    size_t digits = strcspn(word, ":"), length;
    const char *at = word + digits;
    int i;
    lab_text_add(&piece, word, digits);
    lab_held_set(&x->number, lab_text_of(&piece));
    if (*at) {
        length = strcspn(at + 1, ":");
        snprintf(tag, sizeof tag, "%.*s", (int)length, at + 1);
        for (i = 0; i < LAB_LAYER_KIND_COUNT && strcmp(lab_layer_types[i].tag, tag); i++) {
        }
        if (i == LAB_LAYER_KIND_COUNT) tag[0] = '\0'; /* (an option) */
        else at += 1 + length;
    }
    x->kind = kind_of(tag, model, has_steps);
    for (; *at; at += 1 + length) {
        const lab_field *f = lab_layer_types[x->kind].fields;
        length = strcspn(at + 1, ":");
        piece.n = 0;
        lab_text_add(&piece, at + 1, length);
        for (i = 0; f[i].type; i++)
            if (!lab_or_none(x->values[i].text)[0] && read_value(&f[i], lab_text_of(&piece), &x->values[i])) break;
        if (!f[i].type || piece.is_broken) {
            lab_text_free(&piece);
            return 0;
        }
    }
    lab_text_free(&piece);
    return 1;
}

/* (it takes what x holds: also when there is no room) */
static int append_layer(lab_spec_layers *l, lab_spec_layer *x) {
    if (!open_gap(l, l->count, 1)) {
        let_go_layer(x);
        return 0;
    }
    l->all[l->count - 1] = *x;
    return 1;
}

/* where the reading of a command is */
typedef struct reading {
    lab_spec *to;       /* its kind and its bodies are read into */
    lab_spec_body *body;
    lab_layers_at at;
    int depth, has_steps, is_joining;
    int wants;          /* 1: a text's length, 2: an image's shape, 3: the input */
    const char *problem; /* what is not known here */
} reading;

/* A model that reads numbers, an image or a series starts with that: 2, 28x28, 64x4 (one of two numbers is an image,
 * if a layer is an image's). */
static lab_model_kind kind_by_input(const char *input, const lab_command *c) {
    const char *x = strchr(input, 'x');
    size_t i;
    if (!x) return LAB_MODEL_NUMBERS;
    if (strchr(x + 1, 'x')) return LAB_MODEL_IMAGE;
    for (i = 0; i < c->count; i++)
        if (strstr(c->args[i], ":conv") || strstr(c->args[i], ":pool") || strstr(c->args[i], ":patch"))
            return LAB_MODEL_IMAGE;
    return LAB_MODEL_SERIES;
}

static lab_model_kind find_kind(const lab_command *c) {
    lab_text first = {0};
    const char *word;
    lab_model_kind kind;
    next_word(c->count ? c->args[0] : "", &first);
    word = lab_text_of(&first);
    if (!strcmp(word, "text")) kind = LAB_MODEL_TEXT;
    else if (strncmp(word, "join(", 5)) kind = kind_by_input(word, c);
    else kind = lab_command_find(c, "--diffusion") < c->count ? LAB_MODEL_DIFFUSION : LAB_MODEL_JOIN;
    lab_text_free(&first);
    return kind;
}

static int take_word(reading *r, const char *word) {
    lab_spec_layer x = {0};
    if (r->wants) {
        const char **to = r->wants == 2 ? &r->body->image : &r->body->size;
        r->wants = 0;
        lab_held_set(to, word); /* (whole) */
        return **to || !*word;
    }
    if (!strcmp(word, "join(")) r->is_joining = 1;
    else if (r->is_joining && !strcmp(word, "text")) r->at = LAB_LAYERS_TEXT, r->wants = 1;
    else if (r->is_joining && !strcmp(word, "image")) {
        r->at = LAB_LAYERS_IMAGE;
        r->wants = 2;
        r->body->image_first = !lab_or_none(r->body->size)[0];
    } else if (r->is_joining && !strcmp(word, "+")) r->has_steps = 0;
    else if (!strcmp(word, ")")) {
        if (r->depth) r->depth--;
        else if (r->is_joining) r->is_joining = 0, r->at = LAB_LAYERS_MAIN, r->has_steps = 1;
        else return 0;
    } else if (!strcmp(word, "res(")) {
        x.kind = LAB_LAYER_RES;
        x.depth = r->depth++;
        return append_layer(&r->body->layers[r->at], &x);
    } else {
        x.depth = r->depth;
        if (!read_layer(word, r->to->kind, r->has_steps, &x)) {
            let_go_layer(&x); /* an image in squares ends with a dense layer, 10:softmax, which is no block */
            x.depth = r->depth;
            if (!r->has_steps || !read_layer(word, r->to->kind, 0, &x)) {
                let_go_layer(&x);
                return 0;
            }
        }
        if (x.kind == LAB_LAYER_PATCH || x.kind == LAB_LAYER_PROJ || x.kind == LAB_LAYER_EMBED) r->has_steps = 1;
        if (x.kind == LAB_LAYER_LAST || x.kind == LAB_LAYER_MEAN) r->has_steps = 0;
        return append_layer(&r->body->layers[r->at], &x);
    }
    return 1;
}

/* An image in squares may end without its mean being written: then the last layer is the dense one that is the
 * output. */
static void find_output(reading *r) {
    lab_spec_layers *l = &r->body->layers[LAB_LAYERS_MAIN];
    lab_text word = {0};
    lab_spec_layer x = {0};
    if (r->to->kind != LAB_MODEL_IMAGE || !r->has_steps || !l->count) return;
    if (l->all[l->count - 1].kind != LAB_LAYER_BLOCK) return;
    lab_spec_write_layer(&l->all[l->count - 1], &word);
    x.depth = l->all[l->count - 1].depth;
    if (!word.is_broken && read_layer(lab_text_of(&word), LAB_MODEL_IMAGE, 0, &x)) {
        let_go_layer(&l->all[l->count - 1]);
        l->all[l->count - 1] = x;
    } else {
        let_go_layer(&x);
    }
    lab_text_free(&word);
}

/* An option's value, whole, into *v; 0: it is not this field's (or there is no memory) */
static int read_option(const lab_field *f, const char *piece, lab_option_value *v) {
    lab_value read = {0};
    int found = read_value(f, piece, &read);
    if (found) found = !lab_option_value_set(v, lab_or_none(read.text), lab_or_none(read.more));
    lab_let_go(read.text);
    lab_let_go(read.more);
    return found;
}

/* the option at c->args[*i], and its value */
static int take_option(reading *r, const lab_command *c, size_t *i) {
    size_t k;
    if (!strcmp(c->args[*i], "--diffusion")) return 1;
    for (k = 0; k < LAB_OPTION_COUNT; k++) {
        const lab_field *f = &lab_options[k];
        lab_option_value *v = &r->to->options[k];
        lab_field alone = *f;
        alone.key = "";
        if (f->type == LAB_FIELD_FLAG || !f->key[0]) {
            if (read_option(f, c->args[*i], v)) return 1;
            continue;
        }
        if (strcmp(c->args[*i], f->key)) continue;
        if (f->type == LAB_FIELD_LINES && lab_or_none(v->text)[0]) { /* (round 6a) one more line */
            char *more = NULL;
            int read;
            if (++*i >= c->count || lab_say(&more, "%s\n%s", v->text, c->args[*i])) {
                free(more);
                return 0;
            }
            read = !lab_option_value_set(v, more, "");
            free(more);
            return read;
        }
        return ++*i < c->count && read_option(&alone, c->args[*i], v);
    }
    return 0;
}

static void free_body(lab_spec_body *b) {
    size_t k;
    int i;
    for (i = 0; i < LAB_LAYERS_AT_COUNT; i++) {
        for (k = 0; k < b->layers[i].count; k++) let_go_layer(&b->layers[i].all[k]);
        free(b->layers[i].all);
    }
    lab_let_go(b->size);
    lab_let_go(b->image);
    memset(b, 0, sizeof *b);
}

int lab_spec_read(lab_spec *s, const lab_command *c, char **why) {
    lab_spec *to = calloc(1, sizeof *to); /* (only the body of its kind is used) */
    reading r = {0};
    lab_text word = {0};
    size_t i;
    int failed = !to || c->is_broken;
    lab_say(why, "out of memory");
    if (failed) {
        free(to);
        return -1;
    }
    to->kind = find_kind(c);
    r.to = to;
    r.body = &to->bodies[to->kind];
    r.at = LAB_LAYERS_MAIN;
    r.wants = lab_model_has_join(to->kind) ? 0 : 3;
    for (i = 0; i < c->count && !failed; i++) {
        const char *at = c->args[i];
        size_t option = i;
        if (!strncmp(at, "--", 2)) {
            failed = !take_option(&r, c, &i);
            if (failed) lab_say(why, "“%s” is not known here", c->args[option]);
            continue;
        }
        while (!failed && *(at = at + strspn(at, " \t"))) {
            at = next_word(at, &word);
            if (word.is_broken) {
                failed = 1; /* (why says: no memory) */
                break;
            }
            if (r.wants == 3 && !strcmp(lab_text_of(&word), "text")) continue; /* (its length follows) */
            failed = !take_word(&r, lab_text_of(&word));
            if (failed) lab_say(why, "“%s” is not known here", lab_text_of(&word));
        }
    }
    lab_text_free(&word);
    find_output(&r);
    if (failed) {
        free_body(r.body);
        lab_option_values_free(to->options, LAB_OPTION_COUNT);
    } else {
        free_body(&s->bodies[to->kind]);
        s->kind = to->kind;
        s->bodies[to->kind] = *r.body;
        lab_option_values_free(s->options, LAB_OPTION_COUNT);
        memcpy(s->options, to->options, sizeof s->options); /* (they are its own now) */
    }
    free(to);
    return failed ? -1 : 0;
}

int lab_spec_init(lab_spec *s) {
    char *ignored = NULL;
    int i, failed = 0;
    memset(s, 0, sizeof *s);
    for (i = LAB_MODEL_KIND_COUNT - 1; i >= 0; i--) { /* (the first is the kind that is chosen then) */
        lab_command c = {0};
        lab_command_add(&c, examples[i], LAB_PART_NONE);
        if (i == LAB_MODEL_DIFFUSION) lab_command_add(&c, "--diffusion", LAB_PART_NONE);
        failed |= lab_spec_read(s, &c, &ignored);
        lab_command_free(&c);
    }
    free(ignored);
    return failed ? -1 : 0;
}

void lab_spec_free(lab_spec *s) {
    int i;
    for (i = 0; i < LAB_MODEL_KIND_COUNT; i++) free_body(&s->bodies[i]);
    lab_option_values_free(s->options, LAB_OPTION_COUNT);
}

/* ------------------------------------------------------------ what is empty */

static int is_whole(const char *text) {
    size_t digits = strspn(text, "0123456789");
    return digits && !text[digits] && strspn(text, "0") < digits;
}

/* what is wrong with a layer, without the others; 0 = nothing */
static int layer_problem(const lab_spec_layers *l, size_t i, char **why) {
    const lab_spec_layer *x = &l->all[i];
    const lab_layer_type *type = &lab_layer_types[x->kind];
    int k;
    if (x->kind == LAB_LAYER_RES) {
        if (lab_layers_span(l, i) > 1) return 0;
        lab_say(why, "%s has no layer in it yet", type->name);
        return -1;
    }
    if (!is_whole(lab_or_none(x->number))) {
        lab_say(why, "%s needs a whole number, 1 or more, for “%s”", type->name, type->number);
        return -1;
    }
    for (k = 0; type->fields[k].type; k++) {
        if (!type->fields[k].initial || lab_or_none(x->values[k].text)[0]) continue;
        lab_say(why, "%s needs a number for “%s”", type->name, type->fields[k].label);
        return -1;
    }
    return 0;
}

static int option_problem(const lab_spec *s, size_t option, char **why) {
    const lab_option_value *v = &s->options[option];
    const lab_choice *c = lab_options[option].choices;
    while (c && c->value && strcmp(c->value, lab_or_none(v->text))) c++;
    if (!c || !c->value || !c->more || c->written[0] || lab_or_none(v->more)[0]) return 0;
    lab_say(why, "%s: say which outputs have which loss", lab_options[option].label);
    return -1;
}

int lab_spec_problem(const lab_spec *s, int *part, char **why) {
    const lab_spec_body *b = &s->bodies[s->kind];
    size_t i;
    int at;
    *part = LAB_PART_SIZE;
    if (!lab_or_none(b->size)[0]) return lab_say(why, "The size of the input is needed"), -1;
    *part = LAB_PART_IMAGE;
    if (lab_model_has_join(s->kind) && !lab_or_none(b->image)[0])
        return lab_say(why, "The shape of the image is needed"), -1;
    *part = 0;
    for (at = 0; at < LAB_LAYERS_AT_COUNT; at++)
        for (i = 0; i < b->layers[at].count; i++, ++*part)
            if (layer_problem(&b->layers[at], i, why)) return -1;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        *part = LAB_PART_OPTION + (int)i;
        if (lab_option_fits(s, i) && option_problem(s, i, why)) return -1;
    }
    *part = LAB_PART_NONE;
    return 0;
}
