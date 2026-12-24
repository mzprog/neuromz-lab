/* devices.h — this computer's devices, from the NeuroMZ library (devices.c). */
#ifndef LAB_DEVICES_H
#define LAB_DEVICES_H

#include "config.h"
#include "status.h"

/* Give the library the configuration's preferences, before anything else uses it. */
void lab_devices_setup(const lab_config *c);
/* The CPU and the GPU, ready or not, and the one the library takes by default. */
void lab_devices_read(lab_status *s);

#endif /* LAB_DEVICES_H */
