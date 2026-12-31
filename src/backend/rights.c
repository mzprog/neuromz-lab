/* rights.c — what the user may do, as neuromz-server decides it (its api.c, accounts.c and store.c; PROTOCOL §6.5).
 * A role that server.info tells has the login's scope in it already: with one that only reads it is "reader", and an
 * admin is an "owner" everywhere. */
#include "rights.h"

#include <string.h>

static int is_owner(const char *role) { return !strcmp(role, "owner"); }
static int is_trainer(const char *role) { return !strcmp(role, "trainer") || is_owner(role); }

int lab_may_create_project(const lab_status *s) { return s->may_train && s->has_users; }

int lab_may_choose_owner(const lab_status *s) { return s->is_admin && lab_may_create_project(s); }

int lab_may_manage_project(const lab_status *s, const char *role) { return s->has_users && is_owner(role); }

int lab_may_delete_project(const lab_status *s, const char *role, const char *name) {
    return lab_may_manage_project(s, role) && strcmp(name, "default");
}

int lab_may_change_limits(const char *role) { return is_owner(role); }

int lab_may_set_password(const lab_status *s, const char *user) {
    return s->has_users && (s->is_admin || (!strcmp(user, s->user) && !strcmp(s->signed_in, "password")));
}

int lab_may_add(const char *role) { return is_trainer(role); }

int lab_may_read(const char *role) { return is_trainer(role) || !strcmp(role, "reader"); }

int lab_may_change(const lab_status *s, const char *role, const char *owner) {
    return is_owner(role) || (is_trainer(role) && !strcmp(owner, s->user));
}

/* (`role` is "reader" also when it is the login that only reads: then it does not do this either) */
int lab_may_steer(const lab_status *s, const char *role, const char *owner) {
    return lab_may_change(s, role, owner) || (*role && s->may_train && !strcmp(owner, s->user));
}
