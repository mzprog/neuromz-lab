/* submit.c — a training that a server does: the neuromz program's `train ... --detach`, run by its command layer,
 * which sends the files that the server lacks and asks for the job (or the plan of jobs). */
#include "submit.h"

#include "layer.h"
#include "order.h"

#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the i-th of all that the training reads; NULL: that were all */
static const char *source_at(const lab_order *o, size_t i, int *part) {
    if (i < o->data.count) {
        *part = o->data.parts[i];
        return o->data.all[i];
    }
    i -= o->data.count;
    if (i < o->validation.count) {
        *part = o->validation.parts[i];
        return o->validation.all[i];
    }
    *part = o->normalize_part;
    return i == o->validation.count ? o->normalize_from : NULL;
}

/* the file sent is the source: the same path, or that path ends with the source's (a folder's file, a pattern's) */
static int is_that_file(const char *sent, const char *source) {
    size_t n = strlen(sent), k = strlen(source);
    if (!strcmp(sent, source)) return 1;
    return k && k < n && !strcmp(sent + n - k, source) && (sent[n - k - 1] == '/' || sent[n - k - 1] == '\\');
}

/* the part of the form that a refusal is about, as far as its words tell */
static int find_part(const lab_training *t, const lab_order *o, const lab_layer_ran *e) {
    static const char *const words[][2] = {
        {"max_epochs", "--epochs"},   {"epochs", "--epochs"},          {"label", "--label"},
        {"version", "--label"},       {"keep_alive", "--keep-alive"},  {"tag", "--tag"},
        {"batch ", "--queue-batch"},  {"cuda", "--device"},            {"device", "--device"},
        {"noise", "--noise"},         {"window", "--window"},          {"inputs", "--inputs"},
        {"targets", "--targets"},     {"normalization", "--normalize-from"}, {"gpu_driver", "--gpu-driver"},
        {"sample", "--sample"},       {"curriculum", "--shuffle-files-from"},
    };
    const lab_command *c = &t->command;
    size_t i, at = lab_command_find(c, "--as");
    int part;
    if (!e->reached || e->code <= 0) return LAB_PART_NONE;
    if (e->code == NMZP_E_CONFLICT && at < c->count) return c->parts[at];
    for (i = 0; e->sending[0] && strstr(e->error, "upload") && source_at(o, i, &part); i++) /* (of the file sent) */
        if (is_that_file(e->sending, source_at(o, i, &part))) return part;
    for (i = 0; i < c->count; i++)
        if (!strncmp(c->args[i], "--", 2) && strstr(e->error, c->args[i])) return c->parts[i];
    for (i = 0; source_at(o, i, &part); i++)
        if (strstr(e->error, source_at(o, i, &part))) return part;
    for (i = 0; i < sizeof words / sizeof words[0]; i++) {
        at = lab_command_find(c, words[i][1]);
        if (at < c->count && strstr(e->error, words[i][0])) return c->parts[at];
    }
    return LAB_PART_NONE;
}

/* ------------------------------------------------------------- what started */

/* the job, or the plan with its jobs: its lines as the program writes them, and their jobs and batch read there */
static void read_started(const lab_training *t, const lab_order *o, const lab_layer_ran *r, lab_started *out) {
    const char *text = lab_text_of(&r->out), *line;
    snprintf(out->model, sizeof out->model, "%s", o->as ? o->as : t->model);
    out->jobs = 1;
    for (line = text; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        char first[32], last[32], batch[32] = "";
        int n;
        if (!strncmp(line, "Plan: ", 6) && sscanf(line + 6, "%d", &n) == 1) out->jobs = n;
        if (sscanf(line, " jobs %31s ... %31[^,\n], batch %31[^ \n]", first, last, batch) >= 2) {
            snprintf(out->first, sizeof out->first, "%s", first);
            snprintf(out->last, sizeof out->last, "%s", last);
            snprintf(out->batch, sizeof out->batch, "%s", batch);
        }
    }
    if (out->jobs > 1) { /* the plan's paragraph: its first line, then its own lines (indented), without the indent */
        const char *plan = strstr(text, "Plan: ");
        size_t used = 0;
        for (line = plan ? plan + 6 : NULL; line && *line && used < sizeof out->plan - 1;) {
            size_t n = strcspn(line, "\n");
            used += (size_t)snprintf(out->plan + used, sizeof out->plan - used, "%s%.*s", used ? "\n" : "", (int)n, line);
            line += n + (line[n] == '\n');
            if (strncmp(line, "  ", 2)) break; /* (what follows is the program's of its jobs) */
            line += strspn(line, " ");
        }
        return;
    }
    snprintf(out->first, sizeof out->first, "%s", lab_layer_text(r, "job"));
    snprintf(out->last, sizeof out->last, "%s", out->first);
    if (o->as)
        snprintf(out->plan, sizeof out->plan, "Model %s: a copy of %s, trained by job %s", o->as, t->model, out->first);
    else snprintf(out->plan, sizeof out->plan, "Job %s trains %s", out->first, out->model);
}

/* --------------------------------------------------------------- all of it */

int lab_submit_run(const lab_config *c, const lab_training *t, const lab_layer_calls *calls, lab_started *out,
                   int *part, char *err, size_t errn) {
    lab_login l = {c->profile, c->password, NULL};
    lab_order *o = malloc(sizeof *o);
    const char **words = calloc(t->command.count + 2, sizeof *words);
    lab_startable checked;
    lab_layer_ran r;
    size_t i;
    int n = 0, failed = -1;
    memset(out, 0, sizeof *out);
    *part = LAB_PART_NONE;
    if (!o || !words) {
        snprintf(err, errn, "Out of memory");
    } else if (lab_order_read(o, t, NULL, &checked)) {
        snprintf(err, errn, "%s", checked.error);
        *part = checked.part;
        lab_order_free(o);
    } else {
        words[n++] = "train";
        for (i = 0; i < t->command.count; i++) words[n++] = t->command.args[i];
        words[n++] = "--detach";
        failed = lab_layer_run_words(&l, c->project, t->model, n, words, calls, &r);
        if (failed && lab_layer_text(&r, "job")[0] && !strcmp(lab_layer_text(&r, "state"), "failed"))
            failed = 0; /* the job was made and failed as it prepared: its page tells why, as for one that fails later */
        if (failed) {
            snprintf(err, errn, "%s", r.error);
            *part = find_part(t, o, &r);
        } else {
            read_started(t, o, &r, out);
        }
        lab_layer_ran_free(&r);
        lab_order_free(o);
    }
    free(words);
    free(o);
    return failed ? -1 : 0;
}
