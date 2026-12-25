/* states.h — what the state of a job means (states.c). A job goes from "held" or "queued" (it waits) over "preparing"
 * and "running" (it works; "cancelling": it is being stopped) to one of the four in which it stays. */
#ifndef LAB_STATES_H
#define LAB_STATES_H

int lab_job_waits(const char *state);
int lab_job_works(const char *state);
int lab_job_has_ended(const char *state);

#endif /* LAB_STATES_H */
