/* profile.h — a profile of the client configuration as the Settings page shows and changes it (profile.c). */
#ifndef LAB_PROFILE_H
#define LAB_PROFILE_H

#include "config.h"

/* what the user edits; the rest of the profile stays as it is in the file */
typedef struct lab_profile_values {
    char name[64]; /* "" before it is saved for the first time */
    int local;     /* it is this computer, not a server */
    char host[260], port[8]; /* HOST, or HOST:PORT; an IPv6 address is in [ ]; the port "": the default one */
    char token[512];         /* "": none, and so are these: */
    char user[65], password[512]; /* (the client's nmzc_profile: a user of 64) */
    int has_source; /* (to read) without a password here, the profile says where it comes from */
} lab_profile_values;

/* What keeps this profile from being used, if anything: 1 = something is wrong, and *fault says it; 0 = nothing. Name
 * "" (a new profile): only what keeps the whole file from being read. */
int lab_profile_fault(const char *name, lab_fault *fault);

/* These work on the file that lab_config_path names. 0 = ok; -1 = err says why not, in words. */

/* Put another line in the place of the faulty one that lab_profile_fault gave for the profile, or ("") take it out.
 * One with a mistake is refused. */
int lab_profile_correct(const char *name, const lab_fault *fault, const char *line, char *err, size_t errn);

/* Read a profile; one that is not there has the values of a new one. */
int lab_profile_read(const char *name, lab_profile_values *v, char *err, size_t errn);
/* Change in the file what differs between `was` (as lab_profile_read gave it; its name "" for a new profile) and `now`,
 * and nothing else. The file is read again for it, so what others changed in it meanwhile stays. Another name takes
 * along what goes by the old one: the file's default, and the project remembered for it (state.h). */
int lab_profile_save(const lab_profile_values *was, const lab_profile_values *now, char *err, size_t errn);
/* Take the profile out of the file, and what goes by its name. LAB_LOCAL_PROFILE stays. */
int lab_profile_delete(const char *name, char *err, size_t errn);
/* The configuration that `now` would be once it is saved; the file does not change. */
int lab_profile_config(const lab_profile_values *was, const lab_profile_values *now, lab_config *c, char *err,
                       size_t errn);

#endif /* LAB_PROFILE_H */
