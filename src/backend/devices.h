/* devices.h — this computer's devices, from the NeuroMZ library (devices.c). */
#ifndef LAB_DEVICES_H
#define LAB_DEVICES_H

#include "config.h"
#include "status.h"

/* Once or more, before a thread calls lab_devices_read. 0 = ok; -1 = no memory. */
int lab_devices_init(void);
/* The CPU and the GPU, ready or not, and the one the library takes by default, with the configuration's preferences.
 * Several threads may call it. */
void lab_devices_read(const lab_config *c, lab_status *s);

/* Before the library computes here: where the GPU's modules are, as c says. */
void lab_devices_prepare(const lab_config *c);

/* What `show device --full` says besides, with those preferences: call say(user, name, value) for each. */
void lab_devices_describe(const lab_config *c, void (*say)(void *user, const char *name, const char *value),
                          void *user);

#endif /* LAB_DEVICES_H */
