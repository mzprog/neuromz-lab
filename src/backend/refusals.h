/* refusals.h — the logins that a server refused, for as long as Lab runs (refusals.c). Lab does not try them again by
 * itself: a server counts each time, and locks the user out who fails too often. */
#ifndef LAB_REFUSALS_H
#define LAB_REFUSALS_H

#include "config.h"

/* Threads share one, and the last that frees it does so for all. */
typedef struct lab_refusals lab_refusals;

/* NULL when there is no memory */
lab_refusals *lab_refusals_create(void);
/* one more that frees it; returns r */
lab_refusals *lab_refusals_share(lab_refusals *r);
/* (NULL is allowed) */
void lab_refusals_free(lab_refusals *r);

/* These are about c's login on c's server: its token, or else its user and the password. */

/* It was refused: at the time *when (lab_clock's), and the server said *error (whole, to free; what it had is freed;
 * NULL without memory). 0: it was not. */
int lab_refusals_find(lab_refusals *r, const lab_config *c, unsigned long long *when, char **error);
/* It is refused now, or once more. */
void lab_refusals_add(lab_refusals *r, const lab_config *c, unsigned long long when, const char *error);
/* The server took it. */
void lab_refusals_remove(lab_refusals *r, const lab_config *c);

#endif /* LAB_REFUSALS_H */
