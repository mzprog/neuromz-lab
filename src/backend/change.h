/* change.h — what is changed on a server: each kind is a command of the neuromz program. */
#ifndef LAB_CHANGE_H
#define LAB_CHANGE_H

typedef enum lab_change_kind {
    LAB_CHANGE_CREATE = 0, /* project create NAME [--owner VALUE] */
    LAB_CHANGE_USE,        /* project use NAME; NAME "" is `project use -`, the user's default project */
    LAB_CHANGE_DELETE,     /* project delete NAME [--force: flag] */
    LAB_CHANGE_DESCRIBE,   /* (round 6a, project-info) project set NAME --description VALUE ("" takes it away) */
    LAB_CHANGE_GRANT,      /* grant OTHER VALUE --project NAME: the user, the role */
    LAB_CHANGE_REVOKE,     /* revoke OTHER --project NAME */
    LAB_CHANGE_LIMIT,      /* settings set OTHER VALUE --project NAME, as also `quota set` and `retention set` */

    /* the models of a project; NAME may be a saved version, NAME@LABEL, where it says so */
    LAB_CHANGE_LOAD,        /* load NAME (or a version): it becomes the loaded model */
    LAB_CHANGE_UNLOAD,      /* clear: none is loaded */
    LAB_CHANGE_COPY,        /* models copy NAME (or a version) OTHER [--overwrite: flag] */
    LAB_CHANGE_RENAME,      /* models rename NAME OTHER */
    LAB_CHANGE_GROW,        /* models grow NAME (or, with OTHER, a version) --add NUMBER [--as OTHER] */
    LAB_CHANGE_REINIT,      /* -m NAME reinit [NUMBER]: the seed; -1: a random one */
    LAB_CHANGE_SET,         /* -m NAME set OTHER VALUE */
    /* The deletes (round 5e): NAME is one or more names, one in each line; flag: --dry-run, a preview that deletes
     * nothing; else --yes (Lab has asked in its own dialog). What they list or delete comes in the status:
     * lab_deletion. */
    LAB_CHANGE_DELETE_MODEL, /* models delete NAME... (with its versions; or a version alone) */
    LAB_CHANGE_DELETE_LATEST, /* models delete --latest NAME... */

    /* its datasets */
    LAB_CHANGE_DELETE_DATASET, /* datasets delete NAME... (a name may be the start of names, with * after it) */
    LAB_CHANGE_DELETE_DATA,    /* datasets delete -m NAME...: the datasets that trained the models of these names */
    LAB_CHANGE_TRUNCATE,       /* datasets truncate: all of them (no NAME) */
    LAB_CHANGE_DERIVE,         /* datasets derive OTHER --from NAME --columns-file VALUE */

    /* its jobs: NAME is the id of one */
    LAB_CHANGE_CANCEL,     /* jobs cancel NAME */
    LAB_CHANGE_RETRY,      /* jobs retry NAME */
    LAB_CHANGE_DELETE_JOB, /* jobs delete NAME */
    LAB_CHANGE_PAUSE,      /* jobs pause NAME */
    LAB_CHANGE_RESUME,     /* jobs resume NAME */
    LAB_CHANGE_MOVE,       /* jobs move NAME --before OTHER, or (OTHER "") --first */
    LAB_CHANGE_PRUNE,      /* jobs prune [--tag NAME] [--model OTHER] [--state VALUE] [--older-than NUMBER: seconds,
                              when it is not 0] [--dry-run: flag], and with the project LAB_ALL_PROJECTS
                              --all-projects; the status has what became of it: lab_pruned */

    /* the batches of its queue */
    LAB_CHANGE_CREATE_BATCH, /* batch create [NAME] [--jobs NUMBER, when it is not 0]; the status has its id: made */
    LAB_CHANGE_CANCEL_BATCH, /* batch cancel NAME: the id, as in the next */
    LAB_CHANGE_DELETE_BATCH, /* batch delete NAME */
    LAB_CHANGE_PAUSE_BATCH,  /* (round 6a, batch-pause) batch pause NAME: its jobs that wait; the one that runs ends */
    LAB_CHANGE_RESUME_BATCH, /* batch resume NAME */

    /* the server itself */
    LAB_CHANGE_CREATE_USER,  /* user create NAME [--admin: flag], with the password VALUE; "": --no-password */
    LAB_CHANGE_PASSWORD,     /* user passwd NAME, with the password VALUE; NAME "": oneself */
    LAB_CHANGE_DELETE_USER,  /* user delete NAME */
    LAB_CHANGE_USER_LIMIT,   /* settings set OTHER VALUE --user NAME, as also `user quota` */
    LAB_CHANGE_CREATE_TOKEN, /* token create NAME --user OTHER --scope VALUE [--expires-hours NUMBER, when it is not
                                0]; the status has the token once: secret */
    LAB_CHANGE_DELETE_TOKEN, /* token delete NAME --user USER, where the name is USER/NAME */
    LAB_CHANGE_RELEASE,      /* release; the status has what became of it: lab_released */

    /* (round 6d) the collections of a project (capability collections), or here the files NAME.nmzc: NAME is then the
     * path of one, and OTHER the model's file */
    LAB_CHANGE_CREATE_COLLECTION, /* collections create NAME, made by the model OTHER (-m) */
    LAB_CHANGE_ADD_TEXT,          /* collections add NAME VALUE: one text (its escapes, \n and \\, read as the
                                     program reads them) */
    LAB_CHANGE_REMOVE_ITEMS,      /* collections remove NAME ID...: the ids in VALUE, with spaces or commas; or (VALUE
                                     "") --source OTHER: every item of that file */
    LAB_CHANGE_DELETE_COLLECTION, /* collections delete NAME... (one in each line), --dry-run or --yes as the deletes
                                     above: lab_deletion */
    LAB_CHANGE_COUNT
} lab_change_kind;

#define LAB_ALL_PROJECTS "*" /* (no name) */

/* one of the deletes that come with a lab_deletion: of models, versions and datasets (changes.c) */
int lab_change_deletes(lab_change_kind kind);

typedef struct lab_change {
    lab_change_kind kind;
    const char *name;         /* the project, the model, the dataset or the job */
    const char *other, *value; /* what the kind says (NULL is "") */
    long long number;
    int flag;
    /* where the model, the dataset or the jobs are; "" (or NULL): in the project in use. On this computer the folder of
     * the model's file: OTHER is the path of a file then, and with a NUMBER a copy has no optimizer's state. */
    const char *project;
} lab_change;

#endif /* LAB_CHANGE_H */
