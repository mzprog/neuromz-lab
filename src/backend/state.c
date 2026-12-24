/* state.c — client.state, read and written as the neuromz program does it (neuromz-cli, src/remote_config.c). */
#include "state.h"

#include "platform.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <string.h>

#define PROJECT_SIZE 65

static void path_of(const char *conf, char *out, size_t n) {
    const char *slash = strrchr(conf, '/');
    if (!slash) slash = strrchr(conf, '\\');
    snprintf(out, n, "%.*sclient.state", slash ? (int)(slash - conf + 1) : 0, conf);
}

/* the last line of the profile that names a project counts */
static void find_project(const char *path, const char *text, const char *profile, char *out, size_t n) {
    lab_conffile f;
    char *s;
    lab_conf_begin(&f, path, text);
    while ((s = lab_conf_line(&f)) != NULL)
        if (!lab_conf_split(&f, s) && !strcmp(f.key, profile) && nmzp_name_valid(f.value))
            snprintf(out, n, "%s", f.value);
}

void lab_state_project(const char *conf, const char *profile, char *out, size_t n) {
    char path[1100], *text;
    path_of(conf, path, sizeof path);
    if (!(text = SDL_LoadFile(path, NULL))) return;
    find_project(path, text, profile, out, n);
    SDL_free(text);
}

/* The text without the lines of both profiles, and then the line of `now` with the project, if it is not "". (A line
 * that is left of an older profile with that name is not about this one.) To free; NULL: no memory. */
static char *changed(const char *path, const char *text, const char *was, const char *now, const char *project) {
    size_t room = strlen(text) + strlen(now) + PROJECT_SIZE + 8, used = 0;
    char *out = SDL_malloc(room), *s;
    lab_conffile f;
    if (!out) return NULL;
    lab_conf_begin(&f, path, text);
    while ((s = lab_conf_line(&f)) != NULL) {
        if (!lab_conf_split(&f, s) && (!strcmp(f.key, was) || !strcmp(f.key, now))) continue;
        memcpy(out + used, text + f.at, f.next - f.at);
        used += f.next - f.at;
    }
    out[used] = '\0';
    if (*now && project[0])
        snprintf(out + used, room - used, "%s%s = %s\n", used && out[used - 1] != '\n' ? "\n" : "", now, project);
    return out;
}

/* The project of `was` (project NULL: the one that is remembered) is that of `now`. */
static int change_file(const char *conf, const char *was, const char *now, const char *project, lab_message *m) {
    char path[1100], found[PROJECT_SIZE] = "", *text, *after;
    int failed;
    path_of(conf, path, sizeof path);
    text = SDL_LoadFile(path, NULL);
    if (!text && SDL_GetPathInfo(path, NULL))
        return lab_fail(m, "client.state cannot be read"); /* (SDL's message has the path in it) */
    if (!text && (!project || !*project)) return 0; /* nothing is remembered */
    if (!project) find_project(path, text, was, found, sizeof found);
    if (!(after = changed(path, text ? text : "", was, now, project ? project : found))) SDL_SetError("out of memory");
    failed = !after || ((!text || strcmp(after, text)) && lab_platform_replace_file(path, after, 1));
    if (failed) lab_fail(m, "client.state cannot be written: %s", SDL_GetError());
    SDL_free(after);
    SDL_free(text);
    return failed ? -1 : 0;
}

/* One at a time: the thread of a connection remembers a project while the user saves a profile. */
static int change(const char *conf, const char *was, const char *now, const char *project, lab_message *m) {
    static SDL_SpinLock lock;
    int failed;
    SDL_LockSpinlock(&lock);
    failed = change_file(conf, was, now, project, m);
    SDL_UnlockSpinlock(&lock);
    return failed;
}

int lab_state_move(const char *conf, const char *was, const char *now, lab_message *m) {
    return change(conf, was, now, NULL, m);
}

int lab_state_remember(const char *conf, const char *profile, const char *project, lab_message *m) {
    return change(conf, profile, profile, project, m);
}
