/* presets.c — the presets of the neuromz program (`new --preset NAME`), kept by the command layer as its `preset`
 * command keeps them: in the folder `presets` beside client.conf, the shipped ones written there and brought up to date
 * as the program does it. */
#include "presets.h"

#include "layer.h"

#include <neuromz_client.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* a context of the layer for one step (it reads client.conf's place as the program does), and why it failed */
static lab_reader *open_layer(char *err, size_t errn) {
    lab_reader *r = lab_reader_open(NULL);
    if (!r && err) snprintf(err, errn, "Out of memory");
    return r;
}

static int ended(lab_reader *r, int rc, char *err, size_t errn) {
    nmzc_failure f;
    if (rc && err) {
        nmzc_failure_get(lab_reader_ctx(r), &f);
        snprintf(err, errn, "%s", f.message[0] ? f.message : "Out of memory");
    }
    lab_reader_close(r);
    return rc ? -1 : 0;
}

int lab_presets_prepare(char *err, size_t errn) {
    lab_reader *r = open_layer(err, errn);
    nmzc_preset *all = NULL;
    size_t count = 0;
    int rc;
    if (!r) return -1;
    rc = nmzc_preset_list(lab_reader_ctx(r), &all, &count); /* (it writes them first) */
    free(all);
    return ended(r, rc, err, errn);
}

int lab_presets_restore(const char *name, int *count, char *err, size_t errn) {
    lab_reader *r = open_layer(err, errn);
    *count = 0;
    if (!r) return -1;
    return ended(r, nmzc_preset_restore(lab_reader_ctx(r), name, count), err, errn);
}

size_t lab_presets_list(lab_preset **out) {
    lab_reader *r = open_layer(NULL, 0);
    nmzc_preset *all = NULL;
    size_t count = 0, i;
    *out = NULL;
    if (!r) return 0;
    if (nmzc_preset_list(lab_reader_ctx(r), &all, &count)) count = 0;
    lab_reader_close(r);
    *out = calloc(count + 1, sizeof **out);
    for (i = 0; *out && i < count; i++) {
        lab_preset *p = &(*out)[i];
        snprintf(p->name, sizeof p->name, "%.*s", (int)sizeof p->name - 1, all[i].name);
        snprintf(p->summary, sizeof p->summary, "%.*s", (int)sizeof p->summary - 1, all[i].summary);
        p->is_edited = all[i].newer_shipped;
    }
    free(all);
    return *out ? count : 0;
}

int lab_presets_read(const char *name, lab_command *c) {
    lab_reader *r = open_layer(NULL, 0);
    char **args = NULL;
    int count = 0, i, rc;
    if (!r) return -1;
    rc = nmzc_preset_args(lab_reader_ctx(r), name, &args, &count, NULL, 0);
    lab_reader_close(r);
    for (i = 0; !rc && i < count; i++) lab_command_add(c, args[i], LAB_PART_NONE);
    nmzc_preset_args_free(args, count);
    return rc ? -1 : 0;
}

int lab_presets_save(const char *name, const lab_command *c, char *err, size_t errn) {
    lab_reader *r;
    size_t i;
    for (i = 0; i < c->count; i++) {
        if (*c->args[i] && *c->args[i] != '#' && !strpbrk(c->args[i], "\r\n")) continue;
        snprintf(err, errn, "A preset cannot keep \"%.100s\": it has a line for each part of the command, and one that "
                            "is empty or begins with # says nothing", c->args[i]);
        return -1;
    }
    if (c->is_broken) {
        snprintf(err, errn, "Out of memory");
        return -1;
    }
    if ((r = open_layer(err, errn)) == NULL) return -1;
    return ended(r, nmzc_preset_save(lab_reader_ctx(r), name, (int)c->count, (const char *const *)c->args), err, errn);
}

int lab_presets_delete(const char *name, char *err, size_t errn) {
    lab_reader *r = open_layer(err, errn);
    if (!r) return -1;
    return ended(r, nmzc_preset_delete(lab_reader_ctx(r), name), err, errn);
}

const char *lab_presets_shipped(size_t i) { return nmzc_shipped_preset(i); }
