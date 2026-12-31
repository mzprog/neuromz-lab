/* create.c — a new model, made by the neuromz program's `new` through its command layer: on this computer its file,
 * on a server the server's model (the layer sends the text of its vocabulary first, when the server has not got it). */
#include "create.h"

#include "platform.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Make the paths of the files that the command reads whole ones: they start in the model's folder. */
static void resolve_paths(lab_command *c, const char *folder) {
    static const char *const options[] = {"--vocab", "--tokenizer", "--required"}; /* (round 6a: --required) */
    char *path;
    size_t i, at;
    for (i = 0; i < sizeof options / sizeof options[0]; i++) {
        at = lab_command_find(c, options[i]) + 1;
        if (at >= c->count || !strcmp(c->args[at], "ascii")) continue;
        path = lab_platform_resolve(c->args[at], folder);
        if (path) lab_command_replace(c, at, path);
        else c->is_broken = 1;
        free(path);
    }
}

/* the part of the wish that a failure is about: its name, or the file of its vocabulary */
static int part_of(const lab_wish *w, const lab_layer_ran *r) {
    size_t vocab = lab_command_find(&w->command, "--vocab") + 1, required = lab_command_find(&w->command, "--required") + 1;
    if (r->reached && r->code == NMZP_E_CONFLICT) return LAB_PART_NAME;
    if (vocab < w->command.count && strstr(lab_text_of(&r->error), w->command.args[vocab])) return w->command.parts[vocab];
    if (required < w->command.count && strstr(lab_text_of(&r->error), w->command.args[required]))
        return w->command.parts[required]; /* (round 6a) */
    return LAB_PART_NONE;
}

/* the lines of `--explain`, up to "Created a network with N parameters.": not where it was saved, nor the device,
 * which is about the program's own work (the library's reasons, as the model has them) */
static void take_explained(const lab_layer_ran *r, lab_text *explained) {
    const char *at = lab_text_of(&r->out), *end;
    while (*at && (end = strchr(at, '\n')) != NULL && strncmp(at, "Saved to ", 9) && strncmp(at, "Model ", 6) &&
           *at != '(') {
        if (strncmp(at, "  device ", 9)) lab_text_add(explained, at, (size_t)(end + 1 - at));
        at = end + 1;
    }
}

int lab_create_run(const lab_config *c, const char *project, const lab_wish *w, const lab_layer_calls *calls,
                   char name[LAB_NAME_SIZE], int *part, lab_text *explained, char **err) {
    lab_login l = {c->profile, c->password, NULL};
    lab_command x = {0};
    lab_layer_ran r;
    char *path = NULL; /* (whole) */
    int failed;
    *part = LAB_PART_NONE;
    snprintf(name, LAB_NAME_SIZE, "%s", lab_or_none(w->name));
    lab_command_copy(&x, &w->command, NULL, NULL);
    if (w->is_local) {
        if (lab_say(&path, "%s/%s.nmz", lab_or_none(w->folder), lab_or_none(w->name))) x.is_broken = 1;
        if (path && !w->overwrite && SDL_GetPathInfo(path, NULL)) { /* (`-o FILE` would take its place) */
            free(path);
            lab_command_free(&x);
            *part = LAB_PART_NAME;
            lab_say(err, "%s.nmz is there already", w->name);
            return -1;
        }
        resolve_paths(&x, lab_or_none(w->folder));
        lab_command_add(&x, "--explain", LAB_PART_NONE);
        failed = x.is_broken ? -1 : 0;
        if (!failed) {
            const char **argv = malloc((x.count + 1) * sizeof *argv);
            size_t i;
            if (!argv) failed = -1;
            for (i = 0; argv && i < x.count; i++) argv[i + 1] = x.args[i];
            if (argv) argv[0] = "new";
            if (argv) failed = lab_layer_run_saving(&l, "", "", path, (int)x.count + 1, argv, calls, &r);
            if (!argv) memset(&r, 0, sizeof r), lab_text_say(&r.error, "Out of memory");
            free(argv);
        } else {
            memset(&r, 0, sizeof r);
            lab_text_say(&r.error, "Out of memory");
        }
    } else {
        if (w->name && w->name[0])
            lab_command_add(&x, "--name", LAB_PART_NONE), lab_command_add(&x, w->name, LAB_PART_NAME);
        if (w->overwrite) lab_command_add(&x, "--overwrite", LAB_PART_NONE);
        lab_command_add(&x, "--explain", LAB_PART_NONE);
        failed = lab_layer_run(&l, project, "", "new", &x, calls, &r);
        if (!failed && !name[0]) snprintf(name, LAB_NAME_SIZE, "%s", lab_layer_text(&r, "name"));
    }
    free(path);
    lab_command_free(&x);
    if (failed) {
        *part = part_of(w, &r);
        lab_say(err, "%s", lab_text_of(&r.error));
    } else {
        take_explained(&r, explained);
    }
    lab_layer_ran_free(&r);
    return failed ? -1 : 0;
}
