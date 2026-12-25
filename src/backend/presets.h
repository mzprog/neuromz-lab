/* presets.h — the presets of the neuromz program (`new --preset NAME`): files with arguments of `new`, in the folder
 * `presets` beside client.conf (presets.c). */
#ifndef LAB_PRESETS_H
#define LAB_PRESETS_H

#include "command.h"

typedef struct lab_preset {
    char name[65];
    char summary[200]; /* the first line of its comments: what it is for; "" */
} lab_preset;

/* All of them by name into *out, to free. (The program writes its own there when it is first asked for one.) */
size_t lab_presets_list(lab_preset **out);
/* Add its arguments to c. 0 = ok; -1 = there is no such file. */
int lab_presets_read(const char *name, lab_command *c);

#endif /* LAB_PRESETS_H */
