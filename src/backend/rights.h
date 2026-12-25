/* rights.h — what the user may do, by the server's own rules (rights.c). The UI offers only that; where the protocol
 * does not tell enough to know, it offers it, and the server decides. */
#ifndef LAB_RIGHTS_H
#define LAB_RIGHTS_H

#include "status.h"

int lab_may_create_project(const lab_status *s);
/* ... for another user */
int lab_may_choose_owner(const lab_status *s);

/* `role` is the user's in the project that it is about ("" when it has none). */

/* Give and take roles in it, and delete it. (The project `default` cannot be deleted by anyone.) */
int lab_may_manage_project(const lab_status *s, const char *role);
int lab_may_delete_project(const lab_status *s, const char *role, const char *name);
int lab_may_change_limits(const char *role);

/* Make a model: a new one, or as a copy of one that is there. */
int lab_may_make_model(const char *role);
/* Change, replace, or delete one that belongs to `owner`. */
int lab_may_change_model(const lab_status *s, const char *role, const char *owner);

#endif /* LAB_RIGHTS_H */
