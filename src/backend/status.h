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

/* a model or a dataset of a project */
typedef struct lab_stored {
    char name[200], owner[65];
    char kind[16];     /* where a model is kept: "server", "client"; the format of a dataset: "csv" */
    char made_by[32];  /* the job that made a model's version; "": none did */
    char path[256];    /* the file on the server that a dataset is, when it was not uploaded; "" */
    long long size;    /* in bytes */
    long long version; /* a model's; 0: a dataset */
    long long changed; /* when a model was changed, or a dataset made: seconds since 1970, as the next */
    long long expires; /* when it is deleted; 0: it stays */
} lab_stored;

/* a job of a project, whoever's it is */
typedef struct lab_project_job {
    char id[32], type[16], state[16], model[128], dataset[128];
} lab_project_job;

/* a setting in force in a project */
typedef struct lab_setting {
    char name[32];   /* "max_epochs", "model_retention", ... */
    char value[64];  /* a number, or for a retention its rule */
    char source[96]; /* what sets it: "system", "user:NAME" or "project:NAME" */
} lab_setting;

#define LAB_NEWEST_JOBS 10
#define LAB_MAX_SETTINGS 16

/* all that a server tells about one project */
typedef struct lab_details {
    char name[65];
    char error[1200]; /* why the server does not show it, and then nothing else is known; "": it does */
    char owner[65], role[32]; /* the role is the user's in it */
    int is_default;           /* the user's default project */
    long long created, usage; /* bytes stored; -1 when unknown */
    lab_member *members;
    lab_stored *models, *datasets;
    size_t member_count, model_count, dataset_count;
    lab_project_job jobs[LAB_NEWEST_JOBS]; /* the newest first */
    size_t shown_jobs;
    long long job_count, batch_count; /* all of them */
    lab_setting settings[LAB_MAX_SETTINGS];
    size_t setting_count;
} lab_details;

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
} lab_status;

#endif /* LAB_STATUS_H */
