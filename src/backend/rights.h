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
/* the password of this user: an admin's to set, and one's own when one has signed in with it */
int lab_may_set_password(const lab_status *s, const char *user);

/* Make a model or a dataset: a new one, or from one that is there. */
int lab_may_add(const char *role);
/* (round 6a) a role in the project, "reader" or more (not "none"): what models.predict needs (PERM_READ) */
int lab_may_read(const char *role);
/* Change, replace, or delete a model, a dataset or a job that belongs to `owner`. */
int lab_may_change(const lab_status *s, const char *role, const char *owner);
/* Cancel, retry, pause, resume and move a job that belongs to `owner`: one's own also in a project that one only
 * reads. */
int lab_may_steer(const lab_status *s, const char *role, const char *owner);

#endif /* LAB_RIGHTS_H */
