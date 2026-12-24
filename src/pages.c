/* pages.c — the pages of the main area. All are kept, so a page is as it was left when it shows again; the ones
 * that do not show are out of the tree, and cost nothing there. */
#include "pages.h"

#include "app.h"
#include "ui.h"

const char *lab_page_title(lab_page page) {
    static const char *const titles[LAB_PAGE_COUNT] = {
        [LAB_PAGE_HOME] = "Home",           [LAB_PAGE_PROJECTS] = "Projects", [LAB_PAGE_MODELS] = "Models",
        [LAB_PAGE_NEW_MODEL] = "New model", [LAB_PAGE_TRAIN] = "Train",       [LAB_PAGE_JOBS] = "Jobs",
        [LAB_PAGE_RUN] = "Run",             [LAB_PAGE_SETTINGS] = "Settings",
    };
    return titles[page];
}

/* a page: for now its title only, in a row with room for a button */
static nodis_node *build(lab_page page, const nodis_theme *t) {
    nodis_node *n = NULL, *head;
    lab_check(nodis_node_create(&n, "page"));
    lab_num(n, "grow", 1);
    lab_num(n, "padding", t->spacing[5]);
    lab_num(n, "gap", t->spacing[4]);
    head = lab_row(n, "head");
    lab_heading(head, lab_page_title(page), t->font_title);
    lab_spacer(head);
    return n;
}

static void on_new_model(nodis_event *ev, void *user) {
    (void)ev;
    lab_app_show(user, LAB_PAGE_NEW_MODEL);
}

void lab_pages_build(lab_pages *p, struct lab_app *app, nodis_node *parent, const nodis_theme *t) {
    int i;
    p->area = lab_node(parent, "main");
    lab_num(p->area, "grow", 1);
    for (i = 0; i < LAB_PAGE_COUNT; i++) p->pages[i] = build((lab_page)i, t);
    p->new_model = lab_node(nodis_node_first_child(p->pages[LAB_PAGE_MODELS]), "button");
    lab_str(p->new_model, "text", "New model");
    lab_on_click(p->new_model, on_new_model, app);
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
