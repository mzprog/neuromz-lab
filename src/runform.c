/* runform.c — a run of a model as the user writes it, and its command. */
#include "runform.h"

#include "backend/text.h"
#include "trainform.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
/* the ways that take an option, and where */
#define W (1u << LAB_WAY_WRITE)
#define C (1u << LAB_WAY_CHAT)
#define D (1u << LAB_WAY_DRAW)
#define I (1u << LAB_WAY_IMAGE)
#define N (1u << LAB_WAY_NUMBERS)
#define R (1u << LAB_WAY_ROWS)
#define M (1u << LAB_WAY_SAMPLE)
#define F (1u << LAB_WAY_FILE)
#define T (1u << LAB_WAY_TEST)
#define IM (1u << LAB_WAY_IMPORTANCE)
#define TR (1u << LAB_WAY_TRACE)
#define ST (1u << LAB_WAY_STEP)
#define GR (1u << LAB_WAY_GRADCHECK)
#define CO (1u << LAB_WAY_COMPARE)
#define RO (1u << LAB_WAY_ROW)
#define WE (1u << LAB_WAY_WEIGHTS)
#define FI (1u << LAB_WAY_FILTERS)
#define VO (1u << LAB_WAY_VOCAB)
#define PA (1u << LAB_WAY_PARAMS)
#define GA (1u << LAB_WAY_GATES)
#define AT (1u << LAB_WAY_ATTENTION)
#define PASS (TR | ST | GR)      /* one sample goes through the model */
#define LONG_TEXT (CO | GA | AT) /* a text does */
#define TABLE (F | T | IM | RO)
#define COMPUTES (W | C | D | I | N | R | M | F | T | IM | PASS | RO | LONG_TEXT)
#define S (1u << 30)
#define H (1u << 31)
#define ALL (S | H)
#define END_OF_CHOICES {NULL, NULL, NULL, NULL}
#define NO_END "none"

static const lab_choice ends[] = {{NO_END, "no text ends it", NULL, NULL},
                                  {"at", "this text", "The text; \\n is a line break", ""},
                                  END_OF_CHOICES};
static const lab_choice headers[] = {{"--header", "names of columns", NULL, NULL},
                                     {"--no-header", "a row of numbers", NULL, NULL},
                                     END_OF_CHOICES};
static const lab_choice scales[] = {{"none", "none", NULL, NULL},
                                    {"minmax", "minmax", "To the range: -1,1", "minmax:"},
                                    {"zscore", "zscore", NULL, NULL},
                                    {"last", "last", NULL, NULL},
                                    END_OF_CHOICES};
static const lab_choice target_scales[] = {{"none", "none", NULL, NULL},
                                           {"same", "same as the inputs", NULL, NULL},
                                           {"diff", "diff: the scale only", NULL, NULL},
                                           {"each", "each its own", "As same,none,diff", ""},
                                           END_OF_CHOICES};
static const lab_choice devices[] = {{"auto", "auto", NULL, NULL},
                                     {"cpu", "cpu", NULL, NULL},
                                     {"cuda", "cuda", NULL, NULL},
                                     END_OF_CHOICES};
static const lab_choice drivers[] = {{"native", "native", NULL, NULL}, {"cudnn", "cudnn", NULL, NULL}, END_OF_CHOICES};
static const lab_choice kernels[] = {{"fast", "fast", NULL, NULL}, {"reference", "reference", NULL, NULL},
                                     END_OF_CHOICES};

#define TEXT(key, label, hint, group, where) {LAB_FIELD_TEXT, key, label, hint, NULL, NULL, group, where}
#define FLAG(key, label, group, where) {LAB_FIELD_FLAG, key, label, NULL, NULL, NULL, group, where}
#define FILE_OF(key, label, hint, group, where) {LAB_FIELD_FILE, key, label, hint, NULL, NULL, group, where}
#define SAVE(key, label, hint, group, where) {LAB_FIELD_SAVE, key, label, hint, NULL, NULL, group, where}
#define LINES(key, label, hint, group, where) {LAB_FIELD_LINES, key, label, hint, NULL, NULL, group, where}
#define CHOICE(key, label, hint, choices, group, where) \
    {LAB_FIELD_CHOICE, key, label, hint, choices, NULL, group, where}

static const lab_field all[] = {
    FILE_OF("--file", "Or the text of a file", "None: the text above", LAB_RUN_INPUT, W | ALL),
    FILE_OF("--image", "Image that it reads", "A PNG file", LAB_RUN_INPUT, W | I | PASS | ALL),
    FILE_OF("--rows", "File with the rows", "Numbers, a row in each line", LAB_RUN_INPUT, R | ALL),
    TEXT("--sample", "Number of the row", "From 1 on", LAB_RUN_INPUT, M | PASS | ALL),
    TEXT("sample", "Number of the row", "From 1 on", LAB_RUN_INPUT, RO | ALL),
    TEXT("--target", "What it shall answer", "", LAB_RUN_INPUT, PASS | ALL),
    TEXT("--from", "Begin after so many characters", "0", LAB_RUN_INPUT, LONG_TEXT | ALL),
    TEXT("--chars", "Only so many characters", "", LAB_RUN_INPUT, LONG_TEXT | ALL),
    LINES(LAB_RUN_MODELS, "Models to compare it with, one in each line", "Up to 5", LAB_RUN_INPUT, CO | ALL),
    TEXT("--limit", "Only so many rows", "All", LAB_RUN_INPUT, F | T | IM | ALL),
    TEXT("--sample", "Only so many rows, at random", "All", LAB_RUN_INPUT, IM | ALL),
    TEXT("--noise", "Noise: sigma, 0 to 255", "None", LAB_RUN_INPUT, F | T | ALL),
    FLAG("--resize", "Resize the images", LAB_RUN_INPUT, W | I | M | F | T | ALL),
    TEXT("--batch", "Rows at once", "As many as fit", LAB_RUN_INPUT, T | ALL),
    /* (round 6a; on a server with count-options: run.c) */
    TEXT("--confusion-max", "Confusion matrix up to so many outputs", "100", LAB_RUN_RESULTS, T | ALL),

    TEXT("--length", "Length", "", LAB_RUN_WRITES, W | C | ALL),
    TEXT("--temperature", "Temperature", "0.7", LAB_RUN_WRITES, W | C | ALL),
    TEXT("--top-k", "Only the k likeliest", "", LAB_RUN_WRITES, W | C | ALL),
    TEXT("--top-p", "Only up to probability", "0: off", LAB_RUN_WRITES, W | ALL),
    TEXT("--repetition-penalty", "Repetition penalty", "1: off", LAB_RUN_WRITES, W | ALL),
    TEXT("--steps", "Steps", "", LAB_RUN_WRITES, D | ALL),
    TEXT("--guidance", "Guidance by the text", "", LAB_RUN_WRITES, D | ALL),
    TEXT("--seed", "Seed", "", LAB_RUN_WRITES, W | C | D | I | F | T | IM | ALL),
    /* (round 6d: or a collection, whose nearest items come before the text; its --k for chat too) */
    TEXT("--context", "Sees so much at once, or a collection", "", LAB_RUN_WRITES, W | C | ALL),
    TEXT("--k", "Items of the collection", "", LAB_RUN_WRITES, W | C | ALL),
    CHOICE("--end", "Ends at", "", ends, LAB_RUN_WRITES, W | ALL),
    FLAG("--no-cache", "Compute all anew", LAB_RUN_WRITES, W | ALL),
    LINES("--stop", "Also ends at these texts, one in each line", "None; \\n is a line break", LAB_RUN_WRITES,
          W | ALL),
    TEXT("--groups", "Groups of inputs", "Each input alone", LAB_RUN_WRITES, IM | ALL),
    TEXT("--repeats", "Shuffles of each group", "5", LAB_RUN_WRITES, IM | ALL),
    TEXT("--layer", "Number of the layer", "The first one", LAB_RUN_WRITES, TR | ST | CO | AT | ALL),
    TEXT("--head", "Number of the head", "", LAB_RUN_WRITES, TR | ST | AT | ALL),
    TEXT("--unit", "Number of the unit", "", LAB_RUN_WRITES, TR | ST | ALL),
    TEXT("--pos", "Position in the text, from 0 on", "", LAB_RUN_WRITES, TR | ST | ALL),
    TEXT("--at", "Channel, row and column", "As 1,14,14", LAB_RUN_WRITES, TR | ST | ALL),
    TEXT(LAB_RUN_TRAINING, "Options of the training", "The model's; or --lr 0.01", LAB_RUN_WRITES, TR | ST | ALL),
    FLAG("--full", "All of it", LAB_RUN_WRITES, TR | ST | CO | WE | VO | GA | AT | ALL),
    FLAG("--explain", "With explanations", LAB_RUN_WRITES, IM | PASS | CO | PA | GA | AT | ALL),
    FLAG("--ascii", "Only plain characters", LAB_RUN_WRITES, TR | ST | CO | VO | PA | GA | AT | ALL),
    FLAG("--verbose", "Show each value, too", LAB_RUN_WRITES, TR | ST | ALL),

    TEXT("--count", "How many", "", LAB_RUN_RESULTS, W | D | ALL),
    FLAG("--continuation", "Without the given text", LAB_RUN_RESULTS, W | ALL),
    FLAG("--escape", "Line breaks as \\n", LAB_RUN_RESULTS, W | ALL),
    FLAG("--new-only", "Only new names", LAB_RUN_RESULTS, W | ALL),
    SAVE("--out", "Save to", "", LAB_RUN_RESULTS, W | D | I | F | T | TR | ST | WE | ALL),
    TEXT("--run", "Then run a command", "None", LAB_RUN_RESULTS, W | ALL),
    FLAG("--no-out-header", "No names of columns", LAB_RUN_RESULTS, F | H),
    FLAG("--no-weights", "Without the weights", LAB_RUN_RESULTS, TR | ST | ALL),
    SAVE("-o", "Save the model to", "None: the step is not kept", LAB_RUN_RESULTS, ST | H),

    TEXT("--inputs", "Input columns", "As many as it reads", LAB_RUN_COLUMNS, TABLE | ALL),
    TEXT("--targets", "Target columns", "Those after them", LAB_RUN_COLUMNS, TABLE | ALL),
    CHOICE("", "The first row has", "Default: by its look", headers, LAB_RUN_COLUMNS, M | PASS | TABLE | ALL),

    TEXT("--window", "Rows in a window", "None: single rows", LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--stride", "Rows between windows", "1", LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--horizon", "Targets so many rows on", "0", LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--series", "Column of the series", "None: one series", LAB_RUN_WINDOWS, TABLE | ALL),
    CHOICE("--window-scale", "Scale each window", "Default: none", scales, LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--scale-columns", "Columns scaled together", "All inputs", LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--scale-ref", "Reference column (last)", "The last scaled one", LAB_RUN_WINDOWS, TABLE | ALL),
    CHOICE("--scale-targets", "Scale the targets", "Default: none", target_scales, LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--scale-only", "Scaled without a shift", "None", LAB_RUN_WINDOWS, TABLE | ALL),
    TEXT("--window-rows", "Column of window ends", "None: every row", LAB_RUN_WINDOWS, TABLE | ALL),

    CHOICE("--device", "Device", "Default: auto", devices, LAB_RUN_PROGRAM, COMPUTES | ALL),
    CHOICE("--gpu-driver", "Driver of the GPU", "Default: the profile's", drivers, LAB_RUN_PROGRAM, COMPUTES | ALL),
    CHOICE("--cpu-kernels", "Kernels of the CPU", "Default: the profile's", kernels, LAB_RUN_PROGRAM,
           (COMPUTES & ~(PASS | CO)) | H),
    TEXT("--keep-alive", "Keep the GPU after it", "As the server does: 10m", LAB_RUN_PROGRAM,
         N | R | M | TABLE | GA | AT | S),
    TEXT("--queue-batch", "Batch of the queue", "None", LAB_RUN_PROGRAM, F | T | IM | S),
    TEXT("--tag", "Tags, with commas", "None", LAB_RUN_PROGRAM, F | T | IM | S),
    FLAG("--no-compress", "Send uncompressed", LAB_RUN_PROGRAM, W | M | F | T | IM | PASS | S),
    FLAG("--detach", "Only queue it", LAB_RUN_PROGRAM, F | T | IM | S),
};

_Static_assert(COUNT(all) == LAB_RUN_COUNT, "LAB_RUN_COUNT is how many options there are");

/* ------------------------------------------------------------- the table */

const lab_field *lab_run_field(size_t i) { return &all[i]; }

size_t lab_run_find(const char *key) {
    size_t i = 0;
    while (i < LAB_RUN_COUNT && strcmp(all[i].key, key)) i++;
    return i;
}

int lab_run_takes_data(lab_way way, const lab_traits *t) {
    if (way == LAB_WAY_WRITE) return t->writes_items && !t->has_tokens;
    return ((1u << way) & (M | F | T | IM | RO | PASS | LONG_TEXT)) != 0;
}

/* what the model has to be for an option that its way has */
static int suits(const lab_field *f, lab_way way, int is_local, const lab_traits *t) {
    int is_table = ((1u << way) & TABLE) != 0, is_pass = lab_way_takes_sample(way);
    int has_images = t->reads_images || t->draws_images, has_numbers = !t->is_sequence && !t->draws_images;
    if (!strcmp(f->key, "--image"))
        return way == LAB_WAY_IMAGE || (t->reads_images && (!is_pass || t->is_sequence) &&
                                        (is_local || way != LAB_WAY_GRADCHECK));
    if (!strcmp(f->key, "--resize")) return has_images;
    if (!strcmp(f->key, "--new-only")) return lab_run_takes_data(way, t);
    if (!strcmp(f->key, "--no-compress")) return lab_run_takes_data(way, t);
    if (!strcmp(f->key, "--noise")) return t->draws_images && !t->is_diffusion;
    if ((way == LAB_WAY_SAMPLE || is_pass) && !f->key[0]) return is_local && has_numbers;
    if (!strcmp(f->key, "--target")) return has_numbers;
    if (!strcmp(f->key, "--at")) return t->has_filters && !t->is_sequence;
    if (!strcmp(f->key, "--unit")) return t->is_sequence;
    if (!strcmp(f->key, "--head") || !strcmp(f->key, "--pos")) return t->has_attention;
    if (!strcmp(f->key, "--layer") && is_pass) return t->is_sequence && (t->has_attention || t->is_recurrent);
    if (!is_table) return 1;
    if (!strcmp(f->key, "--seed")) return t->draws_images || way == LAB_WAY_IMPORTANCE; /* (it draws the noise) */
    if (!strcmp(f->group, LAB_RUN_COLUMNS)) return *f->key ? !t->is_diffusion : has_numbers;
    if (!strcmp(f->group, LAB_RUN_WINDOWS)) return has_numbers;
    if (way != LAB_WAY_TEST) return 1;
    if (!strcmp(f->key, "--out") || !strcmp(f->key, "--detach") || !strcmp(f->key, "--queue-batch") ||
        !strcmp(f->key, "--tag"))
        return has_numbers;
    return 1;
}

int lab_run_fits(size_t i, lab_way way, int is_local, const lab_traits *t) {
    const lab_field *f = &all[i];
    return (f->kinds & (1u << way)) && (f->kinds & (is_local ? H : S)) && suits(f, way, is_local, t);
}

const char *lab_way_name(lab_way way) {
    static const char *const names[LAB_WAY_COUNT] = {
        [LAB_WAY_WRITE] = "Write text",
        [LAB_WAY_CHAT] = "Chat",
        [LAB_WAY_DRAW] = "Draw from a text",
        [LAB_WAY_IMAGE] = "Make an image from an image",
        [LAB_WAY_NUMBERS] = "Predict from numbers",
        [LAB_WAY_ROWS] = "Predict rows of numbers",
        [LAB_WAY_SAMPLE] = "Predict one row of data",
        [LAB_WAY_FILE] = "Predict all rows of data",
        [LAB_WAY_TEST] = "Test it on data",
        [LAB_WAY_IMPORTANCE] = "Rank its inputs",
        [LAB_WAY_TRACE] = "Trace a sample",
        [LAB_WAY_STEP] = "Make one step of training",
        [LAB_WAY_GRADCHECK] = "Check its gradients",
        [LAB_WAY_COMPARE] = "Compare what models remember",
        [LAB_WAY_ROW] = "Show a row of data",
        [LAB_WAY_WEIGHTS] = "Weights",
        [LAB_WAY_FILTERS] = "Filters",
        [LAB_WAY_VOCAB] = "Vocabulary",
        [LAB_WAY_PARAMS] = "Parameters",
        [LAB_WAY_GATES] = "Gates",
        [LAB_WAY_ATTENTION] = "Attention",
    };
    return names[way];
}

/* the model's setting of this name; "": it has none, or it is not known */
static const char *setting_of(const lab_model *m, const char *name) {
    size_t i;
    for (i = 0; m && i < m->setting_count; i++)
        if (!strcmp(m->settings[i].name, name)) return strcmp(m->settings[i].value, "none") ? m->settings[i].value : "";
    return "";
}

char *lab_run_default(size_t i, lab_way way, const lab_traits *t, const lab_model *m) {
    char *out = NULL;
    const lab_field *f = &all[i];
    const char *key = f->key, *own = !strcmp(key, "--length") || !strcmp(key, "--temperature") || !strcmp(key, "--end")
                                         ? setting_of(m, key + 2) : "";
    int is_chat = way == LAB_WAY_CHAT, names = t->writes_items;
    lab_say(&out, "%s", f->hint ? f->hint : "");
    if (!strcmp(key, "--end")) lab_say(&out, "Default: %s", *own ? own : "no text"); /* (the model's setting whole: round */
    else if (*own) lab_say(&out, "%s", own);                                 /* 5c cut it at 100 bytes) */
    else if (!strcmp(key, "--length")) lab_say(&out, "The model keeps none");
    else if (!strcmp(key, "--top-k")) lab_say(&out, "%s", is_chat ? "40" : "0: off");
    else if (!strcmp(key, "--steps")) lab_say(&out, "50");
    else if (!strcmp(key, "--guidance")) lab_say(&out, "3");
    else if (!strcmp(key, "--seed"))
        lab_say(&out, "%s", way == LAB_WAY_WRITE || way == LAB_WAY_DRAW ? "Another each time" : "1");
    else if (!strcmp(key, "--count")) lab_say(&out, "%s", way == LAB_WAY_WRITE && names ? "10" : "1");
    else if (!strcmp(key, "--context") && is_chat) lab_say(&out, "A collection's name; none: no collection");
    else if (!strcmp(key, "--context") && t->context) lab_say(&out, "%" PRId64 ", or a collection's name", t->context);
    else if (!strcmp(key, "--context")) lab_say(&out, "All of the text, or a collection's name");
    else if (!strcmp(key, "--k")) lab_say(&out, "The model's context-k");
    else if (!strcmp(key, "--out") && (way == LAB_WAY_DRAW || way == LAB_WAY_IMAGE)) lab_say(&out, "image.png");
    else if (!strcmp(key, "--out")) lab_say(&out, "None: it only shows here");
    else if (!strcmp(key, "--sample") && lab_way_takes_sample(way)) lab_say(&out, "None: the one above");
    else if (!strcmp(key, "--target") && t->names_classes) lab_say(&out, "A class; default: the row's");
    else if (!strcmp(key, "--target")) lab_say(&out, "Numbers; default: the row's");
    else if (!strcmp(key, "--chars"))
        lab_say(&out, "%s", way == LAB_WAY_COMPARE ? "65" : way == LAB_WAY_GATES ? "20000" : "4000");
    else if (!strcmp(key, "--head")) lab_say(&out, "%s", way == LAB_WAY_ATTENTION ? "The first one" : "The strongest");
    else if (!strcmp(key, "--unit")) lab_say(&out, "The strongest");
    else if (!strcmp(key, "--pos")) lab_say(&out, "The last one");
    return out;
}

/* ----------------------------------------------------------- the command */

void lab_runform_free(lab_runform *f) {
    free(f->given);
    free(f->data);
    lab_command_free(&f->said);
    lab_option_values_free(f->options, LAB_RUN_COUNT);
    f->given = f->data = NULL;
}

/* A text as the program reads it: \n is a line break, and \\ a backslash. */
static void add_text(lab_command *c, const char *text, int part) {
    char *escaped = malloc(2 * strlen(text) + 1), *out = escaped;
    if (!escaped) {
        c->is_broken = 1;
        return;
    }
    for (; *text; text++) {
        if (*text == '\n' || *text == '\\') *out++ = '\\';
        *out++ = *text == '\n' ? 'n' : *text;
    }
    *out = '\0';
    lab_command_add(c, escaped, part);
    free(escaped);
}

/* an argument for each part of the text between these characters; before each of them `key`, if it is not NULL */
static void add_split(lab_command *c, const char *text, const char *between, const char *key, int part) {
    char *copy = malloc(strlen(text) + 1), *at, *end;
    if (!copy) {
        c->is_broken = 1;
        return;
    }
    strcpy(copy, text);
    for (at = copy; *(at += strspn(at, between)); at = end) {
        int is_last;
        end = at + strcspn(at, between);
        is_last = !*end;
        *end = '\0';
        if (key) lab_command_add(c, key, part);
        lab_command_add(c, at, part);
        if (!is_last) end++;
    }
    free(copy);
}

static void add_given(const lab_runform *f, lab_way way, const lab_traits *t, lab_command *c) {
    const char *given = f->given ? f->given : "";
    int is_text = t->is_sequence && (lab_way_takes_sample(way) || ((1u << way) & LONG_TEXT));
    if (is_text && *given) lab_command_add(c, "--text", LAB_PART_GIVEN);
    if (way == LAB_WAY_DRAW || ((way == LAB_WAY_WRITE || is_text) && *given)) {
        /* (round 6c) the text as the program reads a typed one (\n a line break, \\ a backslash), written so that it
         * reads those bytes again */
        char *bytes = lab_typed_text(given, NULL);
        if (bytes) add_text(c, bytes, LAB_PART_GIVEN);
        else c->is_broken = 1;
        free(bytes);
    } else if (way == LAB_WAY_NUMBERS || (lab_way_takes_sample(way) && !is_text))
        add_split(c, given, " \t\r\n,;", NULL, LAB_PART_GIVEN);
}

static void add_data(const lab_runform *f, lab_way way, const lab_traits *t, lab_command *c) {
    if (!lab_run_takes_data(way, t) || !f->data || !*f->data) return;
    if (way != LAB_WAY_TEST) lab_command_add(c, "--data", LAB_PART_DATA);
    lab_command_add(c, f->data, way == LAB_WAY_TEST ? LAB_PART_GIVEN : LAB_PART_DATA);
}

static int is_number_text(const char *text) { return text[strspn(text, "0123456789+-.eE \t,;")] == '\0'; }

static void add_option(lab_command *c, size_t i, const lab_option_value *v) {
    const lab_field *f = &all[i];
    int part = LAB_PART_OPTION + (int)i, is_end = !strcmp(f->key, "--end");
    const char *text = lab_or_none(v->text);
    char *value;
    if (!strcmp(f->key, "--stop")) {
        add_split(c, text, "\n", "--stop", part);
        return;
    }
    if (!strcmp(f->key, LAB_RUN_MODELS) || !strcmp(f->key, LAB_RUN_TRAINING)) {
        add_split(c, text, *f->key == *LAB_RUN_MODELS ? "\r\n" : " \t", NULL, part);
        return;
    }
    if (!strcmp(f->key, "--target") && text[0]) { /* (they may be many) */
        lab_command_add(c, f->key, part);
        add_split(c, text, is_number_text(text) ? " \t,;" : "\n", NULL, part);
        return;
    }
    if (is_end && text[0] && strcmp(text, NO_END) && !lab_or_none(v->more)[0]) return; /* (it is not written yet) */
    value = lab_option_written(f, v); /* (whole) */
    if (!value) {
        c->is_broken = 1;
        return;
    }
    if (is_end && !strcmp(text, NO_END)) value[0] = '\0';
    else if (!value[0]) {
        free(value);
        return;
    }
    if (!strcmp(f->key, "--tag")) lab_add_tags(c, value, part);
    else {
        if (f->key[0]) lab_command_add(c, f->key, part);
        if (f->type != LAB_FIELD_FLAG) lab_command_add(c, value, part);
    }
    free(value);
}

void lab_runform_command(const lab_runform *f, lab_way way, int is_local, const lab_traits *t, lab_command *c) {
    size_t i, row = lab_run_find("sample");
    if (way == LAB_WAY_COMPARE) add_option(c, lab_run_find(LAB_RUN_MODELS), &f->options[lab_run_find(LAB_RUN_MODELS)]);
    if (way == LAB_WAY_ROW) add_option(c, row, &f->options[row]); /* (it is the view: `show sample 3`) */
    add_given(f, way, t, c);
    add_data(f, way, t, c);
    for (i = 0; i < LAB_RUN_COUNT; i++)
        if (i != row && strcmp(all[i].key, LAB_RUN_MODELS) && lab_run_fits(i, way, is_local, t))
            add_option(c, i, &f->options[i]);
    for (i = 0; way == LAB_WAY_CHAT && i < f->said.count; i++) {
        lab_command_add(c, "--say", LAB_PART_GIVEN);
        add_text(c, f->said.args[i], LAB_PART_GIVEN);
    }
}
