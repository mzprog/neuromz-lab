/* sidemenu.h — the menu at the left: the pages, and a button that makes it narrow (sidemenu.c). */
#ifndef LAB_SIDEMENU_H
#define LAB_SIDEMENU_H

#include "pages.h"

struct lab_app;

typedef struct lab_menu_entry {
    nodis_node *button;
    struct lab_app *app;
    lab_page page; /* the page it opens */
} lab_menu_entry;

typedef struct lab_sidemenu {
    nodis_node *bar;
    nodis_node *scroll;   /* around the entries */
    nodis_node *selected; /* the entry of the page that shows; NULL: it has none */
    lab_menu_entry entries[LAB_PAGE_MENU_COUNT];
    nodis_node *toggle; /* the button that collapses and expands it */
    int collapsed;
} lab_sidemenu;

void lab_sidemenu_build(lab_sidemenu *m, struct lab_app *app, nodis_node *parent, const nodis_theme *t);
double lab_sidemenu_width(int collapsed);
/* the least height that it needs: some of the pages show, the others scroll into view */
double lab_sidemenu_min_height(const nodis_theme *t);
/* Highlight the entry of this page, and no other (none for a page that is not in the menu). */
void lab_sidemenu_select(lab_sidemenu *m, const nodis_theme *t, lab_page page);
/* A narrow strip with the icons, the names as their tooltips (1), or the whole menu (0). */
void lab_sidemenu_collapse(lab_sidemenu *m, int collapsed);

#endif /* LAB_SIDEMENU_H */
