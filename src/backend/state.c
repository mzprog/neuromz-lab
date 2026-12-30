/* state.c — client.state, read and written as the neuromz program does it (neuromz-cli, src/remote_config.c). */
#include "state.h"

#include "config.h"
#include "platform.h"
#include "text.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* client.state beside client.conf: whole (round 5c cut it at 1099 bytes), to free; NULL: no memory */
static char *path_of(const char *conf) {
    const char *slash = strrchr(conf, '/');
    char *out = NULL;
    if (!slash) slash = strrchr(conf, '\\');
    return lab_say(&out, "%.*sclient.state", slash ? (int)(slash - conf + 1) : 0, conf) ? NULL : out;
}

/* the last line of the profile that names a project counts: whole (round 5c cut it at 64 bytes), to free; "": none;
 * NULL: no memory */
static char *find_project(const char *path, const char *text, const char *profile) {
    lab_conffile f = {0};
    char *s, *out = NULL;
    int failed = lab_config_set(&out, "") != 0;
    lab_conf_begin(&f, path, text);
    while (!failed && (s = lab_conf_line(&f)) != NULL)
        if (!lab_conf_split(&f, s) && !strcmp(f.key, profile) && nmzp_name_valid(f.value))
            failed = lab_config_set(&out, f.value) != 0; /* (the old one freed) */
    lab_conf_end(&f);
    if (!failed) return out;
    free(out);
    return NULL;
}

/* The text without the lines of both profiles, and then the line of `now` with the project, if it is not "". (A line
 * that is left of an older profile with that name is not about this one.) To free; NULL: no memory. */
static char *changed(const char *path, const char *text, const char *was, const char *now, const char *project) {
    size_t room = strlen(text) + strlen(now) + strlen(project) + 8, used = 0;
    char *out = SDL_malloc(room), *s;
    lab_conffile f = {0};
    if (!out) return NULL;
    lab_conf_begin(&f, path, text);
    while ((s = lab_conf_line(&f)) != NULL) {
        if (!lab_conf_split(&f, s) && (!strcmp(f.key, was) || !strcmp(f.key, now))) continue;
        memcpy(out + used, text + f.at, f.next - f.at);
        used += f.next - f.at;
    }
    lab_conf_end(&f);
    out[used] = '\0';
    if (*now && project[0])
        snprintf(out + used, room - used, "%s%s = %s\n", used && out[used - 1] != '\n' ? "\n" : "", now, project);
    return out;
}

/* The project of `was` (project NULL: the one that is remembered) is that of `now`. */
static int change_file(const char *conf, const char *was, const char *now, const char *project, lab_message *m) {
    char *path = path_of(conf), *found = NULL, *text, *after = NULL;
    int failed;
    if (!path) return lab_fail(m, "out of memory");
    text = SDL_LoadFile(path, NULL);
    if (!text && SDL_GetPathInfo(path, NULL)) {
        free(path);
        return lab_fail(m, "client.state cannot be read"); /* (SDL's message has the path in it) */
    }
    if (!text && (!project || !*project)) { /* nothing is remembered */
        free(path);
        return 0;
    }
    if (!project && !(found = find_project(path, text, was))) SDL_SetError("out of memory");
    else if (!(after = changed(path, text ? text : "", was, now, project ? project : found))) SDL_SetError("out of memory");
    failed = !after || ((!text || strcmp(after, text)) && lab_platform_replace_file(path, after, 1));
    if (failed) lab_fail(m, "client.state cannot be written: %s", SDL_GetError());
    SDL_free(after);
    SDL_free(text);
    free(found);
    free(path);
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
