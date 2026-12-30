/* sources.c — the data that `train` is given, as the neuromz program reads it. */
#include "sources.h"

#include "platform.h"
#include "text.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (A path has any length: one longer than the system takes is "not there", as the system says.) */

/* ---------------------------------------------------------------- the list */

static int append(lab_sources *s, const char *path, int part, char *why, size_t n) {
    if (s->count == s->room) {
        size_t room = s->room ? 2 * s->room : 16;
        char **all = realloc(s->all, room * sizeof *all);
        int *parts = all ? realloc(s->parts, room * sizeof *parts) : NULL;
        if (all) s->all = all;
        if (parts) s->parts = parts;
        if (parts) s->room = room;
    }
    if (s->count < s->room && (s->all[s->count] = SDL_strdup(path)) != NULL) {
        s->parts[s->count++] = part;
        return 0;
    }
    snprintf(why, n, "Out of memory");
    return -1;
}

void lab_sources_free(lab_sources *s) {
    while (s->count) SDL_free(s->all[--s->count]);
    free(s->all);
    free(s->parts);
    memset(s, 0, sizeof *s);
}

/* ---------------------------------------------------------------- patterns */

/* the end of a set, "[a-z]"; NULL: it has none, and the [ is one */
static const char *end_of_set(const char *set) {
    const char *at = set + 1;
    if (*at == '!' || *at == '^') at++;
    if (*at == ']') at++;
    at = strchr(at, ']');
    return at;
}

static int is_in_set(const char *set, const char *end, char c) {
    int is_not = set[1] == '!' || set[1] == '^', found = 0;
    const char *at;
    for (at = set + 1 + is_not; at < end; at++) {
        int is_range = at + 2 < end && at[1] == '-';
        found |= is_range ? at[0] <= c && c <= at[2] : *at == c;
        if (is_range) at += 2;
    }
    return found != is_not;
}

static int matches(const char *pattern, const char *name) {
    const char *end;
    for (; *pattern; name++) {
        if (*pattern == '*') {
            while (*pattern == '*') pattern++;
            do {
                if (matches(pattern, name)) return 1;
            } while (*name++);
            return 0;
        }
        if (!*name) return 0;
        end = *pattern == '[' ? end_of_set(pattern) : NULL;
        if (end ? !is_in_set(pattern, end, *name) : *pattern != '?' && *pattern != *name) return 0;
        pattern = end ? end + 1 : pattern + 1;
    }
    return !*name;
}

static int is_pattern(const char *text) { return strpbrk(text, "*?[") != NULL; }
static int is_slash(char c) { return c == '/' || c == '\\'; }

static int is_folder(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

int lab_source_is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type != SDL_PATHTYPE_DIRECTORY;
}

typedef struct search {
    lab_sources *to;
    int part;
    const char *piece; /* what a name in this folder must be like, */
    size_t length;
    const char *rest;  /* and the rest of the pattern, for what is in it; "": nothing */
    char *why;
    size_t n;
    int failed;
} search;

static void look_in(search *s, const char *folder, const char *pattern);

/* (s->why says it) */
static int no_memory(search *s) {
    snprintf(s->why, s->n, "Out of memory");
    s->failed = -1;
    return -1;
}

static SDL_EnumerationResult SDLCALL on_name(void *user, const char *folder, const char *name) {
    search *s = user;
    char *piece = NULL, *path = NULL;
    if (lab_say(&piece, "%.*s", (int)s->length, s->piece)) return no_memory(s), SDL_ENUM_FAILURE;
    if ((name[0] == '.' && piece[0] != '.') || !matches(piece, name)) {
        free(piece);
        return SDL_ENUM_CONTINUE;
    }
    free(piece);
    if (lab_say(&path, "%s%s", folder, name)) return no_memory(s), SDL_ENUM_FAILURE;
    if (*s->rest) {
        search inside = *s;
        if (is_folder(path)) look_in(&inside, path, s->rest);
        s->failed = inside.failed;
    } else if (lab_source_is_file(path)) s->failed = append(s->to, path, s->part, s->why, s->n);
    free(path);
    return s->failed ? SDL_ENUM_FAILURE : SDL_ENUM_CONTINUE;
}

/* Find what is like the pattern in a folder ("": where Lab runs). */
static void look_in(search *s, const char *folder, const char *pattern) {
    lab_text path = {0}; /* (whole: until round 5c a longer path than 1100 bytes found nothing, and said nothing) */
    size_t length;
    lab_text_add(&path, folder, strlen(folder));
    if (path.n && !is_slash(path.s[path.n - 1])) lab_text_add(&path, "/", 1);
    for (;;) { /* the folders before the first piece that is a pattern */
        const char *rest;
        length = strcspn(pattern, "/\\");
        rest = pattern + length + strspn(pattern + length, "/\\");
        s->piece = pattern;
        s->length = length;
        s->rest = rest;
        if (!*rest || (strcspn(pattern, "*?[") < length)) break;
        lab_text_add(&path, pattern, (size_t)(rest - pattern));
        pattern = rest;
    }
    /* (a folder that is not there has no such file) */
    if (path.is_broken) no_memory(s);
    else SDL_EnumerateDirectory(path.n ? lab_text_of(&path) : "./", on_name, s);
    lab_text_free(&path);
}

static int by_bytes(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static int add_like(lab_sources *to, const char *folder, const char *pattern, int part, char *why, size_t n) {
    search s = {0};
    size_t from = to->count;
    s.to = to;
    s.part = part;
    s.why = why;
    s.n = n;
    look_in(&s, folder, pattern);
    if (to->count > from) qsort(to->all + from, to->count - from, sizeof *to->all, by_bytes); /* (of one part) */
    if (s.failed || to->count > from) return s.failed;
    if (*folder) snprintf(why, n, "The folder %s has no files", folder);
    else snprintf(why, n, "No file matches %s", pattern);
    return -1;
}

/* ------------------------------------------------------------------ a list */

static int add_spec(lab_sources *s, const char *spec, int part, int is_in_list, char *why, size_t n);

static int add_list(lab_sources *s, const char *path, int part, char *why, size_t n) {
    char *text = SDL_LoadFile(path, NULL), *line, *next, *end;
    int failed = 0;
    if (!text) {
        snprintf(why, n, "The list %s cannot be read", path);
        return -1;
    }
    for (line = text; line && !failed; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        line += strspn(line, " \t");
        end = line + strlen(line);
        while (end > line && strchr(" \t\r", end[-1])) *--end = '\0';
        if (*line && *line != '#') failed = add_spec(s, line, part, 1, why, n);
    }
    SDL_free(text);
    return failed;
}

static int add_spec(lab_sources *s, const char *spec, int part, int is_in_list, char *why, size_t n) {
    char *path = lab_platform_resolve(spec, ""), *list;
    int failed;
    if (!path) return snprintf(why, n, "Out of memory"), -1;
    if (path[0] == '@' && path[1]) {
        if (is_in_list) {
            snprintf(why, n, "A list cannot name another list: %s", spec);
            free(path);
            return -1;
        }
        list = lab_platform_resolve(path + 1, "");
        failed = list ? add_list(s, list, part, why, n) : (snprintf(why, n, "Out of memory"), -1);
        free(list);
    } else if (is_folder(path)) {
        failed = add_like(s, path, "*", part, why, n);
    } else if (is_pattern(path) && !lab_source_is_file(path)) {
        failed = add_like(s, "", path, part, why, n);
    } else {
        failed = append(s, path, part, why, n);
    }
    free(path);
    return failed;
}

int lab_sources_add(lab_sources *s, const char *spec, int part, char *why, size_t n) {
    size_t from = s->count;
    if (add_spec(s, spec, part, 0, why, n)) return -1;
    if (s->count > from) return 0;
    snprintf(why, n, "The list %s names no files", spec + 1);
    return -1;
}

int lab_sources_name(lab_sources *s, const char *spec, int part, char *why, size_t n) {
    char *path = lab_platform_resolve(spec, "");
    int failed = path ? append(s, path, part, why, n) : (snprintf(why, n, "Out of memory"), -1);
    free(path);
    return failed;
}

/* --------------------------------------------------------------- the kinds */

static int ends_with(const char *text, const char *end) {
    size_t a = strlen(text), b = strlen(end);
    return a >= b && !strcmp(text + a - b, end);
}

const char *lab_source_file_name(const char *path) {
    const char *from = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') from = path + 1;
    return from;
}

int lab_source_is_csv(const char *path) {
    return strlen(path) > 4 && (ends_with(path, ".csv") || ends_with(path, ".CSV"));
}

/* "mnist", "mnist:train" or "mnist:test" */
static int is_set(const char *spec, const char *name) {
    size_t n = strlen(name);
    return !strncmp(spec, name, n) && (!spec[n] || !strcmp(spec + n, ":train") || !strcmp(spec + n, ":test"));
}

lab_source_kind lab_source_kind_of(const char *spec) {
    if (is_set(spec, "mnist") || ends_with(spec, "idx3-ubyte")) return LAB_SOURCE_IDX;
    return is_set(spec, "cifar10") ? LAB_SOURCE_CIFAR : LAB_SOURCE_FILE;
}

/* the folder of the data sets that have a name */
static const char *data_folder(void) {
    const char *folder = SDL_getenv("NEUROMZ_DATA");
    return folder && *folder ? folder : "data";
}

int lab_source_idx(const char *spec, int validates, char **images, char *why, size_t n) {
    static const char pictures[] = "images-idx3-ubyte", names[] = "labels-idx1-ubyte"; /* (as long) */
    char *labels = NULL, *at;
    int failed;
    *images = NULL;
    if (is_set(spec, "mnist")) {
        const char *set = ends_with(spec, ":test") || (!strcmp(spec, "mnist") && validates) ? "t10k" : "train";
        failed = lab_say(images, "%s/%s-%s", data_folder(), set, pictures);
    } else failed = lab_say(images, "%s", spec);
    if (failed || lab_say(&labels, "%s", *images)) {
        free(*images);
        *images = NULL;
        snprintf(why, n, "Out of memory");
        return -1;
    }
    at = strstr(labels, pictures);
    if (!at) snprintf(why, n, "The file of the labels of %s is not known: a name as train-images-idx3-ubyte says it",
                      spec);
    else memcpy(at, names, sizeof names - 1);
    failed = !at || !lab_source_is_file(*images) || !lab_source_is_file(labels);
    if (at && failed) snprintf(why, n, "There is no file %s", lab_source_is_file(*images) ? labels : *images);
    free(labels);
    if (!failed) return 0;
    free(*images);
    *images = NULL;
    return -1;
}

int lab_source_cifar(const char *spec, int validates, char *why, size_t n) {
    int is_test = ends_with(spec, ":test") || (!strcmp(spec, "cifar10") && validates), count = is_test ? 1 : 5, i;
    for (i = 0; i < count; i++) {
        char *path = NULL;
        int is_there;
        if (is_test ? lab_say(&path, "%s/cifar-10-batches-bin/test_batch.bin", data_folder())
                    : lab_say(&path, "%s/cifar-10-batches-bin/data_batch_%d.bin", data_folder(), i + 1)) {
            snprintf(why, n, "Out of memory");
            return 0;
        }
        is_there = lab_source_is_file(path);
        if (!is_there) snprintf(why, n, "There is no file %s", path);
        free(path);
        if (!is_there) return 0;
    }
    return count;
}
