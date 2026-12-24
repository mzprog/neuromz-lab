/* pages.c — the pages of the main area. All are kept, so a page is as it was left when it shows again; the ones
 * that do not show are out of the tree, and cost nothing there. */
#include "pages.h"

#include "ui.h"

const char *lab_page_title(lab_page page) {
    static const char *const titles[LAB_PAGE_COUNT] = {
        [LAB_PAGE_HOME] = "Home",           [LAB_PAGE_PROJECTS] = "Projects", [LAB_PAGE_MODELS] = "Models",
        [LAB_PAGE_NEW_MODEL] = "New model", [LAB_PAGE_TRAIN] = "Train",       [LAB_PAGE_JOBS] = "Jobs",
        [LAB_PAGE_TRY] = "Try",             [LAB_PAGE_SETTINGS] = "Settings",
    };
    return titles[page];
}

/* a page: for now its title only */
static nodis_node *build(lab_page page, const nodis_theme *t) {
    nodis_node *n = NULL, *title;
    lab_check(nodis_node_create(&n, "page"));
    lab_num(n, "grow", 1);
    lab_num(n, "padding", t->spacing[5]);
    title = lab_label(n, lab_page_title(page));
    lab_num(title, "font_size", t->font_title);
    lab_str(title, "font_weight", "semibold");
    return n;
}

void lab_pages_build(lab_pages *p, nodis_node *parent, const nodis_theme *t) {
    int i;
    p->area = lab_node(parent, "main");
    lab_num(p->area, "grow", 1);
    for (i = 0; i < LAB_PAGE_COUNT; i++) p->pages[i] = build((lab_page)i, t);
    p->current = LAB_PAGE_HOME;
    lab_check(nodis_node_append(p->area, p->pages[p->current]));
}

void lab_pages_free(lab_pages *p) {
    int i;
    for (i = 0; i < LAB_PAGE_COUNT; i++) nodis_node_free(p->pages[i]);
}

void lab_pages_show(lab_pages *p, lab_page page) {
    if (page == p->current) return;
    lab_check(nodis_node_detach(p->pages[p->current]));
    lab_check(nodis_node_append(p->area, p->pages[page]));
    p->current = page;
}
