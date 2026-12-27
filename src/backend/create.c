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
    static const char *const options[] = {"--vocab", "--tokenizer"};
    char path[1100];
    size_t i, at;
    for (i = 0; i < sizeof options / sizeof options[0]; i++) {
        at = lab_command_find(c, options[i]) + 1;
        if (at >= c->count || !strcmp(c->args[at], "ascii")) continue;
        lab_platform_resolve(c->args[at], folder, path, sizeof path);
        lab_command_replace(c, at, path);
    }
}

/* the part of the wish that a failure is about: its name, or the file of its vocabulary */
static int part_of(const lab_wish *w, const lab_layer_ran *r) {
    size_t vocab = lab_command_find(&w->command, "--vocab") + 1;
    if (r->reached && r->code == NMZP_E_CONFLICT) return LAB_PART_NAME;
    if (vocab < w->command.count && strstr(r->error, w->command.args[vocab])) return w->command.parts[vocab];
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
                   char name[130], int *part, lab_text *explained, char *err, size_t errn) {
    lab_login l = {c->profile, c->password, NULL};
    lab_command x = {0};
    lab_layer_ran r;
    char path[1200];
    int failed;
    *part = LAB_PART_NONE;
    snprintf(name, 130, "%s", w->name);
    lab_command_copy(&x, &w->command, NULL, NULL);
    if (w->is_local) {
        snprintf(path, sizeof path, "%s/%s.nmz", w->folder, w->name);
        if (!w->overwrite && SDL_GetPathInfo(path, NULL)) { /* (`-o FILE` would take its place) */
            lab_command_free(&x);
            *part = LAB_PART_NAME;
            snprintf(err, errn, "%s.nmz is there already", w->name);
            return -1;
        }
        resolve_paths(&x, w->folder);
        lab_command_add(&x, "--explain", LAB_PART_NONE);
        failed = x.is_broken ? -1 : 0;
        if (!failed) {
            const char **argv = malloc((x.count + 1) * sizeof *argv);
            size_t i;
            if (!argv) failed = -1;
            for (i = 0; argv && i < x.count; i++) argv[i + 1] = x.args[i];
            if (argv) argv[0] = "new";
            if (argv) failed = lab_layer_run_saving(&l, "", "", path, (int)x.count + 1, argv, calls, &r);
            if (!argv) memset(&r, 0, sizeof r), snprintf(r.error, sizeof r.error, "Out of memory");
            free(argv);
        } else {
            memset(&r, 0, sizeof r);
            snprintf(r.error, sizeof r.error, "Out of memory");
        }
    } else {
        if (w->name[0]) lab_command_add(&x, "--name", LAB_PART_NONE), lab_command_add(&x, w->name, LAB_PART_NAME);
        if (w->overwrite) lab_command_add(&x, "--overwrite", LAB_PART_NONE);
        lab_command_add(&x, "--explain", LAB_PART_NONE);
        failed = lab_layer_run(&l, project, "", "new", &x, calls, &r);
        if (!failed && !name[0]) snprintf(name, 130, "%s", lab_layer_text(&r, "name"));
    }
    lab_command_free(&x);
    if (failed) {
        *part = part_of(w, &r);
        snprintf(err, errn, "%s", r.error);
    } else {
        take_explained(&r, explained);
    }
    lab_layer_ran_free(&r);
    return failed ? -1 : 0;
}
