/* presetforms.h — what the New model page does with presets, as `preset save`, `preset delete` and `preset restore` of
 * the neuromz program (presetforms.c). */
#ifndef LAB_PRESETFORMS_H
#define LAB_PRESETFORMS_H

#include "backend/command.h"
#include "backend/presets.h"
#include "form.h"

struct lab_app;

typedef struct lab_presetforms {
    struct lab_app *app;
    /* The presets are others now: `chosen` is the one to choose, "" for none, and `text` says what was done. */
    void (*done)(void *user, const char *chosen, const char *text);
    void *user;

    lab_command command; /* what a new one keeps */
    char *name;          /* the one to delete, whole (round 5c: name[65]) */
} lab_presetforms;

/* Open the dialog that keeps the command (a copy of it) as a preset; `name` stands in it at first. */
void lab_preset_save_open(lab_presetforms *x, const lab_command *command, const char *name);
void lab_preset_restore_open(lab_presetforms *x);
/* Ask, and delete it. */
void lab_preset_ask_delete(lab_presetforms *x, const char *name);
void lab_presetforms_free(lab_presetforms *x);

#endif /* LAB_PRESETFORMS_H */
