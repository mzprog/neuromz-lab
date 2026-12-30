/* name.c — what is wrong with a name, in words. Whether something is, the protocol's library says. A name has any
 * length (PROTOCOL.md §1, NeuroMZ 2.3): what a server takes, as the longest name of a file there, it says itself; and a
 * server before 2.3 takes 64 characters, which the command layer says before it sends one. */
#include "name.h"

#include <nmzp.h>

#include <stdio.h>
#include <string.h>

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
    else if (!strchr(LETTERS_DIGITS, name[0])) snprintf(why, n, "A name begins with a letter or a digit");
    else if (name[length - 1] == '.') snprintf(why, n, "A name cannot end with a dot");
    else snprintf(why, n, "Windows keeps this name for a device, so no server takes it");
    return 1;
}
