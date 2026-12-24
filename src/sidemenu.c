/* sidemenu.c — the menu at the left. An entry is a button around a label: a button centres its own text, and these
 * start at the left (NODIS-NOTES.md). Collapsed, the label shows one character, centred, and the entry's name is
 * its tooltip. */
#include "sidemenu.h"

#include "app.h"
#include "ui.h"

#include <stdio.h>

#define WIDTH 200
#define WIDTH_COLLAPSED 56
#define ENTRY_HEIGHT 36

static void on_page(nodis_event *ev, void *user) {
    lab_menu_entry *e = user;
    (void)ev;
    lab_app_show(e->app, e->page);
}

static void on_toggle(nodis_event *ev, void *user) {
    lab_menu_entry *e = user;
    (void)ev;
    lab_sidemenu_collapse(&e->app->sidemenu, !e->app->sidemenu.collapsed);
    lab_app_fit(e->app);
}

static void build_entry(lab_menu_entry *e, nodis_node *parent, const nodis_theme *t, nodis_handler_fn fn) {
    e->button = lab_node(parent, "button");
    lab_num(e->button, "height", ENTRY_HEIGHT);
    lab_num(e->button, "padding", 0);
    lab_num(e->button, "padding_left", t->spacing[3]);
    lab_num(e->button, "padding_right", t->spacing[3]);
    lab_color(e->button, "background", t->surface);
    lab_on_click(e->button, fn, e);
    e->label = lab_label(e->button, e->text);
    lab_num(e->label, "grow", 1); /* as high as the button: its text is centred in that */
}

void lab_sidemenu_build(lab_sidemenu *m, struct lab_app *app, nodis_node *parent, const nodis_theme *t) {
    lab_menu_entry *e;
    int i;
    m->bar = lab_node(parent, "sidemenu");
    lab_num(m->bar, "padding", t->spacing[2]);
    lab_num(m->bar, "gap", t->spacing[1]);
    lab_color(m->bar, "background", t->surface);
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++) {
        e = &m->entries[i];
        e->app = app, e->page = (lab_page)i;
        e->text = e->tooltip = lab_page_title(e->page);
        snprintf(e->mark, sizeof e->mark, "%.1s", e->text); /* the first letter: buttons have no icons */
        build_entry(e, m->bar, t, on_page);
    }
    lab_spacer(m->bar);
    e = &m->entries[LAB_SIDEMENU_TOGGLE];
    e->app = app;
    e->text = "Collapse", e->tooltip = "Expand";
    snprintf(e->mark, sizeof e->mark, "»");
    build_entry(e, m->bar, t, on_toggle);
    lab_color(e->label, "color", t->text_muted);
    lab_sidemenu_collapse(m, 0);
}

void lab_sidemenu_select(lab_sidemenu *m, const nodis_theme *t, lab_page page) {
    int i;
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++) {
        const lab_menu_entry *e = &m->entries[i];
        lab_color(e->button, "background", e->page == page ? t->accent : t->surface);
        lab_color(e->label, "color", e->page == page ? t->accent_text : t->text);
    }
}

void lab_sidemenu_collapse(lab_sidemenu *m, int collapsed) {
    int i;
    m->collapsed = collapsed;
    lab_num(m->bar, "width", collapsed ? WIDTH_COLLAPSED : WIDTH);
    for (i = 0; i < LAB_PAGE_MENU_COUNT + 1; i++) {
        const lab_menu_entry *e = &m->entries[i];
        lab_str(e->button, "align", collapsed ? "center" : "start");
        lab_str(e->button, "tooltip", collapsed ? e->tooltip : "");
        lab_str(e->label, "text", collapsed ? e->mark : e->text);
    }
}
