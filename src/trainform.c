/* trainform.c — a training as the user writes it, and its command. */
#include "trainform.h"

#include "backend/text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
#define S LAB_TRAIN_ON_SERVER
#define H LAB_TRAIN_HERE
#define ALL (S | H)
#define END_OF_CHOICES {NULL, NULL, NULL, NULL}

static const lab_choice headers[] = {{"--header", "names of columns", NULL, NULL},
                                     {"--no-header", "a row of numbers", NULL, NULL},
                                     END_OF_CHOICES};
static const lab_choice norm_groups[] = {{"feature", "each input value", NULL, NULL},
                                         {"channel", "each channel or column", NULL, NULL},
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
#define CHOICE(key, label, hint, choices, group, where) \
    {LAB_FIELD_CHOICE, key, label, hint, choices, NULL, group, where}

static const lab_field own[] = {
    TEXT("--as", "Train a copy named", "None: the model itself", LAB_TRAIN_MODEL, S),
    FILE_OF("-o", "Save the trained model to", "The file of the model", LAB_TRAIN_MODEL, H),

    FLAG("--stages", "A stage for each file", LAB_TRAIN_DATA, S),
    FLAG("--no-split", "Do not cut large files", LAB_TRAIN_DATA, S),
    TEXT("--label", "Keep versions named", "The stages: stage1, …", LAB_TRAIN_DATA, S),
    FLAG("--shuffle-files", "Shuffle the files", LAB_TRAIN_DATA, ALL),
    TEXT("--shuffle-files-from", "Shuffle them from epoch", "1", LAB_TRAIN_DATA, ALL),
    TEXT("--limit", "Rows of each file", "All", LAB_TRAIN_DATA, ALL),
    CHOICE("", "The first row has", "Default: by its look", headers, LAB_TRAIN_DATA, ALL),
    TEXT("--seed", "Seed", "1", LAB_TRAIN_DATA, ALL),

    TEXT("--inputs", "Input columns", "As many as it reads", LAB_TRAIN_COLUMNS, ALL),
    TEXT("--targets", "Target columns", "Those after them", LAB_TRAIN_COLUMNS, ALL),
    CHOICE("--normalize-groups", "Normalize the inputs by", "Default: as the model", norm_groups, LAB_TRAIN_COLUMNS,
           ALL),
    FILE_OF("--normalize-from", "Fit the normalization on", "The training data", LAB_TRAIN_COLUMNS, ALL),

    TEXT("--window", "Rows in a window", "None: single rows", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--stride", "Rows between windows", "1", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--horizon", "Targets so many rows on", "0", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--series", "Column of the series", "None: one series", LAB_TRAIN_WINDOWS, ALL),
    CHOICE("--window-scale", "Scale each window", "Default: none", scales, LAB_TRAIN_WINDOWS, ALL),
    TEXT("--scale-columns", "Columns scaled together", "All inputs", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--scale-ref", "Reference column (last)", "The last scaled one", LAB_TRAIN_WINDOWS, ALL),
    CHOICE("--scale-targets", "Scale the targets", "Default: none", target_scales, LAB_TRAIN_WINDOWS, ALL),
    TEXT("--scale-only", "Scaled without a shift", "None", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--window-rows", "Column of window ends", "None: every row", LAB_TRAIN_WINDOWS, ALL),
    TEXT("--val-window-rows", "The same, validation", "As in training", LAB_TRAIN_WINDOWS, ALL),

    TEXT("--noise", "Noise: sigma, 0 to 255", "None", LAB_TRAIN_IMAGES, ALL),
    FLAG("--resize", "Resize the images", LAB_TRAIN_IMAGES, ALL),

    TEXT("--sample", "Continue this text", "None", LAB_TRAIN_WHILE, ALL),
    TEXT("--sample-length", "By so many characters", "200", LAB_TRAIN_WHILE, ALL),
    TEXT("--checkpoint-every", "Checkpoint every", "30m", LAB_TRAIN_WHILE, ALL),
    /* (round 6a; on a server with count-options: train.c) */
    TEXT("--health-rows", "Rows that the health check reads", "256", LAB_TRAIN_WHILE, ALL),

    CHOICE("--device", "Device", "Default: auto", devices, LAB_TRAIN_PROGRAM, ALL),
    CHOICE("--gpu-driver", "Driver of the GPU", "Default: the profile's", drivers, LAB_TRAIN_PROGRAM, ALL),
    CHOICE("--cpu-kernels", "Kernels of the CPU", "Default: the profile's", kernels, LAB_TRAIN_PROGRAM, H),
    TEXT("--keep-alive", "Keep the GPU after it", "As the server does: 10m", LAB_TRAIN_PROGRAM, S),
    TEXT("--queue-batch", "Batch of the queue", "None", LAB_TRAIN_PROGRAM, S),
    TEXT("--tag", "Tags, with commas", "None", LAB_TRAIN_PROGRAM, S),
    FLAG("--no-compress", "Send uncompressed", LAB_TRAIN_PROGRAM, S),
    FLAG("--detach", "Only queue it", LAB_TRAIN_PROGRAM, S),
};

/* ------------------------------------------------------------- the table */

#define OWN_COUNT LAB_TRAIN_OWN
_Static_assert(COUNT(own) == OWN_COUNT, "LAB_TRAIN_OWN is how many options there are");

const lab_field *lab_train_field(size_t i) {
    return i < OWN_COUNT ? &own[i] : &lab_options[LAB_OPTION_COUNT - LAB_TRAIN_SETTINGS + i - OWN_COUNT];
}

int lab_train_fits(size_t i, int is_local) { return i >= OWN_COUNT || (own[i].kinds & (is_local ? H : S)); }

const char *lab_train_setting(size_t i) {
    return i < OWN_COUNT ? NULL : lab_option_name(LAB_OPTION_COUNT - LAB_TRAIN_SETTINGS + i - OWN_COUNT);
}

size_t lab_train_find(const char *key) {
    size_t i = 0;
    while (i < LAB_TRAIN_COUNT && strcmp(lab_train_field(i)->key, key)) i++;
    return i;
}

/* ----------------------------------------------------------- the command */

/* "a, b": an option for each (any number, each of any length) */
void lab_add_tags(lab_command *c, const char *text, int part) {
    lab_text one = {0};
    while (*text) {
        size_t n = strcspn(text, ","), length = n;
        const char *next = text + n + (text[n] == ',');
        while (length && *text == ' ') text++, length--;
        while (length && text[length - 1] == ' ') length--;
        one.n = 0;
        lab_text_add(&one, text, length);
        if (one.is_broken) c->is_broken = 1;
        if (length && !one.is_broken) lab_command_add(c, "--tag", part), lab_command_add(c, lab_text_of(&one), part);
        text = next;
    }
    lab_text_free(&one);
}

static void add_option(lab_command *c, size_t i, const lab_option_value *v) {
    const lab_field *f = lab_train_field(i);
    int part = LAB_PART_OPTION + (int)i;
    char *value = lab_option_written(f, v); /* (whole) */
    if (!value) c->is_broken = 1;
    else if (value[0] && !strcmp(f->key, "--tag")) lab_add_tags(c, value, part);
    else if (value[0]) {
        if (f->key[0]) lab_command_add(c, f->key, part);
        if (f->type != LAB_FIELD_FLAG) lab_command_add(c, value, part);
    }
    free(value);
}

void lab_trainform_command(const lab_trainform *f, int is_local, lab_command *c) {
    size_t i;
    for (i = 0; i < f->data.count; i++)
        if (*f->data.args[i]) lab_command_add(c, f->data.args[i], (int)i);
    for (i = 0; i < f->validation.count; i++) {
        if (!*f->validation.args[i]) continue;
        lab_command_add(c, "--val-file", LAB_PART_VALIDATION + (int)i);
        lab_command_add(c, f->validation.args[i], LAB_PART_VALIDATION + (int)i);
    }
    for (i = 0; i < LAB_TRAIN_COUNT; i++)
        if (lab_train_fits(i, is_local)) add_option(c, i, &f->options[i]);
    c->is_broken |= f->data.is_broken || f->validation.is_broken;
}

char *lab_command_line(const char *profile, const char *model, const char *word, const lab_command *c) {
    size_t i, size = 100 + strlen(word) + 5 * strlen(profile) + 5 * strlen(model);
    char *line, *out;
    for (i = 0; i < c->count; i++) size += 5 * strlen(c->args[i]) + 4;
    line = malloc(size);
    if (!line || c->is_broken) {
        free(line);
        return NULL;
    }
    out = line + sprintf(line, "neuromz");
    if (*profile) out = lab_write_word(out + sprintf(out, " --profile"), profile);
    if (*model) out = lab_write_word(out + sprintf(out, " -m"), model);
    out += sprintf(out, " %s", word);
    for (i = 0; i < c->count; i++) out = lab_write_word(out, c->args[i]);
    *out = '\0';
    return line;
}
