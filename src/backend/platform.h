/* platform.h — what differs between systems (platform.c). Names and paths are UTF-8. */
#ifndef LAB_PLATFORM_H
#define LAB_PLATFORM_H

#include <stddef.h>

/* the client configuration when NEUROMZ_CLIENT_CONFIG is not set: %APPDATA%\NeuroMZ\client.conf,
 * $XDG_CONFIG_HOME/neuromz/client.conf or ~/.config/neuromz/client.conf */
void lab_platform_config_path(char *out, size_t n);
/* the name this computer's user logged in with; "" when unknown */
void lab_platform_user(char *out, size_t n);
/* 1 when others may read or write the file (*mode: its permission bits); always 0 on Windows, where the folder
 * decides */
int lab_platform_open_to_others(const char *path, unsigned *mode);
/* Run a command in the system's shell and take the first line it prints. 0 = it ended well. */
int lab_platform_command_line(const char *command, char *out, size_t n);

#endif /* LAB_PLATFORM_H */
