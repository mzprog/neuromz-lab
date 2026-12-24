/* name.c — what is wrong with a name, in words. Whether something is, the protocol's library says. */
#include "name.h"

#include <nmzp.h>

#include <stdio.h>
#include <string.h>

#define MOST 64
#define LETTERS_DIGITS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"

/* how many bytes the character at s has (UTF-8) */
static int bytes_of(const char *s) {
    int n = 1;
    while ((s[n] & 0xC0) == 0x80) n++;
    return n;
}

int lab_name_problem(const char *name, char *why, size_t n) {
    size_t length = strlen(name);
    const char *wrong = name + strspn(name, LETTERS_DIGITS "._-");
    if (nmzp_name_valid(name)) return 0;
    if (!length) snprintf(why, n, "The name is empty");
    else if (*wrong == ' ') snprintf(why, n, "A name cannot have a space in it");
    else if (*wrong) snprintf(why, n, "A name cannot have %.*s in it", bytes_of(wrong), wrong);
    else if (length > MOST) snprintf(why, n, "The name has %d characters, and %d is the most", (int)length, MOST);
    else if (!strchr(LETTERS_DIGITS, name[0])) snprintf(why, n, "A name begins with a letter or a digit");
    else if (name[length - 1] == '.') snprintf(why, n, "A name cannot end with a dot");
    else snprintf(why, n, "Windows keeps this name for a device, so no server takes it");
    return 1;
}
