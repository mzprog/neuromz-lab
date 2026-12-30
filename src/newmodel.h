/* newmodel.h — the New model page: a form for all that `new` of the neuromz program takes, the same command under it,
 * and a button that makes the model (newmodel.c). */
#ifndef LAB_NEWMODEL_H
#define LAB_NEWMODEL_H

#include "backend/check.h"
#include "backend/presets.h"
#include "backend/status.h"
#include "commandbox.h"
#include "entry.h"
#include "layerform.h"
#include "presetforms.h"
#include "spec.h"

struct lab_app;

typedef struct lab_newmodel {
    struct lab_app *app;
    lab_spec spec;
    nodis_node *back;
    nodis_node *scroll;
    lab_entry kind, preset, name, folder, size, image, first; /* the first card */
    lab_entry overwrite;
    lab_choice *presets;     /* those there are, for their dropdown, NULL after the last (the names are in all_presets);
                                NULL: none yet */
    lab_field preset_field;  /* the dropdown's, which has them */
    lab_preset *all_presets;
    size_t preset_count;
    nodis_node *save_preset, *restore_presets, *delete_preset; /* in the head; the last while one is chosen */
    nodis_node *about_preset;   /* what the chosen one is for, or what was done with one */
    lab_presetforms forms;
    lab_layerform layers;
    lab_card vocabulary, writing;
    nodis_node *training; /* a section that opens */
    lab_entry options[LAB_OPTION_COUNT];

    lab_command_box command;
    nodis_node *busy, *outcome; /* what the checks say, */
    nodis_node *create;         /* and the button, while the user may make a model */

    const char *profile; /* held (lab_hold; round 5c: profile[64]) */
    int is_local;
    int is_known;               /* it is known whether the model can be made: */
    lab_checked checked;        /* so (its settings are not kept) */
    uint64_t timer;             /* until the next check; 0: none waits */
    int is_creating;
    char *created_in;           /* the folder that it is made in, whole (round 5c: char[1024]); NULL: "" */
    int is_changed;             /* the form is another one since then */
} lab_newmodel;

void lab_newmodel_build(lab_newmodel *p, struct lab_app *app, nodis_node *page, const nodis_theme *t);
/* Free what is not in the tree now: before the window. */
void lab_newmodel_free(lab_newmodel *p);
void lab_newmodel_show(lab_newmodel *p, const lab_status *s);
/* The page comes to the front. */
void lab_newmodel_open(lab_newmodel *p);

#endif /* LAB_NEWMODEL_H */
