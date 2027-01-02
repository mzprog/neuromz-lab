/* format.c — figures as the neuromz program prints them. */
#include "format.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void lab_format_duration(double seconds, char *out, size_t n) {
    long long t;
    if (!(seconds >= 0)) seconds = 0; /* (NaN too) */
    if (seconds < 9.95) {
        snprintf(out, n, "%.1fs", seconds);
        return;
    }
    t = seconds < 9e15 ? llround(seconds) : 9000000000000000LL; /* rounded first: 99.6 s is 1m 40s */
    if (t < 100) snprintf(out, n, "%llds", t);
    else if (t < 100 * 60) snprintf(out, n, "%lldm %llds", t / 60, t % 60);
    else if (t < 50 * 3600) snprintf(out, n, "%lldh %lldm %llds", t / 3600, t / 60 % 60, t % 60);
    else snprintf(out, n, "%lldd %lldh %lldm %llds", t / 86400, t / 3600 % 24, t / 60 % 60, t % 60);
}

void lab_format_bytes(long long bytes, char *out, size_t n) {
    double b = (double)bytes;
    if (bytes < 1024) snprintf(out, n, "%lld B", bytes);
    else if (bytes < 1048576) snprintf(out, n, "%.1f KiB", b / 1024);
    else if (bytes < 1073741824) snprintf(out, n, "%.1f MiB", b / 1048576);
    else snprintf(out, n, "%.2f GiB", b / 1073741824);
}

void lab_format_time(long long seconds, char *out, size_t n) {
    SDL_DateTime t;
    if (!seconds || !SDL_TimeToDateTime(SDL_SECONDS_TO_NS(seconds), &t, false)) snprintf(out, n, "-");
    else snprintf(out, n, "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
}

/* one of a retention's conditions, `length` characters long */
static void format_condition(const char *text, int length, char *out, size_t n) {
    int hours;
    if (!strncmp(text, "keep", (size_t)length)) snprintf(out, n, "never");
    else if (!strncmp(text, "delete_after_training", (size_t)length)) snprintf(out, n, "after training");
    else if (!strncmp(text, "downloaded", (size_t)length)) snprintf(out, n, "once downloaded");
    else if (sscanf(text, "ttl:%d", &hours) == 1) snprintf(out, n, "after %d h", hours);
    else snprintf(out, n, "%.*s", length, text);
}

/* when a retention deletes: "after training, after 72 h" */
static void format_retention(const char *value, char *out, size_t n) {
    size_t used = 0;
    *out = '\0';
    while (*value && used < n) {
        int length = (int)strcspn(value, ",");
        char condition[64];
        format_condition(value, length, condition, sizeof condition);
        used += (size_t)snprintf(out + used, n - used, "%s%s", used ? ", " : "", condition);
        value += length + (value[length] == ',');
    }
}

#define ONE_OR_MORE "A whole number, 1 or more"

static const struct setting {
    const char *name, *label, *unit; /* (without a unit it is a retention) */
    int may_be_none;                 /* 0 is no limit */
    const char *hint;
} settings[] = {
    {"quota_mb", "Project storage", " MiB", 1, "In MiB: a whole number, or unlimited"},
    {"max_concurrent_jobs", "Jobs at the same time", "", 0, ONE_OR_MORE},
    {"max_queued_jobs", "Jobs waiting", "", 0, ONE_OR_MORE},
    {"max_epochs", "Epochs of a job", "", 0, ONE_OR_MORE},
    {"gpu_minutes_per_day", "GPU time a day", " min", 1, "In minutes: a whole number, or unlimited"},
    {"max_keep_alive_minutes", "Model kept loaded", " min", 1, "In minutes: a whole number, or unlimited"},
    {"dataset_retention", "Datasets are deleted", NULL, 0,
     "keep, or one or both of delete_after_training,ttl:HOURS"},
    {"model_retention", "Models are deleted", NULL, 0, "keep, or one or both of downloaded,ttl:HOURS"},
    {"client_model_retention", "Client models are deleted", NULL, 0, "keep, or one or both of downloaded,ttl:HOURS"},
};

/* NULL: this Lab does not know it */
static const struct setting *find_setting(const char *name) {
    size_t i;
    for (i = 0; i < sizeof settings / sizeof settings[0]; i++)
        if (!strcmp(settings[i].name, name)) return &settings[i];
    return NULL;
}

const char *lab_format_setting(const char *name, const char *value, char *out, size_t n) {
    const struct setting *x = find_setting(name);
    if (!x) snprintf(out, n, "%s", value);
    else if (!x->unit) format_retention(value, out, n);
    else if (x->may_be_none && !strcmp(value, "0")) snprintf(out, n, "no limit");
    else snprintf(out, n, "%s%s", value, x->unit);
    return x ? x->label : name;
}

const char *lab_setting_hint(const char *name) {
    const struct setting *x = find_setting(name);
    return x ? x->hint : "";
}

void lab_format_loss(double loss, char *out, size_t n) {
    if (isnan(loss)) *out = '\0';
    else snprintf(out, n, "%.6g", loss);
}

long long lab_loss_place(double loss) {
    int64_t bits;
    if (isnan(loss)) return INT64_MAX;
    memcpy(&bits, &loss, sizeof bits); /* (in this order they are for one sign) */
    return bits < 0 ? INT64_MIN - bits : bits;
}

void lab_format_count(long long count, char *out, size_t n) {
    char digits[32];
    size_t i, length = (size_t)snprintf(digits, sizeof digits, "%lld", count), used = 0;
    for (i = 0; i < length && used + 2 < n; i++) {
        if (i && (length - i) % 3 == 0) out[used++] = ',';
        out[used++] = digits[i];
    }
    out[used] = '\0';
}

void lab_format_sent(const lab_sent *s, char *out, size_t n) {
    char done[32], size[32], left[32], count[40] = "";
    double part = s->size ? (double)s->done / (double)s->size : 0;
    if (s->state == LAB_SENT_WORKING) { /* (round 6d) the program's words */
        lab_format_duration(s->left_s, left, sizeof left);
        snprintf(out, n, "%s%s%s", s->working, s->left_s >= 0 ? ", time left " : "", s->left_s >= 0 ? left : "");
        return;
    }
    lab_format_bytes(s->done, done, sizeof done);
    lab_format_bytes(s->size, size, sizeof size);
    lab_format_duration(s->left_s, left, sizeof left);
    if (s->count > 1) snprintf(count, sizeof count, " (%d of %d)", s->k, s->count);
    if (!s->size) { /* (not known: only what is gone) */
        snprintf(out, n, "%s %s%s: %s", s->state == LAB_SENT_READING ? "Reading" : "Sending", s->file, count, done);
        return;
    }
    snprintf(out, n, "%s %s%s: %s of %s, %d%%%s%s", s->state == LAB_SENT_READING ? "Reading" : "Sending", s->file,
             count, done, size, (int)(100 * part), s->left_s >= 0 ? ", time left " : "", s->left_s >= 0 ? left : "");
}
