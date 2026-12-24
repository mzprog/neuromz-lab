/* assets.h — the files the app needs: its fonts and its icons (assets.c). */
#ifndef LAB_ASSETS_H
#define LAB_ASSETS_H

#include <nodis/nodis.h>

/* Give the window its three fonts, Inter (regular and semibold) and JetBrains Mono, from the folder fonts/ next to
 * the program, and from icons/ its icons, each by the name of its file without ".svg". */
nodis_status lab_assets_load(nodis_window *win);

#endif /* LAB_ASSETS_H */
