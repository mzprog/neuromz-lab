/* config.h — the client configuration, read as the neuromz program reads it (config.c). profile.c changes it. */
#ifndef LAB_CONFIG_H
#define LAB_CONFIG_H

#include "conffile.h"
#include "status.h"

#include <stddef.h>

#define LAB_LOCAL_PROFILE "local" /* it is always there: this computer, unless the file has another one of this name */

/* a profile, with the preferences in force for it */
typedef struct lab_config {
    char profile[64]; /* its name; "local" when the file has no default profile, or there is no file */
    int local;        /* this computer; else the server at: */
    char host[256];
    int port;
    char token[512];                               /* a login with a token, or: */
    char user[65];                                 /* ... with this user's password (nmzc_profile's has 64): */
    char password[512];                            /* kept in the file (only Lab reads that), or: */
    char password_command[512], password_env[64];  /* what a command prints, or a variable */
    char project[LAB_NAME_SIZE];                   /* the project to work in ("": the user's default) */
    char save[8];                                  /* "server", "client" or "" */
    char cpu_kernels[16], gpu_driver[16];          /* "": the library's default */
    char cudnn_path[1024], cuda_module[1024];      /* "": where the library looks for them */
    char compress[8], compress_level[8];           /* uploads: "yes" or "no"; "1".."19"; "": the default */
    long long reply_timeout_ms; /* how long an answer is waited for: client.conf's reply_timeout_ms, else Lab's */
} lab_config;

/* where it is: NEUROMZ_CLIENT_CONFIG, or the system's place for it */
void lab_config_path(char *out, size_t n);
/* A key of client.conf before any profile that is Lab's alone (the neuromz program passes over it), as a whole number
 * from 1 on; `otherwise` when the file has none, or one that is not such a number. */
long long lab_config_lab_number(const char *key, long long otherwise);
/* Read a profile from the file at path, as the program's --profile NAME ("": the default one). "local" is always
 * there. 0 = read (no file: this computer); -1 = it is not there, or broken: m says why as the program does
 * ("PATH:LINE: what is wrong"), and its fault in words. */
int lab_config_read(const char *path, const char *profile, lab_config *c, lab_message *m);
/* the name of the profile that is read for "" */
void lab_config_default(char *out, size_t n);
/* lab_config_read from the text of the file at path; NULL: there is no file */
int lab_config_read_text(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m);
/* The profiles in the file at path, in its order, into *out (to free); returns how many. When the file has no default
 * profile, "local" is the last of them: it is the one in use then. 0 when the file is broken. */
size_t lab_config_profiles(const char *path, lab_profile **out);
/* Read a profile from the text of the file at path, as far as it goes: a key with a mistake is as one that is not
 * there (such a port is 0). Returns how many keys it has, or -1 when the file is not well-formed. */
int lab_config_read_loosely(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m);
/* Get the password of c's user into c->password, from where the profile says. 0 = it is there; 1 = there is none:
 * somebody must be asked; -1 = its command failed. err says why. */
int lab_config_password(lab_config *c, char *err, size_t errn);

#endif /* LAB_CONFIG_H */
