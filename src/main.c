/* main.c — NeuroMZ Lab, the desktop program of NeuroMZ. */
#include "app.h"
#include "ui.h"

#include <limits.h>
#include <stdio.h>

/* one of Lab's settings in milliseconds (backend.h) */
static int setting_ms(const char *key, int otherwise) {
    long long ms = lab_config_lab_number(key, otherwise);
    return ms > INT_MAX ? INT_MAX : (int)ms;
}

int main(void) {
    lab_app *app;
    nodis_status s = lab_app_create(&app);
    if (s == NODIS_OK)
        s = lab_app_connect(app, setting_ms("check_interval_ms", LAB_CHECK_INTERVAL_MS),
                            setting_ms("job_interval_ms", LAB_JOB_INTERVAL_MS));
    if (s == NODIS_OK) s = lab_app_run(app);
    lab_app_free(app);
    if (s != NODIS_OK) /* (in Lab's own words: Nodis's are for whoever works on Lab, as the tests print them) */
        fprintf(stderr, "neuromz-lab: %s\n", s == NODIS_ERR_NOMEM ? "Out of memory" : lab_failed_words());
    return s == NODIS_OK ? 0 : 1;
}
