/* name.h — the names that a server takes, for a project as for all else (name.c). */
#ifndef LAB_NAME_H
#define LAB_NAME_H

#include <stddef.h>

/* the rule, in words */
#define LAB_NAME_RULE "Letters (A-Z, a-z), digits, and . _ -"

/* 0 = the name is valid; 1 = it is not, and *why says what is wrong with it: whole, to free (what it had is freed).
 * why NULL: that is not wanted. */
int lab_name_problem(const char *name, char **why);

#endif /* LAB_NAME_H */
