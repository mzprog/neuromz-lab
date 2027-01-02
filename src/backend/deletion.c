/* deletion.c — what a delete lists and deletes, in Lab's words, from the step of the neuromz program's command (its
 * --json object, neuromz-cli's docs/JSON.md): each item with its listed size and the space it really frees, what it
 * takes along, what stays and why (the server's words, as written), the jobs that block it, and the notes. */
#include "deletion.h"

#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the jobs of a warning that a warning names at most: of a plan of 100 stages, the first and the last */
#define NAMED_JOBS 3

void lab_deletion_bytes(long long bytes, char *out, size_t n) {
    long long a = bytes < 0 ? -bytes : bytes;
    const char *sign = bytes < 0 ? "-" : "";
    double b = (double)a;
    if (a < 1024) snprintf(out, n, "%s%lld B", sign, a);
    else if (a < 1048576) snprintf(out, n, "%s%.1f KiB", sign, b / 1024);
    else if (a < 1073741824) snprintf(out, n, "%s%.1f MiB", sign, b / 1048576);
    else snprintf(out, n, "%s%.2f GiB", sign, b / 1073741824);
}

static long long number_of(const json *j, const char *key, long long none) {
    const json *x = json_get(j, key);
    return x && x->kind == '0' ? strtoll(x->text, NULL, 10) : none;
}

static size_t count_of(const json *j) { return j && j->kind == '[' ? j->count : 0; }

/* "a, b, c": the texts of an array */
static void join(lab_text *t, const json *list) {
    size_t i;
    for (i = 0; i < count_of(list); i++) lab_text_say(t, "%s%s", i ? ", " : "", json_text(json_at(list, i)));
}

/* "job j5", "jobs j5, j6", "100 jobs (j69 … j168)" */
static void say_jobs(lab_text *t, const json *jobs) {
    size_t n = count_of(jobs);
    if (n <= NAMED_JOBS) {
        lab_text_say(t, "job%s ", n == 1 ? "" : "s");
        join(t, jobs);
        return;
    }
    lab_text_say(t, "%zu jobs (%s … %s)", n, json_text(json_at(jobs, 0)), json_text(json_at(jobs, n - 1)));
}

/* ", of batch b2", ", of batches b2, b3" */
static void say_batches(lab_text *t, const json *batches) {
    if (!count_of(batches)) return;
    lab_text_say(t, ", of batch%s ", count_of(batches) == 1 ? "" : "es");
    join(t, batches);
}

/* each file that stays: "m (m@stage4), 1.5 KiB, stays: it is a copy of its newest version now (that version stays)" */
static void say_kept(lab_text *t, const json *kept, const char *before) {
    size_t i;
    char bytes[32];
    for (i = 0; i < count_of(kept); i++) {
        const json *k = json_at(kept, i);
        lab_deletion_bytes(number_of(k, "bytes", 0), bytes, sizeof bytes);
        lab_text_say(t, "%s%s, %s, stays: %s\n", before, json_text(json_get(k, "what")), bytes, json_text(json_get(k, "why")));
    }
}

/* one item: "m@stage1 · 933 B · frees 2.5 KiB", with what it takes along and what stays of it */
static void say_item(lab_text *t, const json *item, int freed_known, int is_collection) {
    const json *deleted = json_get(item, "deleted"), *kept = json_get(item, "kept"), *parts = json_get(item, "parts");
    const json *models = json_get(item, "models");
    const char *kind = json_text(json_get(item, "kind")), *from = json_text(json_get(item, "restored_from"));
    long long freed = number_of(item, "freed", 0);
    char size[32], frees[32];
    int is_why = freed_known && freed == 0 && count_of(kept) == 1; /* "frees 0 B: the other versions use the same files" */
    lab_deletion_bytes(number_of(item, "size", 0), size, sizeof size);
    lab_deletion_bytes(freed, frees, sizeof frees);
    lab_text_say(t, "%s · %s", json_text(json_get(item, "name")), size);
    if (is_why) lab_text_say(t, " · frees 0 B: %s", json_text(json_get(json_at(kept, 0), "why")));
    else if (freed_known) lab_text_say(t, " · frees %s", frees);
    if (!strcmp(kind, "latest") && from[0] && !is_why) /* (the server's why says it then) */
        lab_text_say(t, " · the current state only: it goes on from %s, which stays", from);
    else if (!strcmp(kind, "model") && count_of(deleted) > 1)
        lab_text_say(t, " · with its %zu saved version%s", count_of(deleted) - 1, count_of(deleted) == 2 ? "" : "s");
    if (count_of(parts)) {
        lab_text_say(t, " · with its part%s ", count_of(parts) == 1 ? "" : "s");
        join(t, parts);
    }
    if (count_of(models)) {
        lab_text_say(t, " · it trained ");
        join(t, models);
    }
    if (is_collection && number_of(item, "items", -1) >= 0) { /* (round 6d) "· 1200 items" */
        long long n = number_of(item, "items", 0);
        lab_text_say(t, " · %lld item%s", n, n == 1 ? "" : "s");
    }
    lab_text_say(t, "\n");
    if (!is_why) say_kept(t, kept, "  ");
}

/* the names of the step's "deleted": of models the names (a model's versions too), of datasets the names, or objects
 * with a name */
static void say_deleted(lab_text *t, const json *deleted) {
    size_t i;
    for (i = 0; i < count_of(deleted); i++) {
        const json *x = json_at(deleted, i);
        lab_text_say(t, "%s\n", x->kind == '{' ? json_text(json_get(x, "name")) : json_text(x));
    }
}

/* a text, held: "" when there is none, or no memory */
static const char *held(lab_text *t, int drop_end) {
    const char *h;
    if (t->is_broken) t->n = 0;
    if (drop_end && t->n && t->s[t->n - 1] == '\n') t->s[--t->n] = '\0';
    h = lab_hold(lab_text_of(t));
    lab_text_free(t);
    return h;
}

void lab_deletion_read(const json *step, lab_change_kind kind, int is_dry, lab_deletion *out) {
    const json *items = json_get(step, "items"), *done = json_get(step, "done"), *figures;
    const json *unlinked = json_get(step, "unlinked"), *models = json_get(step, "models");
    const json *blocked = json_get(step, "blocked"), *waiting = json_get(step, "waiting_or_running");
    const json *known = json_get(done ? done : step, "freed_known");
    const json *restored = json_get(step, "restored");
    lab_text lines = {0}, warnings = {0}, note = {0}, deleted = {0}, from = {0};
    size_t i;
    memset(out, 0, sizeof *out);
    out->lines = out->warnings = out->note = out->deleted = out->restored = "";
    for (i = 0; i < count_of(restored); i++) /* (round 6a) the version that a model goes on from, as the server says */
        lab_text_say(&from, "%s %s\n", json_text(json_get(json_at(restored, i), "model")),
                     json_text(json_get(json_at(restored, i), "from")));
    out->restored = held(&from, 0);
    if (!items || items->kind != '[') return;
    out->is_known = 1;
    out->is_dry = is_dry;
    figures = done ? done : step; /* (after the delete itself: what it really removed and freed) */
    out->listed = number_of(figures, "listed", 0);
    out->freed_known = known && known->kind == 't';
    out->freed = out->freed_known ? number_of(figures, "freed", 0) : out->listed;
    out->count = count_of(items) + count_of(unlinked);
    for (i = 0; i < count_of(items); i++) {
        const json *item = json_at(items, i);
        say_item(&lines, item, out->freed_known, kind == LAB_CHANGE_DELETE_COLLECTION);
        if (json_text(json_get(item, "blocked_by"))[0]) { /* (a model that a job uses) */
            out->blocked++;
            lab_text_say(&warnings, "%s is used by job %s: the server refuses to delete it until that has ended, or is "
                                    "cancelled\n", json_text(json_get(item, "name")), json_text(json_get(item, "blocked_by")));
        }
    }
    for (i = 0; i < count_of(unlinked); i++) { /* a dataset that another model used, too */
        const json *u = json_at(unlinked, i);
        lab_text_say(&lines, "%s stays for ", json_text(json_get(u, "name")));
        join(&lines, json_get(u, "kept_for"));
        lab_text_say(&lines, ": only its link to ");
        join(&lines, json_get(u, "models"));
        lab_text_say(&lines, " goes\n");
    }
    say_kept(&lines, json_get(step, "kept"), "");
    for (i = 0; i < count_of(blocked); i++) { /* the jobs that read a dataset, and wait, run or are paused */
        const json *b = json_at(blocked, i), *jobs = json_get(b, "jobs");
        out->blocked++;
        lab_text_say(&warnings, "%s is used by ", json_text(json_get(b, "name")));
        say_jobs(&warnings, jobs);
        say_batches(&warnings, json_get(b, "batches"));
        lab_text_say(&warnings, ": the server refuses to delete it until %s ended, or %s cancelled\n",
                     count_of(jobs) == 1 ? "that has" : "they have", count_of(jobs) == 1 ? "is" : "are");
    }
    if (count_of(json_get(waiting, "jobs"))) { /* a truncate: any of the project's jobs that waits or runs stops it */
        const json *jobs = json_get(waiting, "jobs");
        out->blocked++;
        lab_text_say(&warnings, "The project has %s that wait%s, run%s or %s paused: ", count_of(jobs) == 1 ? "a job" : "jobs",
                     count_of(jobs) == 1 ? "s" : "", count_of(jobs) == 1 ? "s" : "", count_of(jobs) == 1 ? "is" : "are");
        say_jobs(&warnings, jobs);
        say_batches(&warnings, json_get(waiting, "batches"));
        lab_text_say(&warnings, ". The server deletes all datasets only when none does: cancel them first, or wait for "
                                "them to end\n");
    }
    if (json_text(json_get(step, "note"))[0]) lab_text_say(&note, "%s\n", json_text(json_get(step, "note")));
    for (i = 0; kind == LAB_CHANGE_DELETE_DATA && i < count_of(models); i++) { /* (the server's, as it wrote it) */
        const json *m = json_at(models, i);
        if (json_text(json_get(m, "note"))[0])
            lab_text_say(&note, "%s: %s\n", json_text(json_get(m, "name")), json_text(json_get(m, "note")));
    }
    say_deleted(&deleted, json_get(step, "deleted"));
    out->lines = held(&lines, 1);
    out->warnings = held(&warnings, 1);
    out->note = held(&note, 1);
    out->deleted = held(&deleted, 0);
}

void lab_deletion_hold(lab_deletion *d) {
    d->lines = lab_hold(d->lines);
    d->warnings = lab_hold(d->warnings);
    d->note = lab_hold(d->note);
    d->deleted = lab_hold(d->deleted);
    d->restored = lab_hold(d->restored);
}

void lab_deletion_let_go(lab_deletion *d) {
    lab_let_go(d->lines);
    lab_let_go(d->warnings);
    lab_let_go(d->note);
    lab_let_go(d->deleted);
    lab_let_go(d->restored);
    memset(d, 0, sizeof *d);
}

void lab_deletion_set(lab_deletion *to, const lab_deletion *from) {
    lab_deletion was = *to;
    *to = *from;
    lab_deletion_hold(to);
    lab_deletion_let_go(&was);
}
