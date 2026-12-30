/* config.h — the client configuration, read as the neuromz program reads it (config.c). profile.c changes it. */
#ifndef LAB_CONFIG_H
#define LAB_CONFIG_H

#include "conffile.h"
#include "status.h"

#include <stddef.h>
#include <stdint.h>

#define LAB_LOCAL_PROFILE "local" /* it is always there: this computer, unless the file has another one of this name */

/* a profile, with the preferences in force for it. Its texts are whole, each in memory of its own (malloc'd; NULL is
 * "", as in one that is all 0): lab_config_free frees them, lab_config_copy copies them. (Round 5c had fixed arrays:
 * profile[64], token[512], user[65], password[512], password_command[512], password_env[64], cudnn_path[1024],
 * cuda_module[1024], and cut a longer text.) A host and the words of a choice have the room of what can be in them. */
typedef struct lab_config {
    char *profile;    /* its name; "local" when the file has no default profile, or there is no file */
    int local;        /* this computer; else the server at: */
    char host[256];   /* (a DNS name is 253 bytes at most, an address less; nmzp_parse_hostport takes no longer one) */
    int port;
    char *token;                     /* a login with a token, or: */
    char *user;                      /* ... with this user's password: */
    char *password;                  /* kept in the file (only Lab reads that), or: */
    char *password_command, *password_env; /* what a command prints, or a variable */
    char *project;                   /* the project to work in ("": the user's default) */
    char save[8];                    /* "server", "client" or "" (the layer takes no other word) */
    char cpu_kernels[16], gpu_driver[16]; /* "": the library's default (the same) */
    char *cudnn_path, *cuda_module;  /* "": where the library looks for them */
    char compress[8], compress_level[8]; /* uploads: "yes" or "no"; "1".."19"; "": the default (the same) */
    int64_t reply_timeout_ms; /* how long an answer is waited for: client.conf's reply_timeout_ms, else Lab's */
} lab_config;

/* Its texts freed (a password's and a token's bytes wiped first), and c all 0. */
void lab_config_free(lab_config *c);
/* *to: a copy of *from, texts and all (what was in *to is not freed). 0 = ok; -1 = no memory (*to is all 0). */
int lab_config_copy(lab_config *to, const lab_config *from);
/* *field: a copy of the text (what it had is freed; NULL: ""). 0 = ok; -1 = no memory. */
int lab_config_set(char **field, const char *text);
/* the text's bytes wiped, and freed (a password, a token) */
void lab_wipe_free(char *text);

/* Where it is: NEUROMZ_CLIENT_CONFIG, or the system's place for it; whole, to free (NULL: no memory). (Round 5c wrote
 * it into a buffer of the caller's, cut there.) */
char *lab_config_path(void);
/* A key of client.conf before any profile that is Lab's alone (the neuromz program passes over it), as a whole number
 * from 1 on; `otherwise` when the file has none, or one that is not such a number. */
long long lab_config_lab_number(const char *key, long long otherwise);
/* Read a profile from the file at path, as the program's --profile NAME ("": the default one), into c (all 0, or what
 * one of these read: its texts are freed first; free it with lab_config_free). "local" is always
 * there. 0 = read (no file: this computer); -1 = it is not there, or broken: m says why as the program does
 * ("PATH:LINE: what is wrong"), and its fault in words. */
int lab_config_read(const char *path, const char *profile, lab_config *c, lab_message *m);
/* the name of the profile that is read for "", whole, to free (NULL: no memory) */
char *lab_config_default(void);
/* lab_config_read from the text of the file at path; NULL: there is no file */
int lab_config_read_text(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m);
/* The profiles in the file at path, in its order, into *out (to free); returns how many. When the file has no default
 * profile, "local" is the last of them: it is the one in use then. 0 when the file is broken. */
size_t lab_config_profiles(const char *path, lab_profile **out);
/* such a list freed, and copied (NULL: no memory) */
void lab_profiles_free(lab_profile *all, size_t count);
lab_profile *lab_profiles_copy(const lab_profile *all, size_t count);
/* Read a profile from the text of the file at path, as far as it goes: a key with a mistake is as one that is not
 * there (such a port is 0). Returns how many keys it has, or -1 when the file is not well-formed. */
int lab_config_read_loosely(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m);
/* Get the password of c's user into c->password, from where the profile says. 0 = it is there; 1 = there is none:
 * somebody must be asked; -1 = its command failed. *why says why, whole, the layer's words (to free; NULL when it is
 * there; what it had is freed). */
int lab_config_password(lab_config *c, char **why);

#endif /* LAB_CONFIG_H */
