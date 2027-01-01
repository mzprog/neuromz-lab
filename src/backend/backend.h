/* backend.h — the side of the app that talks to NeuroMZ (backend.c). It reads the client configuration, connects to
 * a profile's server (or uses this computer) on a thread of its own, and checks the connection. The UI knows only what
 * is here and in status.h. */
#ifndef LAB_BACKEND_H
#define LAB_BACKEND_H

#include "change.h"
#include "check.h"
#include "chore.h"
#include "command.h"
#include "explore.h"
#include "profile.h"
#include "question.h"
#include "record.h"
#include "running.h"
#include "status.h"
#include "training.h"

#include <nodis/nodis.h>

/* Lab's settings: the keys of client.conf above the profiles that are Lab's alone (lab_config_lab_number), and what
 * holds without them */
#define LAB_CHECK_INTERVAL_MS 30000 /* check_interval_ms: between two checks of the connection */
#define LAB_JOB_INTERVAL_MS 5000    /* job_interval_ms: between two looks at a job that runs, while they are followed */
#define LAB_JOB_OUTPUT_BYTES (256 << 10) /* job_output_bytes: so many of a prediction's rows are shown (all are saved) */
#define LAB_LOCAL_LOG_BYTES 4000    /* local_log_bytes: what a training here keeps of its log, its last lines */
#define LAB_MOST_RESULTS 40         /* most_results: the runs that the page of a model keeps; the oldest goes */
#define LAB_BUILD_TOP 10            /* build_top: (round 6b) the candidates of a text built one unit at a time, at first */
#define LAB_EXPLORE_MEMORY_KB 65536 /* explore_memory_kb: (round 6c) what the network explorer may hold at once, in KiB */
#define LAB_TIMEOUT_S 10            /* to connect, and for each answer (client.conf's reply_timeout_ms, else this) */

typedef struct lab_backend lab_backend;

/* Gets each new status on the window's loop. *s is valid until the next call, or lab_backend_stop. */
typedef void (*lab_status_fn)(const lab_status *s, void *user);

/* Start: connect to the default profile, then check every check_ms. NULL when there is no memory or thread for it. */
lab_backend *lab_backend_start(nodis_window *win, int check_ms, int job_ms, lab_status_fn fn, void *user);
/* Stop and free it, before its window is freed (NULL is allowed). It takes a moment at most: a request that
 * waits for its answer ends by itself, without the window. */
void lab_backend_stop(lab_backend *b);

/* These return at once; what comes of them comes later, on the window's loop. */

/* A login that a server refused is not tried again until lab_backend_refresh, lab_backend_give_password, or
 * lab_backend_save_profile with another login. */

/* Leave the profile in use, whatever it is doing, and connect to this one as lab_backend_start does. No status of the
 * old one comes any more, nor the end of a change. The configuration does not change. 0 = ok; -1 = no
 * memory or thread for it: the old one stays. */
int lab_backend_switch(lab_backend *b, const char *profile);
/* Check now. When it is not connected, start again from the configuration, which may have changed. */
void lab_backend_refresh(lab_backend *b);
/* Follow the user's jobs: look now, then every job_ms while one runs; or (0) only with each check, as at first. */
void lab_backend_follow_jobs(lab_backend *b, int on);
/* Try again with this password, which a status asked for. It is kept for this run, unless the server refuses it. */
void lab_backend_give_password(lab_backend *b, const char *password);
/* How it ended: error is NULL when it went well. */
typedef void (*lab_done_fn)(const char *error, void *user);
/* Read all about this project, now and with every check: lab_status's details. "": about none, as at first. */
void lab_backend_open_project(lab_backend *b, const char *name);
/* Read the models of the project in use, now and with every check: lab_status's models; and all about one of them, or
 * ("") about none: its model. on 0: no models, as at first. On this computer there is no list, and that model is the
 * file MODEL.nmz in this folder. */
void lab_backend_open_models(lab_backend *b, int on, const char *model, const char *folder);

/* Read all about the server itself, now and with every check: lab_status's site; what a user stores and may is that of
 * this one ("": of oneself). on 0: nothing, as at first. */
void lab_backend_open_site(lab_backend *b, int on, const char *user);

/* Read these jobs, now and with every check: lab_status's jobs, job and plan. While one of them has not ended they are
 * followed: the job, or else the plan, every second; the list as often as in lab_backend_follow_jobs. Nothing (0 and
 * ""), as at first: none. */
void lab_backend_open_jobs(lab_backend *b, const lab_jobs_wanted *w);

/* Change something on the server, as one of the neuromz program's commands (change.h); one after the other, in the
 * order they are asked for. The status with what is so then comes right before fn is called. A project that is created
 * went well when the server lists it, too; the project in use stays. The one that is used is used for as long as the
 * profile is, and remembered for it. The texts are copied. */
void lab_backend_change(lab_backend *b, const lab_change *c, lab_done_fn fn, void *user);
/* The same with several at once, one after the other, whatever becomes of those before: fn is called for each, in
 * their order, all of them after the one status with what is so then. */
void lab_backend_change_all(lab_backend *b, const lab_change *all, size_t count, lab_done_fn fn, void *user);

/* Whether this model can be made, how large it would be, and the settings that it would have: nothing is made. While
 * one is checked only the last that was asked for since waits, and fn is called for that alone. *c is valid in the
 * call. */
typedef void (*lab_checked_fn)(const lab_checked *c, void *user);
void lab_backend_check(lab_backend *b, const lab_wish *w, lab_checked_fn fn, void *user);
/* Make it, in the project in use or on this computer, one at a time, as the neuromz program's `new`. error is NULL when
 * it went well: then `name` is the new model's, and `explained` the lines of `new --explain`, why it is as it is; else
 * `part` is what in the wish is wrong (a LAB_PART_...). progress is called while a text for its vocabulary is
 * uploaded; size 0: that is over. When another profile is used meanwhile, neither is called any more. */
typedef void (*lab_made_fn)(const char *error, int part, const char *name, const char *explained, void *user);
typedef void (*lab_progress_fn)(long long done, long long size, void *user);
void lab_backend_create(lab_backend *b, const lab_wish *w, lab_progress_fn progress, lab_made_fn fn, void *user);

/* Whether this training can be started, as lab_backend_check. */
typedef void (*lab_startable_fn)(const lab_startable *c, void *user);
void lab_backend_check_training(lab_backend *b, const lab_training *t, lab_startable_fn fn, void *user);
/* Have the server do it, in the project in use, as the neuromz program's `train`, one at a time: the files that it does
 * not have are sent first. epochs: the model's own ones. error is NULL when it is queued: then *s says what; else
 * `part` is what in the training is wrong (a LAB_PART_...). When another profile is used meanwhile, neither is called
 * any more. */
typedef void (*lab_sending_fn)(const lab_sent *s, void *user);
typedef void (*lab_started_fn)(const char *error, int part, const lab_started *s, void *user);
void lab_backend_start_training(lab_backend *b, const lab_training *t, long long epochs, lab_sending_fn progress,
                                lab_started_fn fn, void *user);
/* Neither is called any more. Once the server is asked for the training (LAB_SENT_ASKING) it may be queued. */
void lab_backend_stop_sending(lab_backend *b);
/* Do it on this computer, one at a time, whatever profile is used meanwhile. error is NULL when the model is trained
 * and saved, then also when it was stopped: *run says how it ended. lab_backend_stop ends it after its batch, and waits
 * until the model is saved. */
typedef void (*lab_running_fn)(const lab_local_run *run, void *user);
typedef void (*lab_trained_fn)(const char *error, int part, const lab_local_run *run, void *user);
void lab_backend_train_here(lab_backend *b, const lab_training *t, lab_running_fn progress, lab_trained_fn fn,
                            void *user);
/* End it after its batch, and save the model as it is then. */
void lab_backend_end_training(lab_backend *b);

/* Whether this run of a model can be done, as lab_backend_check. */
void lab_backend_check_run(lab_backend *b, const lab_running *r, lab_startable_fn fn, void *user);
/* Do it, by the server in use or on this computer, as the neuromz program's `generate`, `predict` and `test`, one at a
 * time. progress is told what it is at, and what the model has written since the last time. error is NULL when it went
 * well, then also when it was stopped; else `part` is what in the request is wrong (a LAB_PART_...). *result has what
 * came of it, also of one that failed; it is valid in the call, unless what is in it is taken. When another profile is
 * used meanwhile, neither is called any more. */
typedef void (*lab_phase_fn)(const char *phase, const char *more, void *user);
typedef void (*lab_ran_fn)(const char *error, int part, lab_result *result, void *user);
void lab_backend_run(lab_backend *b, const lab_running *r, lab_phase_fn progress, lab_ran_fn fn, void *user);
/* End it, if it is one that can be stopped (lab_way_can_stop): fn gets what there is by then. */
void lab_backend_end_run(lab_backend *b);
/* It goes on. (After a change of the profile it does not, and nothing was told.) */
int lab_backend_is_running(const lab_backend *b);
/* Hold a chat with a model, as the program's `chat`, one at a time: told is called for all that happens in it, and
 * ended when it is over: error is NULL when it was ended by the user. The same holds for another profile. */
typedef void (*lab_talk_fn)(lab_talk what, const char *text, void *user);
typedef void (*lab_ended_fn)(const char *error, int part, void *user);
void lab_backend_open_chat(lab_backend *b, const lab_running *r, lab_talk_fn told, lab_ended_fn ended, void *user);
/* The next line of the user; /reset begins a new conversation, /quit ends the chat. */
void lab_backend_say(lab_backend *b, const char *line);
int lab_backend_is_chatting(const lab_backend *b);
/* Neither is called any more. */
void lab_backend_end_chat(lab_backend *b);

/* Do this with files of this computer (chore.h), for the project in use, one at a time; what is there is read again
 * when it is done. error is NULL when it went well; *out is valid in the call, and has also after a failure what there
 * is to tell. progress is not called for what is done here. When another profile is used meanwhile, neither is called
 * any more. */
typedef void (*lab_chored_fn)(const char *error, const lab_chored *out, void *user);
void lab_backend_do_chore(lab_backend *b, const lab_chore *x, lab_sending_fn progress, lab_chored_fn fn, void *user);
/* Neither is called any more. What a server has of a file by then it keeps for a day: the next time goes on there. */
void lab_backend_stop_chore(lab_backend *b);

/* Write these records of runs, one export at a time: *x is the backend's from here on. fn gets their text, or why it
 * failed. lab_backend_stop waits until it is written. */
typedef void (*lab_exported_fn)(const char *error, const char *text, void *user);
void lab_backend_export(lab_backend *b, lab_export *x, lab_exported_fn fn, void *user);

/* Read all about one model beside all else, for a dialog about it: the file NAME(.nmz) in the folder `where`, or a
 * model of the project `where` ("": the one in use). fn gets it on the window's loop (model NULL: error says why
 * not), unless lab_backend_forget_model or another read came first. */
typedef void (*lab_model_fn)(const lab_model *model, const char *error, void *user);
void lab_backend_read_model(lab_backend *b, int is_file, const char *where, const char *name, lab_model_fn fn,
                            void *user);
void lab_backend_forget_model(lab_backend *b);

/* Download a model of the project in use into a file, and replace that if it is there (`save FILE`), or without the
 * optimizer's state (`--no-optimizer`), one at a time. progress is called now and then; size 0: not known yet. */
void lab_backend_download(lab_backend *b, const char *model, const char *path, int without_optimizer,
                          lab_progress_fn progress, lab_done_fn fn, void *user);
/* The same with the rows that a prediction's job has written (`jobs output ID --out FILE`). */
void lab_backend_save_output(lab_backend *b, const char *job, const char *path, lab_progress_fn progress,
                             lab_done_fn fn, void *user);
/* Neither is called any more. What came so far stays beside the file: the next download of it goes on from there. */
void lab_backend_stop_download(lab_backend *b);

/* Try what `now` would be once saved (lab_profile_save), and connect to its server, one at a time; fn gets how that
 * went, in words: works is 0 when it did not. It has nothing to do with the profile in use. */
typedef void (*lab_test_fn)(int works, const char *text, void *user);
void lab_backend_test_profile(lab_backend *b, const lab_profile_values *was, const lab_profile_values *now,
                              lab_test_fn fn, void *user);
/* fn is not called any more (NULL is allowed). */
void lab_backend_cancel_test(lab_backend *b);

/* ---- These change the configuration, one after the other, in the order they are asked for. That takes as long as the
 * disk needs, seconds when it is busy; then fn is called. lab_backend_stop waits until all of them are written. */

/* lab_profile_save; a profile in use is connected to again, with its new values. A status with the profiles that there
 * are now follows. */
void lab_backend_save_profile(lab_backend *b, const lab_profile_values *was, const lab_profile_values *now,
                              lab_done_fn fn, void *user);
/* lab_profile_delete. When it was in use, what follows is what the neuromz program does without it: when it was the
 * default one, this computer; else it was chosen by its name, and there is no profile of this name. */
void lab_backend_delete_profile(lab_backend *b, const char *name, lab_done_fn fn, void *user);
/* lab_profile_correct. When the profile in use could not be used, or is this one, it is connected to again. */
void lab_backend_correct_profile(lab_backend *b, const char *name, const lab_fault *fault, const char *line,
                                 lab_done_fn fn, void *user);
/* Save the password that was given for the profile in use. */
void lab_backend_save_password(lab_backend *b, lab_done_fn fn, void *user);

/* (round 6a) Ask one of the program's commands beside all else (question.h), one after the other in the order they are
 * asked for: fn gets how it went (error NULL: it worked; else why not, whole: a server's message as it wrote it), its
 * result (the step object of its --json; NULL: none came) and what it wrote, valid in the call. A command that changes
 * something is followed by lab_backend_refresh, for what is shown. When another profile is used meanwhile, fn is not
 * called any more, nor for what was asked with a `user` that lab_backend_forget_questions forgot. */
struct json;
typedef void (*lab_answer_fn)(const char *error, const struct json *step, const char *out, void *user);
void lab_backend_ask(lab_backend *b, const lab_question *q, lab_answer_fn fn, void *user);
void lab_backend_forget_questions(lab_backend *b, void *user);
/* one is asked now, or waits, for this user */
int lab_backend_is_asking(const lab_backend *b, const void *user);

/* (round 6b) A text built one unit at a time, as the program's `generate TEXT --top N` (the command layer's
 * nmzc_steps_*), in a session of the layer of its own, with the model of q (its model, folder, project and is_local;
 * its words are not used): begun after `prime` ("": after the model's end of a text) with `top` candidates in each
 * list; then each choice adds one unit, and the list for the next one follows. One at a time: a new one ends the one
 * before. fn gets each outcome on the window's loop: error NULL: *b is the text so far and the next list; else why not,
 * whole (the layer's words, a server's as it wrote them), and *b is the text and the list as they were. b->is_over:
 * the text is built no further (begin it again). When another profile is used, fn is told so once. */
typedef struct lab_built_unit {
    int id;
    const char *label; /* as `tokenize` shows it: ␣ a space, ⏎ a line break, \xNN a byte */
    double p;          /* its probability, 0 to 1 */
} lab_built_unit;
typedef struct lab_built {
    const char *text;  /* the prime and the chosen units' bytes, NUL-terminated (it may end within a character) */
    size_t size;       /* its bytes */
    const lab_built_unit *next; /* the list, the likeliest first */
    size_t count;
    long long chosen;  /* the units chosen so far */
    int tokens;        /* they are tokens (else characters) */
    const char *last;  /* the label of the last one chosen; "": none yet */
    int is_over;
} lab_built;
typedef void (*lab_built_fn)(const char *error, const lab_built *b, void *user);
void lab_backend_build(lab_backend *b, const lab_question *q, const char *prime, long long top, lab_built_fn fn,
                       void *user);
/* the candidate `id` of the list is added, or the list made again with `top` of them; one at a time (the UI waits) */
void lab_backend_build_choose(lab_backend *b, int id);
void lab_backend_build_top(lab_backend *b, long long top);
/* The model changed since the text began: the session loads it again, and the layer refuses the next choice. */
void lab_backend_build_changed(lab_backend *b);
/* It ends: fn is not called any more. */
void lab_backend_build_end(lab_backend *b);
int lab_backend_is_building(const lab_backend *b);

/* (round 6c) The network explorer: q's model (its model, folder, project and is_local; its words are not used) in a
 * session of the layer of its own, on a thread of its own: here the model's file, read slice by slice when the library
 * can; on a server only the slices asked for (capability explore), never the whole model. First fn gets its stages
 * (LAB_EXPLORED_OPENED), or why it cannot be read; then what each ask asked for, one after the other in the order they
 * were asked, each with the ask's tag. When a call is refused because the model changed (another version, its file
 * written again), it is opened again: the stages come again, with the next epoch, and what was still to do is dropped.
 * One at a time: a new one ends the one before. When another profile is used, fn is told so once (an error, epoch 0). */
void lab_backend_explore(lab_backend *b, const lab_question *q, lab_explored_fn fn, void *user);
/* the weights and the biases of a slice; 0: asked, -1: not (no memory, or nothing is explored) */
int lab_backend_explore_weights(lab_backend *b, long long tag, const lab_slice *slice);
/* the Input, Z and A of these neurons at token position pos (-1: the last) of a text (its bytes, as the program reads
 * a typed one: lab_typed_text): one pass of it through the model */
int lab_backend_explore_values(lab_backend *b, long long tag, const char *text, size_t n, long long pos,
                               const lab_neurons *asks, int count);
/* an ask that the view no longer wants: 1 when it was not begun yet and is forgotten (nothing comes for it), 0 when
 * it is being read or was (what comes is told as usual) */
int lab_backend_explore_forget(lab_backend *b, long long tag);

/* The model changed (a status told another version or file time): it is opened again before the next ask. */
void lab_backend_explore_changed(lab_backend *b);
/* It ends: fn is not called any more. */
void lab_backend_explore_end(lab_backend *b);
int lab_backend_is_exploring(const lab_backend *b);

/* milliseconds, for lab_status's last_checked */
unsigned long long lab_clock(void);

#endif /* LAB_BACKEND_H */
