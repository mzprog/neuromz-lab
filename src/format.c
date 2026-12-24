/* format.c — figures as the neuromz program prints them. */
#include "format.h"

#include <SDL3/SDL.h>

#include <math.h>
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

const char *lab_format_setting(const char *name, const char *value, char *out, size_t n) {
    static const struct {
        const char *name, *label, *unit; /* (without a unit it is a retention) */
        int may_be_none;                 /* 0 is no limit */
    } known[] = {
        {"quota_mb", "Project storage", " MiB", 1},
        {"max_concurrent_jobs", "Jobs at the same time", "", 0},
        {"max_queued_jobs", "Jobs waiting", "", 0},
        {"max_epochs", "Epochs of a job", "", 0},
        {"gpu_minutes_per_day", "GPU time a day", " min", 1},
        {"max_keep_alive_minutes", "Model kept loaded", " min", 1},
        {"dataset_retention", "Datasets are deleted", NULL, 0},
        {"model_retention", "Models are deleted", NULL, 0},
        {"client_model_retention", "Client models are deleted", NULL, 0},
    };
    size_t i;
    for (i = 0; i < sizeof known / sizeof known[0] && strcmp(known[i].name, name); i++) {
    }
    if (i == sizeof known / sizeof known[0]) {
        snprintf(out, n, "%s", value);
        return name;
    }
    if (!known[i].unit) format_retention(value, out, n);
    else if (known[i].may_be_none && !strcmp(value, "0")) snprintf(out, n, "no limit");
    else snprintf(out, n, "%s%s", value, known[i].unit);
    return known[i].label;
}
