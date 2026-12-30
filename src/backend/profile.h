/* profile.h — a profile of the client configuration as the Settings page shows and changes it (profile.c). */
#ifndef LAB_PROFILE_H
#define LAB_PROFILE_H

#include "config.h"

/* what the user edits; the rest of the profile stays as it is in the file. Its texts are whole, each in memory of its
 * own (NULL is ""): lab_profile_values_free frees them. (Round 5c: name[64], token[512], user[65], password[512].) */
typedef struct lab_profile_values {
    char *name;    /* "" before it is saved for the first time */
    int local;     /* it is this computer, not a server */
    char host[260], port[8]; /* HOST, or HOST:PORT; an IPv6 address is in [ ]; the port "": the default one (a DNS name
                              * is 253 bytes at most, a port 5 digits: a longer one is refused as it is typed) */
    char *token;             /* "": none, and so are these: */
    char *user, *password;
    int has_source; /* (to read) without a password here, the profile says where it comes from */
} lab_profile_values;

/* its texts freed (the token's and the password's bytes wiped), and v all 0 */
void lab_profile_values_free(lab_profile_values *v);
/* *to: a copy of *from (what was in *to is not freed); 0 = ok; -1 = no memory (*to is all 0) */
int lab_profile_values_copy(lab_profile_values *to, const lab_profile_values *from);
/* 1 = the two say the same */
int lab_profile_values_same(const lab_profile_values *a, const lab_profile_values *b);

/* What keeps this profile from being used, if anything: 1 = something is wrong, and *fault says it; 0 = nothing. Name
 * "" (a new profile): only what keeps the whole file from being read. */
int lab_profile_fault(const char *name, lab_fault *fault);

/* These work on the file that lab_config_path names. 0 = ok; -1 = *err says why not, in words, whole, to free (what it
 * had is freed; NULL: no memory to say it). err may be NULL. */

/* Put another line in the place of the faulty one that lab_profile_fault gave for the profile, or ("") take it out.
 * One with a mistake is refused. */
int lab_profile_correct(const char *name, const lab_fault *fault, const char *line, char **err);

/* Read a profile into v (all 0, or what this read: its texts are freed first); one that is not there has the values of
 * a new one. */
int lab_profile_read(const char *name, lab_profile_values *v, char **err);
/* Change in the file what differs between `was` (as lab_profile_read gave it; its name "" for a new profile) and `now`,
 * and nothing else. The file is read again for it, so what others changed in it meanwhile stays. Another name takes
 * along what goes by the old one: the file's default, and the project remembered for it (state.h). */
int lab_profile_save(const lab_profile_values *was, const lab_profile_values *now, char **err);
/* Take the profile out of the file, and what goes by its name. LAB_LOCAL_PROFILE stays. */
int lab_profile_delete(const char *name, char **err);
/* The configuration that `now` would be once it is saved, into c (as lab_config_read takes it); the file does not
 * change. */
int lab_profile_config(const lab_profile_values *was, const lab_profile_values *now, lab_config *c, char **err);

#endif /* LAB_PROFILE_H */
