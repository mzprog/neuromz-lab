/* modelforms.h — the dialogs that ask for something to do with a model, wherever it is shown (modelforms.c). */
#ifndef LAB_MODELFORMS_H
#define LAB_MODELFORMS_H

#include "backend/status.h"

struct lab_app;

/* what can be done with a model */
typedef enum lab_model_action {
    LAB_MODEL_LOAD = 0,
    LAB_MODEL_UNLOAD,
    LAB_MODEL_RUN,
    LAB_MODEL_TRAIN,
    LAB_MODEL_COPY,
    LAB_MODEL_GROW,
    LAB_MODEL_RENAME,
    LAB_MODEL_REINIT,
    LAB_MODEL_DOWNLOAD,
    LAB_MODEL_DELETE_DATA, /* (round 5e) the datasets that trained it: `datasets delete -m MODEL` */
    LAB_MODEL_DELETE_LATEST,
    LAB_MODEL_DELETE,
    LAB_MODEL_ACTION_COUNT
} lab_model_action;

/* the model that a dialog is about; it must stay for as long as that is open */
typedef struct lab_model_target {
    struct lab_app *app;
    int is_file;          /* it is one of this computer, and */
    const char *project;  /* this is its folder; else its project, "": the one in use */
    const char *name;     /* (both held, lab_hold, and whole: round 5c had project[1024], name[256]) */
    int may_change;       /* the user may: then it can grow in place */
    int goes_when_loaded; /* the server deletes it once it was downloaded */
    void (*done)(void *user, const char *text); /* it went well, and `text` says so; the dialog closes then */
    void *user;

    lab_model_action action; /* what is done */
    const char *other;       /* the name that this gives, or the path of the new file: held, whole (other[1024]) */
    const char *path;        /* the file of the last download: held (lab_hold), whole */
    int is_measured;         /* what follows is known, from the model's structure: */
    long long params;        /* its parameters now, */
    long long grow_params;   /* and what one more block adds; 0: it has none */
    struct lab_model *measured; /* the model read for that (its structure: the library grows it); NULL */
} lab_model_target;

/* Free what the last dialog kept, and let go of its texts. */
void lab_model_target_free(lab_model_target *x);

/* Open the dialog of an action that asks for something: copy, grow, rename, reinit, download. */
void lab_model_form_open(lab_model_target *x, lab_model_action a);

#endif /* LAB_MODELFORMS_H */
