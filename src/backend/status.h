/* status.h — what the backend knows and gives to the UI: the profiles there are, the one in use, its server (or this
 * computer), the connection to it, and what is there. */
#ifndef LAB_STATUS_H
#define LAB_STATUS_H

#include <stddef.h>

typedef enum lab_connection {
    LAB_CONNECTION_NONE = 0,   /* not connected */
    LAB_CONNECTION_CONNECTING, /* being made for the first time */
    LAB_CONNECTION_CONNECTED,
    LAB_CONNECTION_COUNT
} lab_connection;

/* why it is not connected */
typedef enum lab_failure {
    LAB_FAILURE_UNREACHED = 0,  /* no server was reached */
    LAB_FAILURE_ERROR,          /* the server answered with an error that is not about the login */
    LAB_FAILURE_NO_LOGIN,       /* there is no password, or the server and the profile want different logins */
    LAB_FAILURE_REFUSED,        /* the server refused the login */
    LAB_FAILURE_SAVED_PASSWORD, /* the same, with the password that is saved in the profile */
    LAB_FAILURE_SETTINGS,       /* the client configuration has a problem, or no such profile */
    LAB_FAILURE_COUNT
} lab_failure;

#define LAB_THIS_COMPUTER "this computer" /* the host of a local profile */

/* a profile of the client configuration */
typedef struct lab_profile {
    char name[64], host[256]; /* the host is "" when the profile has a mistake */
    int local;                /* it is this computer, not a server */
} lab_profile;

/* where models compute: a CPU or a GPU */
typedef struct lab_device {
    char name[16];              /* "cpu", "cuda" */
    char description[128];      /* "NVIDIA GeForce GTX 1660 Ti" */
    int ready;
    char reason[256];           /* why it is not ready */
    double total_mb, free_mb;   /* its own memory in MiB: 0 for a CPU; free: -1 when unknown */
    char compute_capability[8]; /* a GPU's, "7.5" */
} lab_device;

/* a limit in force for the user in the project, by its setting's name: "quota_mb" (the project's), "max_epochs", ... */
typedef struct lab_limit {
    char name[32];
    long long value;
} lab_limit;

typedef struct lab_project {
    char name[65], owner[65];
    int is_default;  /* the user's default project */
    long long usage; /* bytes stored; -1 when unknown */
} lab_project;

typedef struct lab_member {
    char user[65], role[16]; /* "reader", "trainer", "owner" */
} lab_member;

/* a model, a saved version of one (NAME@LABEL), or a dataset of a project */
typedef struct lab_stored {
    char name[200], owner[65];
    char kind[16];     /* where a model is kept: "server", "client"; the format of a dataset: "csv" */
    char made_by[32];  /* the job that made a model's version; "": none did */
    char path[256];    /* the file on the server that a dataset is, when it was not uploaded; "" */
    char sha256[65], labels[256]; /* a dataset's, as the server tells them; "": it has none */
    long long size;    /* in bytes */
    long long version; /* a model's; 0: a dataset */
    long long changed; /* when a model was changed, or a dataset made: seconds since 1970, as the next two */
    long long created;
    long long expires;    /* when it is deleted; 0: it stays */
    int goes_when_loaded; /* a model that the server deletes once it was downloaded, */
    int goes_when_used;   /* a dataset that it deletes once a job has trained on it */
    long long params;     /* a model's, as the next two */
    size_t versions;      /* how many saved versions it has: they follow it in lab_models */
    long long total;      /* its size with all of these */
    int is_version;       /* it is one of those (one whose model is not in the list is there as a model) */
    double loss, val;     /* that the job which made a version ended with; NAN: not known. (Only in lab_model.) */
} lab_stored;

/* a job of a project, whoever's it is */
typedef struct lab_project_job {
    char id[32], type[16], state[16], owner[65], model[128], dataset[128];
    int is_paused;     /* it waits, and does not start */
    long long created; /* seconds since 1970 */
} lab_project_job;

/* a setting in force in a project */
typedef struct lab_setting {
    char name[32];   /* "max_epochs", "model_retention", ... */
    char value[64];  /* a number, or for a retention its rule */
    char source[96]; /* what sets it: "system", "user:NAME" or "project:NAME" */
    char own[64];    /* the value that the project itself sets; "": it sets none */
} lab_setting;

#define LAB_MAX_SETTINGS 16

/* all that a server tells about one project */
typedef struct lab_details {
    char name[65];
    char error[1200]; /* why the server does not show it, and then nothing else is known; "": it does */
    char owner[65], role[32]; /* the role is the user's in it */
    int is_default;           /* the user's default project */
    long long created, usage; /* bytes stored; -1 when unknown */
    lab_member *members;
    lab_stored *models; /* by name; the versions of a model right after it */
    lab_stored *datasets;
    lab_project_job *jobs; /* the newest first */
    size_t member_count, model_count, dataset_count, job_count;
    lab_setting settings[LAB_MAX_SETTINGS];
    size_t setting_count;
} lab_details;

/* the models of the project in use */
typedef struct lab_models {
    char project[65];
    char error[1200]; /* why the server does not list them; "": it does */
    lab_stored *all;  /* by name; the versions of a model right after it */
    size_t count;
} lab_models;

/* something about a model, with its name */
typedef struct lab_fact {
    char name[24], value[1000];
} lab_fact;

typedef struct lab_layer {
    char description[200];
    long long params;
} lab_layer;

/* a job on a model, as `neuromz status MODEL` lists it */
typedef struct lab_model_job {
    char id[32], type[16], state[16], dataset[128];
    long long created; /* seconds since 1970 */
    char version[80];  /* the label of the version it saved, "@stage101"; "" */
    char stage[24];    /* its place in a plan, "2/5"; "" */
    double done;       /* the part of it that is done, 0 to 1 */
    double elapsed_s;  /* the time it has run */
    int is_paused;
    char after[32];    /* the job that it waits for; "" */
} lab_model_job;

/* all that a server tells about one model, or one version of it, in the project in use */
typedef struct lab_model {
    char name[130];
    char error[1200]; /* why the server does not show it, and then nothing else is known; "": it does */
    lab_stored about;
    char told[800];        /* the settings as the server sums them up: the same while they are; "": to read again */
    lab_fact *facts;       /* what it is: its input, its vocabulary, ... */
    lab_layer *layers;
    lab_fact *settings;    /* every one that `neuromz set` changes, by the name it has there */
    lab_stored *versions;  /* the newest first; none for a version */
    lab_model_job *jobs;   /* the newest first */
    size_t fact_count, layer_count, setting_count, version_count, job_count;
} lab_model;

/* a job of the user's that runs: the figures that the neuromz program's `jobs wait` shows */
typedef struct lab_job {
    char id[32], model[128];
    char phase[64];             /* what it is at: "training 45%", "saving", "rows 30/100 30%"; "" between two */
    double done;                /* the part of it that is done, 0 to 1 */
    long long epoch, epochs;    /* the epoch that runs, from 1; 0 for a job that does not train */
    long long stage, stages;    /* its place in a plan, from 1; 0: it is in none */
    double loss, val;           /* of its last epoch; NAN: not known */
    double last_val;            /* the validation loss that the plan's stage before it ended with; NAN: not known */
    double left_s, plan_left_s; /* the time left for it, and for its plan; -1: not known */
} lab_job;

#define LAB_MAX_DEVICES 4
#define LAB_MAX_LIMITS 8

typedef struct lab_status {
    lab_connection connection;
    lab_failure failure;             /* why it is not connected, when it is not */
    char error[1200];                /* the same in words ("": no failure) */
    unsigned long long last_checked; /* the end of the last check, however it went, in lab_clock's time; 0: none yet */
    unsigned long long retry_ms;     /* not connected: how often it is tried again; 0: only when asked */
    int ask_password;                /* the user must give the password now: there is none, or it was refused */

    lab_profile *profiles; /* all of them, in the file's order; none when the file could not be read */
    size_t profile_count;
    char profile[64]; /* the one in use */
    char host[256];   /* LAB_THIS_COMPUTER for a local profile; "" when the config could not be read */
    int local;        /* the profile is this computer, not a server */

    /* The rest is known from the first connection on, new with each check, and stays when the connection is lost. */
    char user[65], role[32], role_project[65]; /* the role is the user's in that project; "" for a local profile */
    char signed_in[32];                        /* how: "token", "password", "none" */
    int is_admin;    /* the user is an admin of the server */
    int may_train;   /* the login may do more than read */
    int has_users;   /* the server has users and projects of theirs (not one with only a file of tokens) */
    char server[64], version[32];              /* the server's program */
    long long uptime_s;
    long long storage_used; /* bytes the user has stored there */
    long long quota_mb;     /* the most, in MiB; 0: no quota; -1: not known (an older server) */
    lab_limit limits[LAB_MAX_LIMITS];
    size_t limit_count;
    lab_device devices[LAB_MAX_DEVICES];
    size_t device_count;
    char default_device[16];
    lab_project *projects; /* those the user can see */
    size_t project_count;
    size_t running; /* how many jobs of the user's run in the project */
    lab_job job;    /* the first of them, if any */
    lab_details *details; /* of the project that lab_backend_open_project named; NULL: none, or not known yet */
    lab_models *models;   /* while lab_backend_open_models wants them; NULL: not known yet */
    lab_model *model;     /* the one that it named; NULL: none, or not known yet */
    char loaded[130];     /* the model that is loaded: the one to work with; "": none */
} lab_status;

#endif /* LAB_STATUS_H */
