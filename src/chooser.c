/* chooser.c — a dropdown whose names come from the server. */
#include "chooser.h"

#include "ui.h"

#include <string.h>

static int is_same(const lab_command *a, const lab_command *b) {
    size_t i;
    if (a->count != b->count) return 0;
    for (i = 0; i < a->count; i++)
        if (strcmp(a->args[i], b->args[i])) return 0;
    return 1;
}

void lab_chooser_offer(lab_chooser *c, lab_command *names) {
    static const lab_command nothing;
    nodis_node *n;
    size_t i;
    if (names->is_broken) lab_check(NODIS_ERR_NOMEM);
    if (is_same(&c->names, names)) {
        lab_command_free(names);
        return;
    }
    lab_command_free(&c->names);
    c->names = *names;
    *names = nothing;
    while ((n = nodis_node_next_sibling(nodis_node_first_child(c->dropdown))) != NULL) nodis_node_free(n);
    for (i = 0; i < c->names.count; i++) {
        n = lab_node(c->dropdown, "option");
        lab_str(n, "value", c->names.args[i]);
        lab_str(n, "text", c->names.args[i]);
    }
}

void lab_chooser_free(lab_chooser *c) { lab_command_free(&c->names); }
