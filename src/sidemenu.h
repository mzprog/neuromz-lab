/* sidemenu.h — the menu at the left: the pages, and a button that makes it narrow (sidemenu.c). */
#ifndef LAB_SIDEMENU_H
#define LAB_SIDEMENU_H

#include "pages.h"

struct lab_app;

typedef struct lab_menu_entry {
    nodis_node *button, *label;
    const char *text;    /* what it says */
    const char *tooltip; /* its name while the menu is collapsed */
    char mark[8];        /* what it says then: UTF-8, a character */
    struct lab_app *app;
    lab_page page; /* the page it opens (of a page's entry) */
} lab_menu_entry;

typedef struct lab_sidemenu {
    nodis_node *bar;
    lab_menu_entry entries[LAB_PAGE_MENU_COUNT + 1]; /* a page's each, then the Collapse button */
    int collapsed;
} lab_sidemenu;

/* the index of the Collapse button in lab_sidemenu.entries */
#define LAB_SIDEMENU_TOGGLE LAB_PAGE_MENU_COUNT

void lab_sidemenu_build(lab_sidemenu *m, struct lab_app *app, nodis_node *parent, const nodis_theme *t);
/* Highlight the entry of this page, and no other (none for a page that is not in the menu). */
void lab_sidemenu_select(lab_sidemenu *m, const nodis_theme *t, lab_page page);
/* A narrow strip with a character for each entry (1), or the whole menu (0). */
void lab_sidemenu_collapse(lab_sidemenu *m, int collapsed);

#endif /* LAB_SIDEMENU_H */
