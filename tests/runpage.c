/* runpage.c — what a user does on the Run page, with the mouse and the keyboard, and what the page says. */
#include "runpage.h"

#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <string.h>

lab_run_page *page(void) { return &app->run; }

/* ------------------------------------------------------- what the user does */

static const deed *deeds; /* those to do */
static int at_deed, waited, is_typing;

lab_entry *field_of(const char *name) {
    lab_run_page *p = page();
    lab_entry *const model[] = {&p->subject.model, &p->subject.version, &p->subject.file};
    size_t i;
    for (i = 0; i < COUNT(model); i++)
        if (in_window(model[i]->view) && !strcmp(model[i]->field->label, name)) return model[i];
    for (i = 0; i < LAB_RUN_COUNT; i++)
        if (in_window(p->options[i].view) && !strcmp(lab_run_field(i)->label, name)) return &p->options[i];
    fprintf(stderr, "  there is no field \"%s\"\n", name);
    CHECK(!"the field is there");
    return &p->subject.model;
}

/* what a user types for it; valid until the next call */
static const char *in_folder(const char *name) {
    static char path[1024];
    if (!strncmp(name, "@%/", 3)) {
        path[0] = '@';
        in_dir(path + 1, sizeof path - 1, name + 3);
        return path;
    }
    if (!strncmp(name, "%/", 2)) name += 2;
    if (!*name || *name == '=') return *name ? name + 1 : name;
    in_dir(path, sizeof path, name);
    return path;
}

static void act_out(const deed *d) {
    lab_sourcelist *l = &page()->data;
    lab_entry *e;
    int way = 0;
    switch (d->what) {
    case WAY:
        while (way < LAB_WAY_COUNT - 1 && strcmp(lab_way_name((lab_way)way), d->value)) way++;
        CHECK(in_window(page()->radios[way]));
        click(page()->radios[way]);
        break;
    case GIVEN: write_in(page()->given, d->value); break;
    case TYPE:
        e = field_of(d->where);
        write_in(e->control, e->field->type == LAB_FIELD_FILE || e->field->type == LAB_FIELD_SAVE ||
                                     !strncmp(d->value, "%/", 2) || !strncmp(d->value, "@%/", 3)
                                 ? in_folder(d->value)
                                 : d->value);
        break;
    case CHOOSE: choose_in(field_of(d->where)->control, d->value); break;
    case MORE: write_in(field_of(d->where)->more, d->value); break;
    case TICK: activate(field_of(d->where)->control, SDLK_SPACE); break;
    case DATASET: choose_in(l->datasets.dropdown, d->value); break;
    default:
        if (is_typing) type_text(in_folder(d->value)); /* (the new line has the focus) */
        else activate(l->add_name, SDLK_RETURN);
        is_typing = !is_typing;
    }
}

/* Do them, one after the other, each when the window has shown what the one before did. */
void start_deeds(const deed *all) {
    size_t i;
    for (i = 0; i < LAB_RUN_SECTIONS; i++) lab_check(nodis_node_set_state(page()->sections[i], NODIS_STATE_OPEN));
    lab_num(page()->scroll, "offset_y", 0); /* (what is clicked first is in the window) */
    deeds = all;
    at_deed = waited = is_typing = 0;
}
int are_deeds_done(void) {
    if (waited++ < 4) return 0;
    if (deeds[at_deed].what == END) return 1;
    waited = 0;
    act_out(&deeds[at_deed]);
    at_deed += !is_typing;
    return 0;
}

/* ------------------------------------------------------- what the page says */

int is_checked(void) { return page()->is_checked && !page()->timer && !nodis_node_parent(page()->busy); }
int is_done(void) { return are_deeds_done() && is_checked(); }
int may_run(void) {
    return in_window(page()->start) && !(nodis_node_state(page()->start) & NODIS_STATE_DISABLED);
}
void copy_command(void) { copy_text(page()->command.text); }
void press_run(void) { activate(page()->start, SDLK_RETURN); }
int is_running(void) { return page()->running != NULL; }
int is_over(void) {
    return !is_running() && page()->results.count > 0 && is_laid_out(page()->results.all[0]->card.panel);
}
const lab_outcome *last(void) { return page()->results.all[0]; }

/* the form is as at first */
void clear_form(void) {
    size_t i;
    lab_str(page()->given, "value", "");
    lab_sourcelist_clear(&page()->data);
    for (i = 0; i < LAB_RUN_COUNT; i++) lab_entry_set(&page()->options[i], "", "");
}

nodis_node *button_of(nodis_node *row, const char *text) {
    nodis_node *n = nodis_node_first_child(row);
    while (n && strcmp(texts(n) + (*texts(n) == '|'), text)) n = nodis_node_next_sibling(n);
    CHECK(n != NULL);
    return n;
}

void with_files(void) {
    char text[3000], *to = text;
    int i;
    write_table("day1.csv", 64, 0);
    write_file("rows.txt", "0 1\n0.5, 0.25\n\n-1;2\n");
    write_file("bad-rows.txt", "0 1\n0.5\n");
    for (i = 0; i < 40; i++) to += sprintf(to, "The rain in Spain fell %d times in the plain.\n", i * 7 % 40);
    write_file("rain.txt", text);
    write_images();
    write_digits();
    write_letters();
}

/* what is said beside it, where the user sees it */
const char *said_beside(const char *field) {
    const lab_sourcelist *l = &page()->data;
    const nodis_node *n = !strcmp(field, "given")  ? page()->given_problem
                          : strcmp(field, "data") ? field_of(field)->problem
                          : l->count              ? l->all[0]->problem
                                                  : l->empty;
    return in_window(n) ? texts(n) + 1 : "";
}
