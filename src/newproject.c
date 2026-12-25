/* newproject.c — the dialog that creates a project, as `neuromz project create NAME [--owner USER]`: it closes when
 * the server has the project and lists it. */
#include "newproject.h"

#include "app.h"
#include "backend/name.h"
#include "backend/rights.h"

enum { NAME = 0, OWNER };

static const char *owner_of(const lab_form *f) { return f->count > OWNER ? lab_form_value(f, OWNER) : ""; }

static int check(lab_form *f, char *why, size_t n) {
    const char *name = lab_form_value(f, NAME), *owner = owner_of(f);
    if (!*name) return -1; /* (nothing is wrong before one is typed) */
    if (lab_name_problem(name, why, n)) return -1;
    return *owner && lab_name_problem(owner, why, n) ? -1 : 0; /* (users' names have the same rule) */
}

static void on_done(const char *error, void *user) { lab_form_end(user, error); }

static void submit(lab_form *f) {
    lab_change c = {LAB_CHANGE_CREATE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = lab_form_value(f, NAME);
    c.value = owner_of(f);
    lab_backend_change(f->app->backend, &c, on_done, f);
}

void lab_new_project_open(struct lab_app *app) {
    static const lab_form_kind kind = {"New project", "Create", "Creating…", check, submit, NULL};
    lab_form *f = &app->form;
    lab_form_begin(f, app, &kind, NULL);
    lab_form_input(f, "Name", "");
    lab_form_say(f, LAB_NAME_RULE);
    if (lab_may_choose_owner(app->status)) lab_form_input(f, "Owner (you, when it is empty)", "");
    lab_form_show(f);
}
