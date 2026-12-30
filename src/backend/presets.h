/* presets.h — the presets of the neuromz program (`new --preset NAME`): files with arguments of `new`, in the folder
 * `presets` beside client.conf (presets.c). */
#ifndef LAB_PRESETS_H
#define LAB_PRESETS_H

#include "command.h"

typedef struct lab_preset {
    char *name;    /* whole, of any length (round 5c: name[65]) */
    char *summary; /* the first line of its comments: what it is for; "" (whole; round 5c: summary[300]) */
    int is_edited; /* the user's copy of one that comes with NeuroMZ, which has another version now */
} lab_preset;

/* the name of the i-th one that comes with NeuroMZ (the program's); NULL after the last */
const char *lab_presets_shipped(size_t i);

/* Before the presets are used, as the neuromz program: those that come with NeuroMZ are written, if they never were;
 * and one that the user did not edit is brought up to date. 0 = ok; -1 = *err says why not, whole, to
 * free (what it had is freed; NULL: no memory to say it). */
int lab_presets_prepare(char **err);
/* All of them by name into *out, to free with lab_presets_free. */
size_t lab_presets_list(lab_preset **out);
void lab_presets_free(lab_preset *all, size_t count);
/* Add its arguments to c. 0 = ok; -1 = there is no such file. */
int lab_presets_read(const char *name, lab_command *c);

/* `preset save NAME ARGS...`, also in the place of one; `preset delete NAME`; `preset restore [NAME]` ("": all that
 * come with NeuroMZ), *count: how many. 0 = ok; -1 = *err says why not, whole, to
 * free (what it had is freed; NULL: no memory to say it). */
int lab_presets_save(const char *name, const lab_command *c, char **err);
int lab_presets_delete(const char *name, char **err);
int lab_presets_restore(const char *name, int *count, char **err);

#endif /* LAB_PRESETS_H */
