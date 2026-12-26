/* importance.c — which inputs a model needs, as the neuromz program's `show importance` ranks them: how much the loss
 * rises when a group of them is shuffled between the samples. */
#include "look.h"

#include "../format.h"
#include "library.h"
#include "loader.h"
#include "platform.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SHOWN_GROUPS 40
#define SHOWN_TARGETS 8

/* ------------------------------------------------------------ what it says */

/* With an interval, it is above 0, reaches it, or is below it; one repeat has none. */
typedef enum verdict { RAISES, NO_EFFECT, BELOW, UNCHANGED, ONCE_UP, ONCE_DOWN, NO_NUMBER, VERDICTS } verdict;

static const struct {
    const char *label, *reason; /* reason NULL: it is not said again below */
} verdicts[VERDICTS] = {
    [RAISES] = {"", NULL},
    [NO_EFFECT] = {"no measurable effect", "no measurable effect (the interval reaches 0)"},
    [BELOW] = {"below zero", "below zero (shuffling it lowered the loss: the whole interval is under 0)"},
    [UNCHANGED] = {"no effect", "no effect (one repeat: shuffling did not change the loss)"},
    [ONCE_UP] = {"", NULL},
    [ONCE_DOWN] = {"lowered the loss",
                   "lowered the loss in its one repeat (no interval: --repeats 2 or more gives one)"},
    [NO_NUMBER] = {"not a number", "not measured (the loss was not a number)"},
};

static verdict judge(const nmz_importance *imp, int g) {
    const double rise = imp->delta[g], half = imp->ci[g];
    if (isnan(rise)) return NO_NUMBER;
    if (!isnan(half)) return rise - half > 0 ? RAISES : rise + half < 0 ? BELOW : NO_EFFECT;
    if (fabs(rise) <= 1e-12 * (1 + fabs(imp->base_loss))) return UNCHANGED;
    return rise > 0 ? ONCE_UP : ONCE_DOWN;
}

typedef struct place {
    int group;
    double rise;
} place;

static int compare_places(const void *a, const void *b) {
    const double x = ((const place *)a)->rise, y = ((const place *)b)->rise;
    return (x < y) - (x > y);
}

static void say_group(lab_text *t, const nmz_importance *imp, int g, int rank) {
    const double rise = imp->delta[g], half = imp->ci[g];
    const char *label = verdicts[judge(imp, g)].label;
    char interval[64], weight[24] = "-";
    if (isnan(half)) snprintf(interval, sizeof interval, "%.4g", rise);
    else snprintf(interval, sizeof interval, "%.4g [%.4g, %.4g]", rise, rise - half, rise + half);
    if (!isnan(imp->weight[g])) snprintf(weight, sizeof weight, "%.4g", imp->weight[g]);
    lab_text_say(t, "  %4d  %-24.24s %6d  %-26s %-12s%s%s\n", rank, imp->names[g], imp->size[g], interval, weight,
                 *label ? "  " : "", label);
}

/* each target's own part of the loss */
static void say_targets(lab_text *t, const nmz_importance *imp, const place *places) {
    const int n = imp->n_targets, shown = n < SHOWN_TARGETS ? n : SHOWN_TARGETS;
    int i, k;
    lab_text_say(t, "  loss increase per target (each target's own term of the loss; a row adds up to the group's "
                    "increase)%s:\n  %-24s", n > shown ? ", the first 8 (--json has them all)" : "", "group");
    for (i = 0; i < shown; i++) lab_text_say(t, " %11s%d", "target", i);
    lab_text_say(t, "\n  %-24s", "(nothing permuted)");
    for (i = 0; i < shown; i++) lab_text_say(t, " %12.4g", imp->target_base[i]);
    lab_text_say(t, "\n");
    for (k = 0; k < imp->n_groups && k < SHOWN_GROUPS; k++) {
        const size_t at = (size_t)places[k].group * (size_t)n;
        lab_text_say(t, "  %-24.24s", imp->names[places[k].group]);
        for (i = 0; i < shown; i++) lab_text_say(t, " %12.4g", imp->target_delta[at + (size_t)i]);
        lab_text_say(t, "\n");
        if (!imp->target_ci || isnan(imp->target_ci[at])) continue;
        lab_text_say(t, "  %-24s", "  +/- (95%)");
        for (i = 0; i < shown; i++) lab_text_say(t, " %12.2g", imp->target_ci[at + (size_t)i]);
        lab_text_say(t, "\n");
    }
}

/* the groups of each verdict that has a reason */
static void say_verdicts(lab_text *t, const nmz_importance *imp, const place *places) {
    int v, i, count;
    for (v = 0; v < VERDICTS; v++) {
        if (!verdicts[v].reason) continue;
        for (count = i = 0; i < imp->n_groups; i++) count += (int)judge(imp, i) == v;
        if (!count) continue;
        lab_text_say(t, "  %s in %d group(s):", verdicts[v].reason, count);
        for (count = i = 0; i < imp->n_groups; i++)
            if ((int)judge(imp, places[i].group) == v)
                lab_text_say(t, "%s %s", count++ ? "," : "", imp->names[places[i].group]);
        lab_text_say(t, "\n");
    }
}

static int say_ranking(lab_look *k, const nmz_importance *imp) {
    const int n = imp->n_groups;
    lab_text *t = &k->x->text;
    place *places = calloc((size_t)n + 1, sizeof *places);
    int i;
    if (!places) return lab_look_no_memory(k);
    for (i = 0; i < n; i++) {
        places[i].group = i;
        places[i].rise = isnan(imp->delta[i]) ? -HUGE_VAL : imp->delta[i];
    }
    qsort(places, (size_t)n, sizeof *places, compare_places);
    lab_text_say(t, "Input importance on %s: %d samples, %d group(s), %d permutation(s) each; loss with nothing "
                    "permuted %.6g\n", k->x->ask.o.data.all[0], imp->samples, n, imp->repeats, imp->base_loss);
    lab_text_say(t, "  %4s  %-24s %6s  %-26s %-12s\n", "rank", "group", "inputs", "loss increase (95% interval)",
                 "weight RMS");
    for (i = 0; i < n; i++) {
        if (i < SHOWN_GROUPS || i == n - 1) say_group(t, imp, places[i].group, i + 1);
        else if (i == SHOWN_GROUPS) lab_text_say(t, "  ... (%d more; --json has them all)\n", n - SHOWN_GROUPS - 1);
    }
    if (imp->seeds) {
        lab_text_say(t, "  seeds of the repeats (one row order each, the same for every group):");
        for (i = 0; i < imp->repeats; i++) lab_text_say(t, " %llu", (unsigned long long)imp->seeds[i]);
        lab_text_say(t, "\n");
    }
    if (imp->target_delta && imp->target_base && imp->n_targets > 1) say_targets(t, imp, places);
    say_verdicts(t, imp, places);
    if (!isnan(imp->scale_ratio) && imp->scale_ratio > 10)
        lab_text_say(t, "  warning: the inputs' scales differ %.0f times: rank by the loss increase, not the weights\n",
                     imp->scale_ratio);
    if (k->eo.legend)
        lab_text_say(t, "  (loss increase: the loss when the group's columns are shuffled between the samples, minus "
                        "the loss with nothing shuffled; the weights are the first layer's, root mean square over the "
                        "group's inputs)\n");
    free(places);
    return 0;
}

/* ------------------------------------------------------------ the groups */

/* The spec, to free; of @FILE its lines, one group in each. NULL: the run's error says why not. */
static char *read_groups(lab_look *k) {
    const char *spec = k->x->ask.groups;
    const int part = lab_run_part(k->x, "--groups");
    char path[1200], *text, *line, *more = NULL;
    lab_text all = {0};
    if (spec[0] != '@') return SDL_strdup(spec);
    lab_platform_resolve(spec + 1, "", path, sizeof path);
    text = SDL_LoadFile(path, NULL);
    if (!text) {
        lab_run_fail(k->x, part, "%s cannot be read: %s", spec + 1, SDL_GetError());
        return NULL;
    }
    for (line = SDL_strtok_r(text, "\n", &more); line; line = SDL_strtok_r(NULL, "\n", &more)) {
        size_t n;
        line += strspn(line, " \t");
        n = strlen(line);
        while (n && strchr(" \t\r", line[n - 1])) n--;
        if (n && *line != '#') lab_text_say(&all, "%s%.*s", all.n ? ";" : "", (int)n, line);
    }
    SDL_free(text);
    if (!all.n) lab_run_fail(k->x, part, "%s has no groups: one in each line, NAME=COLUMNS", spec + 1);
    text = all.n ? SDL_strdup(all.s) : NULL;
    lab_text_free(&all);
    return text;
}

/* ------------------------------------------------------- on this computer */

/* after each pass over the data */
static int on_pass(int done, int total, void *user) {
    lab_look *k = user;
    char phase[120], left[40];
    double each = (double)(SDL_GetTicks() - k->since) / 1000 / (done > 0 ? done : 1);
    lab_format_duration(each * (total - done), left, sizeof left);
    snprintf(phase, sizeof phase, "computing, pass %d of %d, time left %s", done, total, left);
    lab_library_yield();
    return lab_run_tell(k->x, phase);
}

static int rank_here(lab_look *k, const char *groups, nmz_importance **imp) {
    lab_run *x = k->x;
    const lab_ask *a = &x->ask;
    nmz_importance_opts o = nmz_importance_defaults();
    nmz_importance_set *set = NULL;
    nmz_dataset *d = NULL;
    lab_loading how = {0};
    int failed;
    how.validates = how.wants_names = 1;
    lab_run_tell(x, "reading the data");
    *x->part = a->data_part;
    if (lab_load(k->net, &a->o, x->t, a->o.data.all[0], &how, &d, x->err, x->errn)) return -1;
    *x->part = LAB_PART_NONE;
    o.seed = a->o.has_seed ? a->o.seed : o.seed;
    o.repeats = a->repeats ? a->repeats : o.repeats;
    o.limit = a->o.limit;
    o.sample = a->drawn;
    o.on_pass = on_pass;
    o.user = k;
    k->since = SDL_GetTicks();
    failed = nmz_importance_set_parse(d, groups, &set) != NMZ_OK
                 ? lab_look_failed(k, groups ? lab_run_part(x, "--groups") : LAB_PART_NONE)
                 : 0;
    if (!failed && nmz_net_importance_set(k->net, d, set, &o, imp) != NMZ_OK)
        failed = x->stopped ? 0 : lab_look_failed(k, LAB_PART_NONE); /* (stopped: no group was finished) */
    if (!failed && *imp && (*imp)->stopped)
        lab_text_say(&x->text, "Stopped after %d of %d group(s), each with all its repeats: the ranking of those\n",
                     (*imp)->n_groups, set->n_groups);
    nmz_importance_set_free(set);
    nmz_dataset_free(d);
    return failed;
}

int lab_look_importance(lab_look *k) {
    char *groups = k->x->ask.groups ? read_groups(k) : NULL;
    nmz_importance *here = NULL, there;
    int is_there = 0, failed;
    if (k->x->ask.groups && !groups) return -1;
    if (k->far) {
        memset(&there, 0, sizeof there);
        failed = lab_far_importance(k, groups, &there, &is_there) || (is_there && say_ranking(k, &there)) ? -1 : 0;
        lab_importance_clear(&there);
    } else {
        failed = rank_here(k, groups, &here) || (here && say_ranking(k, here)) ? -1 : 0;
        nmz_importance_free(here);
    }
    SDL_free(groups);
    return failed;
}
