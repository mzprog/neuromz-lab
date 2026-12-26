/* there.h — what every request of a run needs (runthere.c), for the files that make them. */
#ifndef LAB_THERE_H
#define LAB_THERE_H

#include "runner.h"

/* a request, and what is needed for it */
typedef struct lab_calling {
    lab_run *x;
    lab_server *v;
    const lab_config *c;
    lab_upload *u;
    char data[200]; /* the dataset */
    long long version; /* of the model that was read last */
    nmzp_error *e;
} lab_calling;

/* The data, sent if the server does not have it. 0 = ok; -1 = *e, or the run's error. */
int lab_call_bring(lab_calling *k, int validates);
/* a request about the model */
void lab_call_begin(const lab_calling *k, lab_request *r, const char *op);
/* What all requests end with: *a is to free. */
int lab_call_ask(const lab_calling *k, lab_request *r, nmzp_val **a);
/* Until the job ends (0: *job tells of it, to free), or the user does not wait for it any more (1); -1 = it failed. */
int lab_call_follow(const lab_calling *k, nmzp_val **job);

#endif /* LAB_THERE_H */
