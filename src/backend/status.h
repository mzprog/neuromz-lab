/* status.h — what the backend knows and gives to the UI: the profile in use, its server (or this computer), the
 * connection to it, and what is there. */
#ifndef LAB_STATUS_H
#define LAB_STATUS_H

#include <stddef.h>

typedef enum lab_connection {
    LAB_CONNECTION_NONE = 0,   /* not connected */
    LAB_CONNECTION_CONNECTING, /* being made for the first time */
    LAB_CONNECTION_CONNECTED,
    LAB_CONNECTION_COUNT
} lab_connection;

/* where models compute: a CPU or a GPU */
typedef struct lab_device {
    char name[16];              /* "cpu", "cuda" */
    char description[128];      /* "NVIDIA GeForce GTX 1660 Ti" */
    int ready;
    char reason[256];           /* why it is not ready */
    double total_mb, free_mb;   /* its own memory in MiB: 0 for a CPU; free: -1 when unknown */
    char compute_capability[8]; /* a GPU's, "7.5" */
} lab_device;

/* a limit in force for the user, by its setting's name: "quota_mb", "max_epochs", ... */
typedef struct lab_limit {
    char name[32];
    long long value;
} lab_limit;

typedef struct lab_project {
    char name[65], owner[65];
    int is_default;  /* the user's default project */
    long long usage; /* bytes stored; -1 when unknown */
} lab_project;

#define LAB_MAX_DEVICES 4
#define LAB_MAX_LIMITS 8

typedef struct lab_status {
    lab_connection connection;
    char error[1200];                /* why it is not connected ("": no failure) */
    unsigned long long last_checked; /* the last check that went well, in lab_clock's time; 0: none yet */

    char profile[64];
    char host[256]; /* "this computer" for a local profile; "" when the config could not be read */

    /* The rest is known from the first connection on, and stays when it is lost. */
    char user[65], role[32], role_project[65]; /* the role is the user's in that project; "" for a local profile */
    char server[64], version[32];              /* the server's program */
    long long uptime_s;
    long long storage_used; /* bytes the user has stored there */
    lab_limit limits[LAB_MAX_LIMITS];
    size_t limit_count;
    lab_device devices[LAB_MAX_DEVICES];
    size_t device_count;
    char default_device[16];
    lab_project *projects; /* those the user can see */
    size_t project_count;
} lab_status;

#endif /* LAB_STATUS_H */
