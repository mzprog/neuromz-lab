/* config.h — the client configuration, read as the neuromz program reads it (config.c). Lab never writes it. */
#ifndef LAB_CONFIG_H
#define LAB_CONFIG_H

#include "status.h"

#include <stddef.h>

/* a profile, with the preferences in force for it */
typedef struct lab_config {
    char profile[64]; /* its name; "local" when the file has no default profile, or there is no file */
    int local;        /* this computer; else the server at: */
    char host[256];
    int port;
    char token[512];                               /* a login with a token, or: */
    char user[65];                                 /* ... with this user's password, which comes from: */
    char password_command[512], password_env[64];  /* what a command prints, or a variable */
    char project[65];                              /* the project to work in ("": the user's default) */
    char save[8];                                  /* "server", "client" or "" */
    char cpu_kernels[16], gpu_driver[16];          /* "": the library's default */
    char cudnn_path[1024], cuda_module[1024];      /* "": where the library looks for them */
    char compress[8], compress_level[8];           /* uploads: "yes" or "no"; "1".."19"; "": the default */
} lab_config;

/* where it is: NEUROMZ_CLIENT_CONFIG, or the system's place for it */
void lab_config_path(char *out, size_t n);
/* Read a profile from the file at path, as the program's --profile NAME ("": the default one). "local" is always
 * there. 0 = read (no file: this computer); -1 = it is not there, or broken: err says why as the program does
 * ("PATH:LINE: what is wrong"). */
int lab_config_read(const char *path, const char *profile, lab_config *c, char *err, size_t errn);
/* The profiles in the file at path, in its order, into *out (to free); returns how many. When the file has no default
 * profile, "local" is the last of them: it is the one in use then. 0 when the file is broken. */
size_t lab_config_profiles(const char *path, lab_profile **out);
/* The password of c's user. 0 = got it; -1 = err says why not. */
int lab_config_password(const lab_config *c, char *out, size_t n, char *err, size_t errn);

#endif /* LAB_CONFIG_H */
