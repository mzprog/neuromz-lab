/* platform.h — what differs between systems (platform.c). Names and paths are UTF-8. */
#ifndef LAB_PLATFORM_H
#define LAB_PLATFORM_H

#include <stddef.h>
#include <stdio.h>

/* the client configuration when NEUROMZ_CLIENT_CONFIG is not set: %APPDATA%\NeuroMZ\client.conf,
 * $XDG_CONFIG_HOME/neuromz/client.conf or ~/.config/neuromz/client.conf */
void lab_platform_config_path(char *out, size_t n);
/* the name this computer's user logged in with; "" when unknown */
void lab_platform_user(char *out, size_t n);
/* 1 when others may read or write the file (*mode: its permission bits); always 0 on Windows, where the folder
 * decides */
int lab_platform_open_to_others(const char *path, unsigned *mode);
/* Give the file this text, whole or not at all; its owner and a link to it stay as they are, and so does who may read
 * it, unless it shall be private: then only the user may, as with a new file. 0 = ok; -1 = SDL_GetError says why. */
int lab_platform_replace_file(const char *path, const char *text, int is_private);
/* Write a new file that only the user may read, in the system's folder for temporary ones; its path into `path`.
 * 0 = ok; -1 = SDL_GetError says why. */
int lab_platform_temporary_file(const void *data, size_t size, char *path, size_t n);
/* Open it as fopen does. */
FILE *lab_platform_open(const char *path, const char *mode);
/* The file that a path of the neuromz program names: `~/` at its start is the home folder, and another one that does
 * not start at a root starts in `folder` ("": where Lab runs). */
void lab_platform_resolve(const char *path, const char *folder, char *out, size_t n);
/* Run a command in the system's shell and take the first line it prints. 0 = it ended well. */
int lab_platform_command_line(const char *command, char *out, size_t n);
/* Run one to its end, and take all that it prints into *said, to free (NULL: there is no memory for it). Returns the
 * code that it ended with; -1 = it could not run. */
int lab_platform_run(const char *command, char **said);

#endif /* LAB_PLATFORM_H */
