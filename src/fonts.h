/* fonts.h — the app's fonts (fonts.c). */
#ifndef LAB_FONTS_H
#define LAB_FONTS_H

#include <nodis/nodis.h>

/* Give the window its three fonts, Inter (regular and semibold) and JetBrains Mono, from the folder fonts/ next to
 * the program. */
nodis_status lab_fonts_load(nodis_window *win);

#endif /* LAB_FONTS_H */
