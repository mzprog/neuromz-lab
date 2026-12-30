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
 * it, unless it shall be private: then only the user may, as with a new file. 0 = ok; -1 = SDL_GetError says why, in
 * the words of lab_platform_why. */
int lab_platform_replace_file(const char *path, const char *text, int is_private);
/* Write a new file that only the user may read, in the system's folder for temporary ones; its path into `path`.
 * 0 = ok; -1 = SDL_GetError says why, in the words of lab_platform_why. */
int lab_platform_temporary_file(const void *data, size_t size, char *path, size_t n);
/* Open it as fopen does. */
FILE *lab_platform_open(const char *path, const char *mode);
/* The file that a path of the neuromz program names: `~/` at its start is the home folder, and another one that does
 * not start at a root starts in `folder` (NULL or "": where Lab runs). Whole (a path has any length), to free; NULL:
 * there is no memory for it. */
char *lab_platform_resolve(const char *path, const char *folder);
/* Why the last call on a file failed, in Lab's own plain words: "the disk is full". lab_platform_clear_why() before
 * that call, so that what is known of an earlier one does not count. */
const char *lab_platform_why(void);
void lab_platform_clear_why(void);
/* Run a command in the system's shell and take the first line it prints. 0 = it ended well. */
int lab_platform_command_line(const char *command, char *out, size_t n);

#endif /* LAB_PLATFORM_H */
