/* presets.c — the presets of the neuromz program, from its folder. */
#include "presets.h"

#include "config.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENDING ".preset"

/* the folder, with the separator at its end */
static void find_folder(char *out, size_t n) {
    char path[1024];
    size_t i, folder = 0;
    lab_config_path(path, sizeof path);
    for (i = 0; path[i]; i++)
        if (path[i] == '/' || path[i] == '\\') folder = i + 1;
    snprintf(out, n, "%.*spresets/", (int)folder, path);
}

/* Read the file; each argument to c (or NULL), the first comment into the summary (or NULL). 0 = ok */
static int read_preset(const char *name, lab_command *c, char *summary, size_t n) {
    char path[1200], *text, *line, *end;
    find_folder(path, sizeof path);
    SDL_strlcat(path, name, sizeof path);
    SDL_strlcat(path, ENDING, sizeof path);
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
    int i, found = 0;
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
        if (!read_preset(p->name, NULL, p->summary, sizeof p->summary)) count++;
    }
    SDL_free(files);
    if (count) qsort(*out, count, sizeof **out, by_name);
    return count;
}

int lab_presets_read(const char *name, lab_command *c) { return read_preset(name, c, NULL, 0); }
