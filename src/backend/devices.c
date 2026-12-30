/* devices.c — this computer's devices, as the neuromz program's `show device --full` tells them: the command layer's
 * (nmzc_devices_get), with the preferences of the profile in a context of its own. */
#include "devices.h"

#include "server.h"

#include "layer.h"
#include "text.h"

#include <neuromz_client.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_devices_init(void) { return 0; } /* (each context has its preferences: nothing is shared to guard) */

/* a context with the profile's preferences, as the program takes them from client.conf (its cuDNN and CUDA module
 * too), and c's (a profile that is not saved yet has them there alone); 0 = it started */
static int start(lab_reader *r, const lab_config *c, int with_profile) {
    char *argv[10];
    int argc = 0, shell = 0;
    argv[argc++] = (char *)"neuromz";
    argv[argc++] = (char *)"--quiet";
    if (with_profile) {
        argv[argc++] = (char *)"--profile";
        argv[argc++] = (char *)c->profile;
    }
    if (c->cpu_kernels[0]) {
        argv[argc++] = (char *)"--cpu-kernels";
        argv[argc++] = (char *)c->cpu_kernels;
    }
    if (c->gpu_driver[0]) {
        argv[argc++] = (char *)"--gpu-driver";
        argv[argc++] = (char *)c->gpu_driver;
    }
    argv[argc] = NULL;
    return nmzc_start(lab_reader_ctx(r), argc, argv, &shell);
}

/* what the layer tells with c's preferences ("": their default) */
static void read_devices(const lab_config *c, nmzc_devices *out) {
    lab_reader *r = lab_reader_open(NULL);
    if (!r) {
        memset(out, 0, sizeof *out);
        return;
    }
    if (!lab_or_none(c->profile)[0] || start(r, c, 1)) { /* (one that is not in the file: c's own values) */
        lab_reader_close(r);
        r = lab_reader_open(NULL);
        if (r) (void)start(r, c, 0); /* (lab_config_read checked them; else the defaults) */
    }
    if (r) nmzc_devices_get(lab_reader_ctx(r), out);
    else memset(out, 0, sizeof *out);
    lab_reader_close(r);
}

void lab_devices_describe(const lab_config *c, void (*say)(void *user, const char *name, const char *value),
                          void *user) {
    nmzc_devices d;
    char *text = NULL; /* (whole: the library's reason has any length; round 5c cut the line at 599 bytes) */
    read_devices(c, &d);
    lab_say(&text, "%s (%s, %d thread%s)", d.fast_kernels ? "fast" : "reference",
            d.fast_kernels ? lab_or_none(d.cpu_isa) : "the reference loops, bit for bit", d.threads,
            d.threads == 1 ? "" : "s");
    say(user, "CPU kernels", lab_or_none(text));
    if (d.has_gpu) {
        if (lab_or_none(d.cudnn)[0]) lab_say(&text, "%s (cuDNN %s)", d.cudnn_driver ? "cudnn" : "native", d.cudnn);
        else lab_say(&text, "%s (cuDNN: %s)", d.cudnn_driver ? "cudnn, but it is not available" : "native",
                     lab_or_none(d.cudnn_reason));
        say(user, "GPU driver", lab_or_none(text));
        lab_say(&text, "%.1f MiB now, %.1f MiB at most; it may hold %.0f MiB", d.used_mb, d.peak_mb, d.limit_mb);
        say(user, "GPU memory held by Lab", lab_or_none(text));
    }
    free(text);
}

void lab_devices_read(const lab_config *c, lab_status *s) {
    nmzc_devices d;
    lab_device *all;
    size_t i;
    read_devices(c, &d);
    if ((all = calloc(d.count + 1, sizeof *all)) == NULL) return; /* (without memory, those of before stay) */
    for (i = 0; i < d.count; i++) {
        const nmzc_device *x = &d.all[i];
        lab_device *out = &all[i];
        snprintf(out->name, sizeof out->name, "%s", lab_or_none(x->name)); /* ("cpu", "cuda") */
        out->ready = x->ready;
        if (!lab_copy_text(&out->description, x->ready ? lab_or_none(x->device) : "") ||
            !lab_copy_text(&out->reason, x->ready ? "" : lab_or_none(x->note))) {
            lab_devices_free(all, i + 1);
            return;
        }
        if (!x->ready) continue;
        out->total_mb = x->total_mb;
        out->free_mb = x->free_mb;
        if (x->cc_major)
            snprintf(out->compute_capability, sizeof out->compute_capability, "%d.%d", x->cc_major % 100,
                     x->cc_minor % 100);
    }
    lab_devices_free(s->devices, s->device_count);
    s->devices = all;
    s->device_count = d.count;
    snprintf(s->default_device, sizeof s->default_device, "%s", lab_or_none(d.chosen)); /* (a backend's name) */
}
