/* pages.h — the pages of the main area (pages.c). */
#ifndef LAB_PAGES_H
#define LAB_PAGES_H

#include <nodis/nodis.h>

struct lab_app;

/* The side menu's pages come first, in its order. */
typedef enum lab_page {
    LAB_PAGE_HOME = 0,
    LAB_PAGE_PROJECTS,
    LAB_PAGE_MODELS,
    LAB_PAGE_TRAIN,
    LAB_PAGE_JOBS,
    LAB_PAGE_RUN,
    LAB_PAGE_MENU_COUNT,                      /* how many the side menu has */
    LAB_PAGE_NEW_MODEL = LAB_PAGE_MENU_COUNT, /* opened from the Models page */
    LAB_PAGE_SETTINGS,                        /* opened from the avatar's menu */
    LAB_PAGE_COUNT
} lab_page;

const char *lab_page_title(lab_page page);

typedef struct lab_pages {
    nodis_node *area;                  /* where the current page shows */
    nodis_node *pages[LAB_PAGE_COUNT]; /* all of them; only the current one is in the tree */
    lab_page current;
    nodis_node *new_model; /* the button on the Models page */
} lab_pages;

/* Build every page, with its title (home.c, projects.c and settings.c fill theirs), and the area (in parent) that
 * shows the first. */
void lab_pages_build(lab_pages *p, struct lab_app *app, nodis_node *parent, const nodis_theme *t);
/* Free the pages, those out of the tree too: before the window. */
void lab_pages_free(lab_pages *p);
void lab_pages_show(lab_pages *p, lab_page page);

#endif /* LAB_PAGES_H */
