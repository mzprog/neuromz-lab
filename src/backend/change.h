/* change.h — what is changed on a server: each kind is a command of the neuromz program. */
#ifndef LAB_CHANGE_H
#define LAB_CHANGE_H

typedef enum lab_change_kind {
    LAB_CHANGE_CREATE = 0, /* project create NAME [--owner VALUE] */
    LAB_CHANGE_USE,        /* project use NAME; NAME "" is `project use -`, the user's default project */
    LAB_CHANGE_DELETE,     /* project delete NAME [--force: flag] */
    LAB_CHANGE_GRANT,      /* grant OTHER VALUE --project NAME: the user, the role */
    LAB_CHANGE_REVOKE,     /* revoke OTHER --project NAME */
    LAB_CHANGE_LIMIT,      /* settings set OTHER VALUE --project NAME, as also `quota set` and `retention set` */

    /* the models of the project in use; NAME may be a saved version, NAME@LABEL, where it says so */
    LAB_CHANGE_LOAD,        /* load NAME (or a version): it becomes the loaded model */
    LAB_CHANGE_UNLOAD,      /* clear: none is loaded */
    LAB_CHANGE_COPY,        /* models copy NAME (or a version) OTHER [--overwrite: flag] */
    LAB_CHANGE_RENAME,      /* models rename NAME OTHER */
    LAB_CHANGE_GROW,        /* models grow NAME (or, with OTHER, a version) --add NUMBER [--as OTHER] */
    LAB_CHANGE_REINIT,      /* -m NAME reinit [NUMBER]: the seed; -1: a random one */
    LAB_CHANGE_SET,         /* -m NAME set OTHER VALUE */
    LAB_CHANGE_DELETE_MODEL, /* models delete NAME (with its versions; or a version alone) */
    LAB_CHANGE_DELETE_LATEST, /* models delete --latest NAME */
    LAB_CHANGE_COUNT
} lab_change_kind;

typedef struct lab_change {
    lab_change_kind kind;
    const char *name;         /* the project, or the model */
    const char *other, *value; /* what the kind says (NULL is "") */
    long long number;
    int flag;
} lab_change;

#endif /* LAB_CHANGE_H */
