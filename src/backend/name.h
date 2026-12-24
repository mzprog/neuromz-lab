/* name.h — the names that a server takes, for a project as for all else (name.c). */
#ifndef LAB_NAME_H
#define LAB_NAME_H

#include <stddef.h>

/* the rule, in words */
#define LAB_NAME_RULE "1 to 64 characters: letters (A-Z, a-z), digits, and . _ -"

/* 0 = the name is valid; 1 = it is not, and why says what is wrong with it. */
int lab_name_problem(const char *name, char *why, size_t n);

#endif /* LAB_NAME_H */
