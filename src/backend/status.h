/* status.h — what the backend knows and gives to the UI: the profiles there are, the one in use, its server (or this
 * computer), the connection to it, and what is there. */
#ifndef LAB_STATUS_H
#define LAB_STATUS_H

#include <stddef.h>
#include <stdint.h>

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

/* Room for a name, whole: a model's, a dataset's, a project's, a user's, a token's, a version's (MODEL@LABEL). Lab has
 * no bound of its own for one: this is the server's. A name becomes a file name there (PROTOCOL.md §2), and a server
 * refuses one longer than its file system takes (invalid_name, 255 bytes at most: a name has only A-Z a-z 0-9 . _ -,
 * one byte each); a model of this computer is a file too. Until round 5c Lab kept 64 of them, or 128, 129 or 199. */
#define LAB_NAME_SIZE 256

/* a profile of the client configuration */
typedef struct lab_profile {
    const char *name; /* whole, held (lab_hold): a profile's name has any length (round 5c: 63 bytes, the command
                       * layer's room then; a longer one was refused) */
    char host[256];   /* "" when the profile has a mistake (a DNS name is 253 bytes at most) */
    int local;        /* it is this computer, not a server */
} lab_profile;

/* where models compute: a CPU or a GPU */
typedef struct lab_device {
    char name[16];              /* "cpu", "cuda" */
    char *description;          /* "NVIDIA GeForce GTX 1660 Ti"; never NULL, as the next one */
    int ready;
    char *reason;               /* why it is not ready, as the server says it */
    double total_mb, free_mb;   /* its own memory in MiB: 0 for a CPU; free: -1 when unknown */
    char compute_capability[8]; /* a GPU's, "7.5" */
} lab_device;

/* a limit in force for the user in the project, by its setting's name: "quota_mb" (the project's), "max_epochs", ... */
typedef struct lab_limit {
    char name[32];
    long long value;
} lab_limit;

/* (round 6a) what a project's storage is of: models (with the client models), datasets, and the rest (jobs, uploads,
 * imports); is_known 0: an older server does not say it (project-info) */
typedef struct lab_usage {
    int is_known;
    long long models, datasets, rest;
    int has_collections;  /* (round 6d) the server says the collections' part (a server before them does not) */
    long long collections; /* (their files and indexes; not among the datasets) */
} lab_usage;

typedef struct lab_project {
    char name[LAB_NAME_SIZE], owner[LAB_NAME_SIZE];
    char role[16];   /* the user's there, as the server decides it: "" for none */
    int is_default;  /* the user's default project */
    long long usage; /* bytes stored; -1 when unknown */
    lab_usage detail;     /* (round 6a) */
    const char *description; /* (round 6a) whole, held (lab_hold) by each copy (lab_projects_copy); NULL or "": none */
    long long last_used;  /* (round 6a) seconds since 1970; 0: never, or not known */
} lab_project;

/* copies of them that hold their descriptions; NULL: no memory */
lab_project *lab_projects_copy_all(const lab_project *all, size_t count);
/* they are freed, with what they hold */
void lab_projects_free_all(lab_project *all, size_t count);

typedef struct lab_member {
    char user[LAB_NAME_SIZE], role[16]; /* "reader", "trainer", "owner" */
} lab_member;

/* a model, a saved version of one (NAME@LABEL), or a dataset of a project */
typedef struct lab_stored {
    char name[LAB_NAME_SIZE], owner[LAB_NAME_SIZE];
    char kind[16];     /* where a model is kept: "server", "client"; the format of a dataset: "csv" */
    char made_by[32];  /* the job that made a model's version; "": none did */
    char *path;        /* the file on the server that a dataset is, when it was not uploaded, whole; NULL: none (a
                          model has none: lab_stored is copied as it is, but a dataset's path with it) */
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
    int is_weights_only;  /* (round 5e) an older version that the server keeps without its optimizer's state */
    long long parts, parts_size; /* (round 5e) a dataset's parts on the server's disk (NAME.p01 ...), and their bytes */
    char model_kind[24];  /* (round 6a) what a model is, as `models list` says it: "text", "image", ...; "": not known */
    long long context;    /* (round 6a) the tokens that a text model reads at once; 0: none, or not known */
} lab_stored;


/* a job, whoever's it is, as the lists of jobs tell it */
typedef struct lab_job {
    char id[32], type[16], state[16], owner[LAB_NAME_SIZE], model[LAB_NAME_SIZE], dataset[LAB_NAME_SIZE];
    char batch[32];            /* what it was asked for in, together with others: the stages of a plan; "" */
    char version[2 * LAB_NAME_SIZE]; /* the version it saved, whole: "xor@stage101" (round 6a; till then the label,
                                      * "@stage101"); "" */
    char after[32];            /* the job that it waits for; "" */
    long long created, started, finished; /* seconds since 1970; 0: not yet */
    long long stage, stages;   /* its place in a plan, from 1; 0: it is in none */
    double done;               /* the part of it that is done, 0 to 1 */
    double elapsed_s, setup_s; /* the time it has run, and that before, for reading the model and the data */
    double loss, val;          /* that it ended with; NAN: not known */
    long long place;           /* in the project's queue while it waits, from 1; 0: it does not, or it is not known */
    int is_paused;             /* it waits, and does not start */
    int is_waiting;            /* it waits for something else than its turn */
    int is_gone;               /* the model it was on is deleted: it is not the one that has this name now */
    char project[LAB_NAME_SIZE];          /* where it is, */
    char role[16];             /* and the user's role there, in a list of all projects; "" in the others */
    const char *tags; /* that it was asked for with, "a,b,c" (a tag is a name: it has no comma), held (lab_hold): any
                       * number, of any length; NULL or "": none */
} lab_job;

/* A copy of a job holds its tags again (lab_job_hold), and each copy lets go of them when it goes (lab_job_let_go). */
void lab_job_hold(lab_job *j);
void lab_job_let_go(lab_job *j);
/* a copy of count of them; NULL: no memory */
lab_job *lab_jobs_copy_all(const lab_job *all, size_t count);
/* they are freed, with what they hold */
void lab_jobs_free_all(lab_job *all, size_t count);

/* a batch of the queue: jobs that belong together */
typedef struct lab_batch {
    char id[32], state[16], owner[LAB_NAME_SIZE];
    const char *label;         /* what the user calls it, whole (held: lab_hold, by each copy); NULL or "": none (round
                                * 5c kept 128 bytes, as a server before 2.3 took) */
    long long created;         /* seconds since 1970 */
    long long jobs, finished;  /* how many are in it, and have ended */
    long long expected;        /* how many it was made for; 0: that was not said */
    long long held;            /* those that wait for room in the queue */
    long long paused;          /* (round 6a, batch-pause) those that wait, and are paused */
    long long done, total;     /* mini-batches, */
    int is_open;               /* and more: jobs that have not started have an unknown number of them */
} lab_batch;

/* a setting in force in a project */
typedef struct lab_setting {
    char name[32];   /* "max_epochs", "model_retention", ... */
    char value[64];  /* a number, or for a retention its rule */
    char source[96]; /* what sets it: "system", "user:NAME" or "project:NAME" */
    char own[64];    /* the value that the project itself sets; "": it sets none */
} lab_setting;

/* all that a server tells about one project */
typedef struct lab_details {
    char name[LAB_NAME_SIZE];
    char *error; /* why the server does not show it, and then nothing else is known; NULL: it does */
    char owner[LAB_NAME_SIZE], role[32]; /* the role is the user's in it */
    int is_default;           /* the user's default project */
    long long created, usage; /* bytes stored; -1 when unknown */
    lab_usage detail;         /* (round 6a, as the next two: lab_project's) */
    const char *description;  /* held by each copy */
    long long last_used;
    lab_member *members;
    lab_stored *models; /* by name; the versions of a model right after it */
    lab_stored *datasets;
    lab_job *jobs;         /* the newest first */
    const lab_batch *batches; /* (these are only on the pages that show them, and not this one's to free) */
    const struct lab_user *users;
    const struct lab_token *tokens;
    const struct lab_kept *kept;
    const lab_project *projects; /* (only on the Projects page: the status's) */
    size_t member_count, model_count, dataset_count, job_count, batch_count, user_count, token_count, kept_count;
    size_t project_count;
    lab_setting *settings;
    size_t setting_count;
} lab_details;

/* the models of the project in use */
typedef struct lab_models {
    char project[LAB_NAME_SIZE];
    char *error;      /* why the server does not list them; NULL: it does */
    lab_stored *all;  /* by name; the versions of a model right after it */
    size_t count;
} lab_models;

/* something about a model, with its name: both whole, never NULL */
typedef struct lab_fact {
    char *name, *value;
} lab_fact;

typedef struct lab_layer {
    char *description; /* whole, never NULL */
    long long params;
} lab_layer;

/* what a training or a run asks of a model, for what it may be given */
typedef struct lab_traits {
    int is_sequence, is_diffusion;
    int reads_images, draws_images; /* (a diffusion model does both) */
    int can_denoise;                /* the image that it makes has the shape of the one that it reads */
    int writes_text, has_normalization;
    int64_t inputs, outputs;        /* the numbers of a sample; 0: as many as a text has */
    int writes_items, has_tokens;   /* a text model: names, one in each line; it reads tokens, not characters */
    int can_chat;                   /* it keeps how a chat's turns begin */
    int tells_classes;              /* its outputs are how likely each class is */
    int names_classes;              /* each of its outputs has the name of a class */
    int64_t length, context;        /* that it writes by itself, and that it sees at once; 0: none is set */
    int has_units;                  /* its text is of units that have names: characters, or tokens; */
    int has_gates, has_attention, is_recurrent, has_filters; /* and what is in its layers */
} lab_traits;

/* all that a server tells about one model, or one version of it, in the project in use */
typedef struct lab_model {
    char *name;  /* the one that was asked for, whole (round 5d: char[LAB_NAME_SIZE], which cut a typed one) */
    char *error; /* why the server does not show it, and then nothing else is known; NULL: it does */
    lab_stored about;
    lab_traits traits;
    char *told;            /* the settings as the server sums them up: the same while they are; NULL: to read again */
    lab_fact *facts;       /* what it is: its input, its vocabulary, ... */
    lab_layer *layers;
    lab_fact *settings;    /* every one that `neuromz set` changes, by the name it has there */
    lab_stored *versions;  /* the newest first; none for a version */
    lab_job *jobs;         /* the newest first */
    size_t fact_count, layer_count, setting_count, version_count, job_count;
    long long grow_params; /* the parameters that one more Transformer block adds, as `models grow` adds it; 0: the
                              model has no blocks */
    /* (read for a dialog: its structure, to grow it by the library) the file as the server sent it, or its path */
    void *structure;
    size_t structure_size;
    char *structure_path; /* NULL: none */
    int is_partial;       /* (round 5e) only what the list of models tells: the page shows it at once, and its facts,
                           * layers, settings and jobs come with the next status */
} lab_model;

void lab_model_free(lab_model *m);
lab_model *lab_model_copy(const lab_model *m); /* NULL: no memory */

/* a job that works: the figures that the neuromz program's `jobs wait` shows */
typedef struct lab_live {
    char id[32], model[LAB_NAME_SIZE];    /* id "": none works */
    char batch[32];             /* of its plan; "": it is in none */
    long long attempt;          /* a job that is retried begins anew */
    const char *phase;          /* what it is at: "training 45%", "saving", "rows 30/100 30%", or the layer's line, whole,
                                 * held (lab_live_hold); NULL or "": between two (round 5c: char[64], which cut it) */
    double done;                /* the part of it that is done, 0 to 1 */
    long long epoch, epochs;    /* the epoch that runs, from 1; 0 for a job that does not train */
    long long stage, stages;    /* its place in a plan, from 1; 0: it is in none */
    double loss, val;           /* of its last epoch; NAN: not known */
    double last_val;            /* the validation loss that the plan's stage before it ended with; NAN: not known */
    double left_s, plan_left_s; /* the time left for it, and for its plan; -1: not known */
    int is_validating;          /* (round 6a) a validation pass runs now: the loss is still the last one of training */
} lab_live;
/* A copy of one holds its phase again (lab_live_hold), and lets go of it when it goes (lab_live_let_go: the phase is
 * NULL then). lab_live_set makes *to a copy of *from, and lets go of what *to had. */
void lab_live_hold(lab_live *l);
void lab_live_let_go(lab_live *l);
void lab_live_set(lab_live *to, const lab_live *from);

/* what is done for a file on its way to a server */
typedef enum lab_sent_state {
    LAB_SENT_READING = 0, /* for its SHA-256: the server may have it already */
    LAB_SENT_SENDING,
    LAB_SENT_ASKING,      /* all are there, and the server is asked to go on: that is not stopped any more */
    LAB_SENT_WORKING      /* (round 6d) the work on them: here, or the server's job, which is followed (`working`) */
} lab_sent_state;

/* how far the files are on their way */
typedef struct lab_sent {
    lab_sent_state state;
    char file[256];        /* the one that it is about, without its folder: a name of a file is at most 255 bytes
                              where Lab runs (NAME_MAX), */
    int k, count;          /* the k-th of them */
    long long done, size;  /* the bytes of all of them that are read or sent */
    double left_s;         /* the time that the rest takes; -1: not known yet */
    char working[256];     /* (round 6d, LAB_SENT_WORKING) how far the work is, as the program's line says it:
                              "embedding 120/500 chunks", "job j4 running: chunks 120/500 24%" */
    double fraction;       /* (the same) the part of it done, 0 to 1; -1: not known */
} lab_sent;

/* a training that a server has queued */
typedef struct lab_started {
    char model[LAB_NAME_SIZE];  /* that is trained: the copy, if one was asked for */
    char batch[32];   /* the plan's; "": it is one job */
    char first[32], last[32]; /* its jobs */
    int jobs;
    char *plan;       /* what they are, line by line, as the neuromz program says it; NULL: nothing */
} lab_started;

/* a training on this computer */
typedef struct lab_local_run {
    lab_live live;
    char *log;         /* what happened, line by line, the oldest ones left out past client.conf's local_log_bytes
                          (lab_backend.h): warnings, checkpoints, samples; NULL: nothing yet */
    char *outcome;     /* how it ended; NULL: nothing yet */
} lab_local_run;

/* the jobs of the project in use, or of all that the user sees */
typedef struct lab_jobs {
    char project[LAB_NAME_SIZE]; /* the one in use */
    int is_everywhere;
    char *error;      /* why the server does not list them; NULL: it does */
    lab_job *all;     /* the newest first, */
    size_t count;
    lab_batch *batches; /* and so are the batches, always those of the project in use */
    size_t batch_count;
} lab_jobs;

/* a group of inputs that an importance job has measured */
typedef struct lab_rank {
    char *name;          /* whole, never NULL, as `targets` */
    long long inputs;    /* how many are in it */
    double delta, ci95;  /* how much the loss rises without it, and half the width of the interval; NAN: none */
    double weight;       /* the root mean square of its weights; NAN: not known */
    const char *verdict; /* what that says, when it is not that the loss rises: "no measurable effect" */
    char *targets;       /* the rise of each target's own loss, when there are several: "0.12, 0.034" */
} lab_rank;

/* all that a server tells about one job, as `jobs show` and `jobs output` print it */
/* an epoch of a training job; NAN: a number that it has not */
typedef struct lab_epoch {
    long long epoch;
    double loss, accuracy, val, val_accuracy;
    double psnr, val_psnr; /* of a model that makes images, in dB */
    double rate;           /* the learning rate */
    double elapsed_s;      /* since the training began */
    int is_better;         /* than all before it */
} lab_epoch;

typedef struct lab_job_details {
    char *error; /* why the server does not show it, and then only its id is known; NULL: it does */
    lab_job job;
    char project[LAB_NAME_SIZE], role[32]; /* where it is, and the user's role there */
    char *waits_for;            /* what it waits for, in words, whole; NULL: nothing */
    char *failure;              /* why it failed, as the server wrote it; NULL */
    lab_live live;              /* while it works */
    lab_fact *facts;
    lab_fact *notes;  /* about the ranking of an importance job: how many samples, ... */
    lab_rank *ranks;  /* the largest rise first; of a job that works, the groups that it has measured so far */
    size_t fact_count, note_count, rank_count;
    char *samples;    /* what a training job wrote after its epochs, the newest last; NULL: nothing */
    char *output;     /* the start of a prediction's rows, as CSV; NULL: none */
    long long output_size; /* the bytes of all of them */
    lab_epoch *epochs;     /* in their order; while it works, some of the last ones may come later */
    size_t epoch_count;
    /* (round 6a) the datasets that it validates on, when there are several, each whole (NULL: one, or none), and the
     * loss and the accuracy of each epoch on each of them: [2 * (epoch's place * validation_count + file's)], and one
     * after it; NAN: not known (an older server: val-per-file). NULL: none. */
    char **validations;
    size_t validation_count;
    double *per_file;
    long long ended;       /* so many have ended */
    unsigned long long epochs_next; /* when they are asked for again, in lab_clock's time */
    int is_broken;         /* (the backend's, while it reads them: there was no memory for all of it) */
} lab_job_details;

/* a job of a plan */
typedef struct lab_stage {
    lab_job job;
    long long k;       /* its place, from 1 */
    char *failure;     /* why it failed, as the server wrote it; NULL */
    int is_changed;    /* (the backend's: since the last status, which then brings only such stages) */
} lab_stage;

/* the plan of a model as `jobs wait MODEL` shows it: the jobs of the batch of its oldest job that has not ended, or of
 * its newest plan. When that job is in no plan, the model's jobs that have not ended, in turn. */
typedef struct lab_plan {
    char *error;       /* why the server does not show it; NULL: it does */
    char project[LAB_NAME_SIZE], model[LAB_NAME_SIZE];
    char batch[32];    /* "": it is no plan */
    lab_stage *stages; /* in their order; none: no job of the model runs or waits, and it has no plan */
    size_t count;
    long long total;   /* the stages that the plan has */
    lab_live live;     /* of the stage that works */
    /* (the backend's, between its thread and the window's loop: the plan of the status before, of which only these
     * stages have changed, in `stages`; the UI never sees one) */
    size_t *changed, changed_count;
    int is_change;
    int is_stale;              /* (round 6a: a pause or resume changed stages that wait: all of it is read again) */
    unsigned long long serial; /* (which plan it is: each that is read anew has its own) */
} lab_plan;

/* a line about the server, on the card with this title */
typedef struct lab_site_fact {
    const char *card;           /* (one without names is a text) */
    char *name, *value;         /* whole, never NULL */
} lab_site_fact;

/* one of its users */
typedef struct lab_user {
    char name[LAB_NAME_SIZE], project[LAB_NAME_SIZE]; /* the default project */
    char *projects;             /* those they are in, with their role: "music (owner), default (reader)"; never NULL */
    int is_admin, has_password; /* (one without a password signs in with tokens only) */
    long long created, tokens;  /* when, in seconds since 1970; and how many tokens they have */
} lab_user;

/* a token to sign in with */
typedef struct lab_token {
    char id[2 * LAB_NAME_SIZE]; /* USER/NAME */
    char user[LAB_NAME_SIZE], name[LAB_NAME_SIZE];
    char scope[32], key[24]; /* what it may: "read,train"; and how the server's log names it */
    long long created, expires, used; /* seconds since 1970; 0: never */
} lab_token;

/* something that a user stores */
typedef struct lab_kept {
    char id[16 + 2 * LAB_NAME_SIZE]; /* the next three, in one */
    char kind[16]; /* "model", "client_model", "dataset", "job", "upload", "import" */
    char project[LAB_NAME_SIZE], name[LAB_NAME_SIZE];
    long long size; /* in bytes */
} lab_kept;

/* how much that is, in bytes */
typedef struct lab_storage {
    int is_known; /* an older server does not say it */
    long long used, quota_mb; /* all of it, and the most in MiB; 0: no quota */
    long long disk_free;      /* on the server's disk; -1: not known */
    long long models, client_models, datasets, jobs, uploads, imports; /* (the client models are among the models) */
    int has_collections;  /* (round 6d) the server says the collections' part: a server before them does not */
    long long collections; /* (among the datasets, as the client models are among the models) */
} lab_storage;

/* all about the server itself */
typedef struct lab_site {
    char *error;      /* why the server does not say it; NULL: it does */
    char user[LAB_NAME_SIZE];    /* whose storage and settings these are */
    lab_site_fact *facts;
    lab_user *users;   /* by name: all for an admin, else only oneself; none on a server without accounts */
    lab_token *tokens; /* of these */
    lab_kept *kept;    /* the largest first */
    size_t fact_count, user_count, token_count, kept_count;
    lab_storage storage;
    lab_setting *settings, *system; /* the user's, and the server's own */
    size_t setting_count, system_count;
    int can_release; /* it knows `release` */
} lab_site;

/* what a `release` of the GPU did, in MiB */
typedef struct lab_released {
    double freed_mb, held_mb; /* given back; and still held by models in use */
    int has_ended;            /* the server uses the GPU no more, until a job starts it again */
} lab_released;

/* what the UI shows of the jobs, and the backend reads for it */
typedef struct lab_jobs_wanted {
    int list;        /* the jobs of the project in use, */
    int everywhere;  /* or of all projects */
    char job[32];    /* all about this one; "": about none */
    char model[LAB_NAME_SIZE]; /* the plan of this model; "": none */
    char project[LAB_NAME_SIZE]; /* where that is ("": in the project in use), */
    char batch[32];              /* and which ("": as lab_plan says) */
} lab_jobs_wanted;

/* what a `jobs prune` deleted, or would delete */
typedef struct lab_pruned {
    size_t jobs, batches;
    long long followed; /* those that stay because somebody follows them */
} lab_pruned;

/* What a delete of models, saved versions or datasets lists (a preview: `--dry-run`), or what it deleted, as the neuromz
 * program's `models delete`, `datasets delete` and `datasets truncate` say it (round 5e): the texts are held
 * (lab_hold), each "" when there is nothing. */
typedef struct lab_deletion {
    int is_known;          /* the last delete told this (not a failure before its list) */
    int is_dry;            /* it was a preview: nothing is deleted */
    size_t count;          /* what it deletes, or only unlinks from the models named */
    size_t blocked;        /* those that a job which waits, runs or is paused uses: the server refuses the delete then */
    long long listed;      /* the bytes listed, */
    long long freed;       /* and those that the delete really frees (it may be less, or more, or below 0) */
    int freed_known;       /* 0: an older server cannot tell; then `note` says so, and freed is not known */
    const char *lines;     /* each one, with its size, what it frees and takes along, and what stays and why (the
                            * server's words, as written), line by line */
    const char *warnings;  /* the jobs that block it, line by line */
    const char *note;      /* the command's note (an older server), and the server's about the models named */
    const char *deleted;   /* after the delete itself: the names deleted, one in each line */
    const char *restored;  /* (round 6a) after a delete of a latest state: the version that each model goes on from,
                            * "MODEL VERSION", one in each line, as the server says it */
} lab_deletion;

/* the settings that bound what the user does, as the Home page shows them: quota_mb, max_concurrent_jobs, ... */
#define LAB_LIMIT_COUNT 6
extern const char *const lab_limit_names[LAB_LIMIT_COUNT];

/* (round 6a) what a server can do of what Lab offers since round 6a, by its capabilities; on this computer all */
typedef struct lab_abilities {
    int tokenize;      /* tokenize: how a model's tokenizer cuts a text */
    int vocab_review;  /* vocab-review: a model's whole vocabulary, tokens removed from it, the BPE rules of `new` */
    int model_summary; /* model-summary: the kind and the context of each model in the list */
    int batch_pause;   /* batch-pause: a plan paused after the stage that runs, and resumed */
    int job_metrics;   /* job-metrics: every epoch of a plan's stages, exported */
    int project_info;  /* project-info: a project's description, its last use, and what its storage is of */
    int val_per_file;  /* val-per-file: the validation loss on each file */
    int count_options; /* count-options: predict's --top, test's --confusion-max, train's --health-rows */
    int predict_ids;   /* (round 6b) predict-ids: a text built one unit at a time (`generate TEXT --top N`) */
    int explore;       /* (round 6c) explore: a model's stages, slices of their weights, a text's values in them */
    int collections;   /* (round 6d) collections: texts with their vectors, searched by meaning, and a model's
                          generation with the nearest of them before it (RAG) */
} lab_abilities;

typedef struct lab_status {
    lab_connection connection;
    lab_failure failure;             /* why it is not connected, when it is not */
    char *error;                     /* the same in words (NULL: no failure) */
    unsigned long long last_checked; /* the end of the last check, however it went, in lab_clock's time; 0: none yet */
    unsigned long long retry_ms;     /* not connected: how often it is tried again; 0: only when asked */
    int ask_password;                /* the user must give the password now: there is none, or it was refused */

    lab_profile *profiles; /* all of them, in the file's order; none when the file could not be read */
    size_t profile_count;
    const char *profile;         /* the one in use, whole, held (lab_hold; NULL: "") */
    const char *default_profile; /* and the one that the neuromz program uses when none is named (the same) */
    char host[256];   /* LAB_THIS_COMPUTER for a local profile; "" when the config could not be read */
    long long timeout_ms; /* how long an answer is waited for (the profile's) */
    int local;        /* the profile is this computer, not a server */

    /* The rest is known from the first connection on, new with each check, and stays when the connection is lost. */
    char user[LAB_NAME_SIZE], role[32]; /* the role is the user's in that project; "" for a local profile */
    char role_project[LAB_NAME_SIZE];
    char signed_in[32];                        /* how: "token", "password", "none" */
    int is_admin;    /* the user is an admin of the server */
    int may_train;   /* the login may do more than read */
    int has_users;   /* the server has users and projects of theirs (not one with only a file of tokens) */
    char server[64], version[32];              /* the server's program */
    long long uptime_s;
    long long storage_used; /* bytes the user has stored there */
    long long quota_mb;     /* the most, in MiB; 0: no quota; -1: not known (an older server) */
    lab_limit limits[LAB_LIMIT_COUNT]; /* those of lab_limit_names that are set */
    size_t limit_count;
    lab_device *devices;
    size_t device_count;
    char default_device[16];
    lab_project *projects; /* those the user can see */
    size_t project_count;
    size_t running; /* how many jobs of the user's run in the project */
    lab_live live;  /* the first of them, if any */
    lab_details *details; /* of the project that lab_backend_open_project named; NULL: none, or not known yet */
    lab_models *models;   /* while lab_backend_open_models wants them; NULL: not known yet */
    lab_model *model;     /* the one that it named; NULL: none, or not known yet */
    lab_jobs *jobs;       /* these three while lab_backend_open_jobs wants them; NULL: not, or not known yet */
    lab_job_details *job;
    lab_plan *plan;
    lab_pruned pruned;    /* by the last LAB_CHANGE_PRUNE */
    char made[32];        /* the id of the batch that the last LAB_CHANGE_CREATE_BATCH made */
    lab_deletion deletion; /* what the last delete of models, versions or datasets listed or deleted */
    int can_delete_data;   /* (round 5e) the server deletes datasets by model and all of them (capability
                              datasets-delete-many: `datasets delete -m`, `datasets truncate`) */
    lab_abilities can;     /* (round 6a) what else it can do; on this computer all of it */
    lab_site *site;       /* while lab_backend_open_site wants it; NULL: not, or not known yet */
    lab_released released; /* by the last LAB_CHANGE_RELEASE */
    char secret[512];     /* the token that a LAB_CHANGE_CREATE_TOKEN made: only in the status that brings its end (the
                             command layer's room for a token: nmzc_profile's token[512]) */
    char loaded[LAB_NAME_SIZE];     /* the model that is loaded: the one to work with; "": none */
} lab_status;

#endif /* LAB_STATUS_H */
