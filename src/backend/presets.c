/* presets.c — the presets of the neuromz program, in its folder.
 *
 * The file .shipped in it has, for each preset that comes with NeuroMZ, the SHA-256 of what was last written there. So
 * a copy is known as one that the user did not edit, and follows a newer NeuroMZ; one that was edited stays, and one
 * that was deleted is not written again. The neuromz program and Lab keep that file in turn. */
#include "presets.h"

#include "config.h"
#include "platform.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENDING ".preset"
#define MARKER ".shipped"
#define MOST_SHIPPED 64

/* the folder, with the separator at its end */
static void find_folder(char *out, size_t n) {
    char path[1024];
    size_t i, folder = 0;
    lab_config_path(path, sizeof path);
    for (i = 0; path[i]; i++)
        if (path[i] == '/' || path[i] == '\\') folder = i + 1;
    snprintf(out, n, "%.*spresets/", (int)folder, path);
}

static void find_file(const char *name, const char *ending, char *out, size_t n) {
    find_folder(out, n);
    SDL_strlcat(out, name, n);
    SDL_strlcat(out, ending, n);
}

static int write_file(const char *path, const char *text, char *err, size_t errn) {
    if (SDL_SaveFile(path, text, strlen(text))) return 0;
    snprintf(err, errn, "%s cannot be written", path);
    return -1;
}

/* -------------------------------------------- those that come with NeuroMZ */

typedef struct record {
    char name[80], hash[65];
} record;

/* how many there are; -1: nothing was ever written */
static int read_records(record *r) {
    char path[1200], line[256];
    FILE *f;
    int n = 0;
    find_file(MARKER, "", path, sizeof path);
    f = lab_platform_open(path, "rb");
    if (!f) return -1;
    while (n < MOST_SHIPPED && fgets(line, sizeof line, f))
        if (line[0] != '#' && sscanf(line, "%79s %64s", r[n].name, r[n].hash) == 2 && strlen(r[n].hash) == 64) n++;
    fclose(f);
    return n;
}

static int write_records(const record *r, int n, char *err, size_t errn) {
    static char text[400 + MOST_SHIPPED * sizeof(record)];
    char path[1200];
    size_t used;
    int i;
    find_file(MARKER, "", path, sizeof path);
    used = (size_t)snprintf(text, sizeof text,
                            "# The presets shipped with neuromz, as last written here (NAME SHA-256): an unedited copy "
                            "follows a newer\n# program; `neuromz preset restore [NAME]` writes them again.\n");
    for (i = 0; i < n; i++)
        used += (size_t)snprintf(text + used, sizeof text - used, "%s %s\n", r[i].name, r[i].hash);
    return write_file(path, text, err, errn);
}

static record *record_of(record *r, int n, const char *name) {
    int i;
    for (i = 0; i < n; i++)
        if (!strcmp(r[i].name, name)) return &r[i];
    return NULL;
}

/* of what is in the user's file; 0: it is not there */
static int hash_file(const char *name, char hash[65]) {
    char path[1200];
    size_t size;
    void *bytes;
    find_file(name, ENDING, path, sizeof path);
    bytes = SDL_LoadFile(path, &size);
    if (bytes) nmzp_sha256_hex(bytes, size, hash);
    SDL_free(bytes);
    return bytes != NULL;
}

static int is_edited(const char *name, record *r, int n) {
    const lab_shipped_preset *x = lab_shipped_presets;
    const record *known = record_of(r, n, name);
    char here[65], now[65];
    while (x->name && strcmp(x->name, name)) x++;
    if (!x->name || !hash_file(name, here)) return 0;
    nmzp_sha256_hex(x->text, strlen(x->text), now);
    return strcmp(here, now) && (!known || strcmp(known->hash, now));
}

/* Write those that have to be; `all`: whatever is there, but only this one, if it has a name. */
static int write_shipped(int all, const char *only, int *count, char *err, size_t errn) {
    record r[MOST_SHIPPED];
    const lab_shipped_preset *x;
    char path[1200];
    int n, is_new = 0;
    *count = 0;
    find_folder(path, sizeof path);
    path[strlen(path) - 1] = '\0'; /* (without the separator) */
    if (!SDL_CreateDirectory(path)) {
        snprintf(err, errn, "The folder %s cannot be made: %s", path, SDL_GetError());
        return -1;
    }
    n = read_records(r);
    if (n < 0) {
        n = 0;
        all = is_new = 1; /* (the first time) */
    }
    for (x = lab_shipped_presets; x->name; x++) {
        record *known = record_of(r, n, x->name);
        char here[65], now[65];
        int is_there, writes;
        if (*only && strcmp(only, x->name)) continue;
        is_there = hash_file(x->name, here);
        nmzp_sha256_hex(x->text, strlen(x->text), now);
        writes = all || (is_there ? known && !strcmp(here, known->hash) && strcmp(here, now) : !known);
        find_file(x->name, ENDING, path, sizeof path);
        if (writes && write_file(path, x->text, err, errn)) return -1;
        *count += writes;
        if (!(writes || (is_there && !strcmp(here, now))) || (known && !strcmp(known->hash, now))) continue;
        if (!known && n == MOST_SHIPPED) continue;
        if (!known) {
            known = &r[n++];
            snprintf(known->name, sizeof known->name, "%s", x->name);
        }
        memcpy(known->hash, now, sizeof known->hash);
        is_new = 1;
    }
    return is_new ? write_records(r, n, err, errn) : 0;
}

int lab_presets_prepare(char *err, size_t errn) {
    int count;
    return write_shipped(0, "", &count, err, errn);
}

int lab_presets_restore(const char *name, int *count, char *err, size_t errn) {
    return write_shipped(1, name, count, err, errn);
}

/* ------------------------------------------------------------ all of them */

/* Read the file; each argument to c (or NULL), the first comment into the summary (or NULL). 0 = ok */
static int read_preset(const char *name, lab_command *c, char *summary, size_t n) {
    char path[1200], *text, *line, *end;
    find_file(name, ENDING, path, sizeof path);
    text = SDL_LoadFile(path, NULL);
    if (!text) return -1;
    for (line = text; *line; line = end) {
        int is_last;
        end = line + strcspn(line, "\r\n");
        is_last = !*end;
        *end = '\0';
        if (*line == '#' && summary && !*summary) snprintf(summary, n, "%s", line + 1 + (line[1] == ' '));
        if (*line && *line != '#' && c) lab_command_add(c, line, LAB_PART_NONE);
        if (!is_last) end++;
    }
    SDL_free(text);
    return 0;
}

static int by_name(const void *a, const void *b) {
    return strcmp(((const lab_preset *)a)->name, ((const lab_preset *)b)->name);
}

size_t lab_presets_list(lab_preset **out) {
    char folder[1100];
    record r[MOST_SHIPPED];
    int i, found = 0, known = read_records(r);
    size_t count = 0;
    char **files;
    find_folder(folder, sizeof folder);
    files = SDL_GlobDirectory(folder, "*" ENDING, 0, &found);
    *out = calloc((size_t)found + 1, sizeof **out);
    for (i = 0; *out && i < found; i++) {
        lab_preset *p = &(*out)[count];
        size_t length = strlen(files[i]) - strlen(ENDING);
        if (length >= sizeof p->name || strpbrk(files[i], "/\\")) continue;
        snprintf(p->name, sizeof p->name, "%.*s", (int)length, files[i]);
        p->is_edited = is_edited(p->name, r, known);
        if (!read_preset(p->name, NULL, p->summary, sizeof p->summary)) count++;
    }
    SDL_free(files);
    if (count) qsort(*out, count, sizeof **out, by_name);
    return count;
}

int lab_presets_read(const char *name, lab_command *c) { return read_preset(name, c, NULL, 0); }

int lab_presets_save(const char *name, const lab_command *c, char *err, size_t errn) {
    char path[1200], *text;
    size_t i, used = 0, size = 1;
    int failed;
    for (i = 0; i < c->count; i++) {
        size += strlen(c->args[i]) + 1;
        if (*c->args[i] && *c->args[i] != '#' && !strpbrk(c->args[i], "\r\n")) continue;
        snprintf(err, errn, "A preset cannot keep \"%.100s\": it has a line for each part of the command, and one that "
                            "is empty or begins with # says nothing", c->args[i]);
        return -1;
    }
    text = malloc(size);
    if (!text || c->is_broken) {
        snprintf(err, errn, "Out of memory");
        free(text);
        return -1;
    }
    *text = '\0';
    for (i = 0; i < c->count; i++) used += (size_t)snprintf(text + used, size - used, "%s\n", c->args[i]);
    find_file(name, ENDING, path, sizeof path);
    failed = write_file(path, text, err, errn);
    free(text);
    return failed;
}

int lab_presets_delete(const char *name, char *err, size_t errn) {
    char path[1200];
    find_file(name, ENDING, path, sizeof path);
    if (SDL_GetPathInfo(path, NULL) && SDL_RemovePath(path)) return 0;
    snprintf(err, errn, "There is no preset %s", name);
    return -1;
}
