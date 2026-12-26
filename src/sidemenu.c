/* sidemenu.c — the menu at the left: buttons with an icon and a name, that start at the left. The icons stay where
 * they are when it collapses: they are in the middle of the strip that is left. In a low window the pages scroll, and
 * the button that collapses it stays under them. */
#include "sidemenu.h"

#include "app.h"
#include "ui.h"

#define WIDTH 200
#define WIDTH_COLLAPSED 56
#define ENTRY_HEIGHT 36
#define ICON_SIZE 18

static const char *const icons[LAB_PAGE_MENU_COUNT] = {
    [LAB_PAGE_HOME] = "house",
    [LAB_PAGE_PROJECTS] = "folder",
    [LAB_PAGE_MODELS] = "box",
    [LAB_PAGE_TRAIN] = "play",
    [LAB_PAGE_JOBS] = "list",
    [LAB_PAGE_RUN] = "zap",
};

double lab_sidemenu_width(int collapsed) { return (collapsed ? WIDTH_COLLAPSED : WIDTH) + LAB_LINE; }

double lab_sidemenu_min_height(const nodis_theme *t) {
    int buttons = LAB_PAGE_MENU_COUNT + 1; /* (and the gap above the last one) */
    return buttons * (double)ENTRY_HEIGHT + buttons * (double)t->spacing[1] + 2 * (double)t->spacing[2];
}

static void on_page(nodis_event *ev, void *user) {
    lab_menu_entry *e = user;
    (void)ev;
    lab_app_show_top(e->app, e->page);
}

static void on_toggle(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_sidemenu_collapse(&app->sidemenu, !app->sidemenu.collapsed);
}

static nodis_node *build_button(nodis_node *parent, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "button");
    lab_num(n, "height", ENTRY_HEIGHT);
    lab_num(n, "padding", 0);
    lab_num(n, "padding_left", (WIDTH_COLLAPSED - ICON_SIZE) / 2.0 - t->spacing[2]);
    lab_num(n, "icon_size", ICON_SIZE);
    lab_str(n, "text_align", "start");
    lab_str(n, "font_weight", "regular");
    lab_color(n, "background", t->surface);
    lab_color(n, "color", t->text);
    return n;
}

/* What there was no room for before may show now; the page that shows stays in view. */
static void on_resize(nodis_event *ev, void *user) {
    lab_sidemenu *m = user;
    (void)ev;
    if (m->selected) lab_check(nodis_node_scroll_into_view(m->selected));
}

void lab_sidemenu_build(lab_sidemenu *m, struct lab_app *app, nodis_node *parent, const nodis_theme *t) {
    int i;
    m->bar = lab_node(parent, "sidemenu");
    lab_num(m->bar, "padding", t->spacing[2]);
    lab_num(m->bar, "padding_right", t->spacing[2] + LAB_LINE);
    lab_border(m->bar, "border_right", t);
    lab_num(m->bar, "gap", t->spacing[1]);
    lab_color(m->bar, "background", t->surface);
    m->scroll = lab_node(m->bar, "scroll");
    lab_num(m->scroll, "grow", 1);
    lab_num(m->scroll, "gap", t->spacing[1]);
    lab_check(nodis_node_add_handler(m->scroll, NODIS_EVENT_TYPE_RESIZE, on_resize, m));
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++) {
        lab_menu_entry *e = &m->entries[i];
        e->app = app, e->page = (lab_page)i;
        e->button = build_button(m->scroll, t);
        lab_str(e->button, "icon", icons[i]);
        lab_on_click(e->button, on_page, e);
    }
    m->toggle = build_button(m->bar, t);
    lab_num(m->toggle, "width", WIDTH_COLLAPSED - 2 * (double)t->spacing[2]);
    lab_color(m->toggle, "color", t->text_muted);
    lab_on_click(m->toggle, on_toggle, app);
    lab_sidemenu_collapse(m, 0);
}

void lab_sidemenu_select(lab_sidemenu *m, const nodis_theme *t, lab_page page) {
    int i;
    m->selected = NULL;
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++) {
        const lab_menu_entry *e = &m->entries[i];
        lab_color(e->button, "background", e->page == page ? t->surface_alt : t->surface);
        if (e->page == page) m->selected = e->button;
    }
    if (m->selected) lab_check(nodis_node_scroll_into_view(m->selected));
}

void lab_sidemenu_collapse(lab_sidemenu *m, int collapsed) {
    int i;
    m->collapsed = collapsed;
    lab_num(m->bar, "width", lab_sidemenu_width(collapsed));
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++) {
        const lab_menu_entry *e = &m->entries[i];
        lab_str(e->button, "text", collapsed ? "" : lab_page_title(e->page));
        lab_str(e->button, "tooltip", collapsed ? lab_page_title(e->page) : "");
    }
    lab_str(m->toggle, "icon", collapsed ? "panel-left-open" : "panel-left-close");
    lab_str(m->toggle, "tooltip", collapsed ? "Expand" : "Collapse");
}
