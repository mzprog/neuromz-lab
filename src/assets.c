/* assets.c — the app's fonts and icons: files in the folders fonts/ and icons/ next to the program, where the build
 * puts them. */
#include "assets.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

/* the path of a file next to the program, to free with SDL_free; NULL: no memory */
static char *path_of(const char *folder, const char *name, const char *ending) {
    const char *base = SDL_GetBasePath(); /* (SDL's own; it ends with a separator) */
    char *path;
    if (!base) base = ""; /* unknown on this system: the current folder */
    return SDL_asprintf(&path, "%s%s/%s%s", base, folder, name, ending) < 0 ? NULL : path;
}

static nodis_status load_fonts(nodis_window *win) {
    static const struct {
        nodis_status (*set)(nodis_window *win, const char *path);
        const char *name;
    } fonts[] = {{nodis_window_set_font, "Inter-Regular"},
                 {nodis_window_set_font_semibold, "Inter-SemiBold"},
                 {nodis_window_set_font_mono, "JetBrainsMono-Regular"}};
    nodis_status s = NODIS_OK;
    size_t i;
    for (i = 0; s == NODIS_OK && i < SDL_arraysize(fonts); i++) {
        char *path = path_of("fonts", fonts[i].name, ".ttf");
        s = path ? fonts[i].set(win, path) : NODIS_ERR_NOMEM;
        SDL_free(path);
    }
    return s;
}

static nodis_status load_icons(nodis_window *win) {
    static const char *const names[] = {"house", "folder", "box", "play", "list", "zap",
                                        "panel-left-close", "panel-left-open", "chevron-right", "chevron-down",
                                        "ellipsis"};
    nodis_status s = NODIS_OK;
    size_t i;
    for (i = 0; s == NODIS_OK && i < SDL_arraysize(names); i++) {
        char *path = path_of("icons", names[i], ".svg");
        s = path ? nodis_window_add_icon_file(win, names[i], path) : NODIS_ERR_NOMEM;
        SDL_free(path);
    }
    return s;
}

nodis_status lab_assets_load(nodis_window *win) {
    nodis_status s = load_fonts(win);
    return s == NODIS_OK ? load_icons(win) : s;
}
