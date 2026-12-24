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

/* The text without the lines of both profiles, and then the line of `now`. (A line that is left of an older profile
 * with that name is not about this one.) To free; NULL: no memory. */
static char *moved(const char *path, const char *text, const char *was, const char *now) {
    size_t room = strlen(text) + strlen(now) + PROJECT_SIZE + 8, used = 0;
    char project[PROJECT_SIZE] = "", *out = SDL_malloc(room), *s;
    lab_conffile f;
    if (!out) return NULL;
    find_project(path, text, was, project, sizeof project);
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

int lab_state_move(const char *conf, const char *was, const char *now, lab_message *m) {
    char path[1100], *text, *after;
    int failed;
    path_of(conf, path, sizeof path);
    if (!(text = SDL_LoadFile(path, NULL))) {
        if (!SDL_GetPathInfo(path, NULL)) return 0; /* nothing is remembered */
        return lab_fail(m, "client.state cannot be read"); /* (SDL's message has the path in it) */
    }
    if (!(after = moved(path, text, was, now))) SDL_SetError("out of memory");
    failed = !after || (strcmp(after, text) && lab_platform_replace_file(path, after, 1));
    if (failed) lab_fail(m, "client.state cannot be written: %s", SDL_GetError());
    SDL_free(after);
    SDL_free(text);
    return failed ? -1 : 0;
}
