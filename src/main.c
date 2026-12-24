/* main.c — NeuroMZ Lab, the desktop program of NeuroMZ. */
#include "app.h"
#include "ui.h"

#include <stdio.h>

int main(void) {
    lab_app *app;
    nodis_status s = lab_app_create(&app);
    if (s == NODIS_OK) s = lab_app_connect(app, LAB_CHECK_INTERVAL_MS, LAB_JOB_INTERVAL_MS);
    if (s == NODIS_OK) s = lab_app_run(app);
    lab_app_free(app);
    if (s != NODIS_OK) fprintf(stderr, "neuromz-lab: %s: %s\n", nodis_status_str(s), lab_failed_message());
    return s == NODIS_OK ? 0 : 1;
}
