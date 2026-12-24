/* fonts.c — the app's fonts: files in the folder fonts/ next to the program, where the build puts them. */
#include "fonts.h"

#include <SDL3/SDL_filesystem.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

nodis_status lab_fonts_load(nodis_window *win) {
    static const struct {
        nodis_status (*set)(nodis_window *win, const char *path);
        const char *file;
    } fonts[] = {{nodis_window_set_font, "Inter-Regular.ttf"},
                 {nodis_window_set_font_semibold, "Inter-SemiBold.ttf"},
                 {nodis_window_set_font_mono, "JetBrainsMono-Regular.ttf"}};
    const char *base = SDL_GetBasePath(); /* (SDL's own; it ends with a separator) */
    nodis_status s = NODIS_OK;
    size_t i;
    if (!base) base = ""; /* unknown on this system: the current folder */
    for (i = 0; s == NODIS_OK && i < sizeof fonts / sizeof fonts[0]; i++) {
        size_t size = strlen(base) + sizeof "fonts/" + strlen(fonts[i].file);
        char *path = malloc(size);
        if (!path) return NODIS_ERR_NOMEM;
        snprintf(path, size, "%sfonts/%s", base, fonts[i].file);
        s = fonts[i].set(win, path);
        free(path);
    }
    return s;
}
