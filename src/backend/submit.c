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
    for (i = 0; *lab_text_of(&e->sending) && strstr(lab_text_of(&e->error), "upload") && source_at(o, i, &part);
         i++) /* (of the file sent) */
        if (is_that_file(lab_text_of(&e->sending), source_at(o, i, &part))) return part;
    for (i = 0; i < c->count; i++)
        if (!strncmp(c->args[i], "--", 2) && strstr(lab_text_of(&e->error), c->args[i])) return c->parts[i];
    for (i = 0; source_at(o, i, &part); i++)
        if (strstr(lab_text_of(&e->error), source_at(o, i, &part))) return part;
    for (i = 0; i < sizeof words / sizeof words[0]; i++) {
        at = lab_command_find(c, words[i][1]);
        if (at < c->count && strstr(lab_text_of(&e->error), words[i][0])) return c->parts[at];
    }
    return LAB_PART_NONE;
}

/* ------------------------------------------------------------- what started */

/* the job, or the plan with its jobs: its jobs and batch from the program's step (`--json`'s "jobs", the ids of a plan's
 * stages, and "job", the last one, with its batch), its lines as the program writes them to show */
static void read_started(const lab_training *t, const lab_order *o, const lab_layer_ran *r, lab_started *out) {
    const char *text = lab_text_of(&r->out), *line;
    const json *jobs = json_get(r->step, "jobs"), *job = json_get(r->step, "job");
    snprintf(out->model, sizeof out->model, "%s", o->as ? o->as : lab_or_none(t->model)); /* (one that the server took) */
    out->jobs = 1;
    if (jobs && jobs->kind == '[' && jobs->count > 1) {
        out->jobs = (int)jobs->count;
        snprintf(out->first, sizeof out->first, "%s", json_text(json_at(jobs, 0)));
        snprintf(out->last, sizeof out->last, "%s", json_text(json_at(jobs, jobs->count - 1)));
        snprintf(out->batch, sizeof out->batch, "%s", json_text(json_get(job, "batch")));
    }
    if (out->jobs > 1) { /* the plan's paragraph: its first line, then its own lines (indented), without the indent */
        const char *plan = strstr(text, "Plan: ");
        lab_text all = {0}; /* (whole: each line of the plan) */
        for (line = plan ? plan + 6 : NULL; line && *line;) {
            size_t n = strcspn(line, "\n");
            if (all.n) lab_text_add(&all, "\n", 1);
            lab_text_add(&all, line, n);
            line += n + (line[n] == '\n');
            if (strncmp(line, "  ", 2)) break; /* (what follows is the program's of its jobs) */
            line += strspn(line, " ");
        }
        if (all.n && !all.is_broken) out->plan = all.s;
        else lab_text_free(&all);
        return;
    }
    snprintf(out->first, sizeof out->first, "%s", lab_layer_job(r));
    snprintf(out->last, sizeof out->last, "%s", out->first);
    if (o->as) lab_say(&out->plan, "Model %s: a copy of %s, trained by job %s", o->as, lab_or_none(t->model), out->first);
    else lab_say(&out->plan, "Job %s trains %s", out->first, out->model);
}

/* --------------------------------------------------------------- all of it */

int lab_submit_run(const lab_config *c, const lab_training *t, const lab_layer_calls *calls, lab_started *out,
                   int *part, char **err) {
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
        lab_say(err, "Out of memory");
    } else if (lab_order_read(o, t, NULL, &checked)) {
        lab_say(err, "%s", checked.error);
        *part = checked.part;
        lab_order_free(o);
    } else {
        words[n++] = "train";
        for (i = 0; i < t->command.count; i++) words[n++] = t->command.args[i];
        words[n++] = "--detach";
        failed = lab_layer_run_words(&l, c->project, lab_or_none(t->model), n, words, calls, &r);
        if (failed && lab_layer_job(&r)[0] && !strcmp(lab_layer_text(&r, "state"), "failed"))
            failed = 0; /* the job was made and failed as it prepared: its page tells why, as for one that fails later */
        if (failed) {
            lab_say(err, "%s", lab_text_of(&r.error));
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
