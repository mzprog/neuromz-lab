/* devices.c — this computer's devices, as the neuromz program's `show device` gets them. */
#include "devices.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <stdio.h>
#include <string.h>

/* The preferences are the whole process's, and each profile has its own: they are set, and used, by one at a time. It
 * is there until the program ends. */
static SDL_Mutex *mutex;

int lab_devices_init(void) {
    if (!mutex) mutex = SDL_CreateMutex();
    return mutex ? 0 : -1;
}

/* give the library the preferences ("": its default) */
static void set_up(const lab_config *c) {
    nmz_cpu_kernels kernels = NMZ_CPU_FAST;
    nmz_gpu_driver driver = NMZ_GPU_NATIVE;
    if (c->cpu_kernels[0]) nmz_cpu_kernels_parse(c->cpu_kernels, &kernels); /* (lab_config_read checked both) */
    if (c->gpu_driver[0]) nmz_gpu_driver_parse(c->gpu_driver, &driver);
    nmz_cpu_kernels_set(kernels);
    nmz_gpu_driver_set(driver);
    nmz_cudnn_path_set(c->cudnn_path);
    nmz_cuda_module_set(c->cuda_module);
}

void lab_devices_prepare(const lab_config *c) {
    SDL_LockMutex(mutex);
    set_up(c);
    SDL_UnlockMutex(mutex);
}

static double mib(size_t bytes) { return (double)bytes / 1048576.0; }

void lab_devices_describe(const lab_config *c, void (*say)(void *user, const char *name, const char *value),
                          void *user) {
    nmz_device_info gpu;
    char text[600];
    int is_fast, is_cudnn, threads;
    SDL_LockMutex(mutex);
    set_up(c);
    is_fast = nmz_cpu_kernels_get() == NMZ_CPU_FAST;
    is_cudnn = nmz_gpu_driver_get() == NMZ_GPU_CUDNN;
    threads = nmz_threads();
    memset(&gpu, 0, sizeof gpu);
    snprintf(text, sizeof text, "%s (%s, %d thread%s)", is_fast ? "fast" : "reference",
             is_fast ? nmz_cpu_fast_isa() : "the reference loops, bit for bit", threads, threads == 1 ? "" : "s");
    say(user, "CPU kernels", text);
    if (nmz_backend_query("cuda", &gpu) == NMZ_OK) {
        if (gpu.cudnn[0]) snprintf(text, sizeof text, "%s (cuDNN %s)", is_cudnn ? "cudnn" : "native", gpu.cudnn);
        else snprintf(text, sizeof text, "%s (cuDNN: %s)", is_cudnn ? "cudnn, but it is not available" : "native",
                      gpu.cudnn_reason);
        say(user, "GPU driver", text);
        snprintf(text, sizeof text, "%.1f MiB now, %.1f MiB at most; it may hold %.0f MiB", mib(gpu.mem_used),
                 mib(gpu.mem_peak), mib(gpu.mem_limit));
        say(user, "GPU memory held by Lab", text);
    }
    SDL_UnlockMutex(mutex);
}

void lab_devices_read(const lab_config *c, lab_status *s) {
    static const char *const names[] = {"cpu", "cuda"};
    nmz_device_info info;
    size_t i;
    SDL_LockMutex(mutex);
    set_up(c);
    s->device_count = 0;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        lab_device *d = &s->devices[s->device_count++];
        memset(d, 0, sizeof *d);
        memset(&info, 0, sizeof info);
        snprintf(d->name, sizeof d->name, "%s", names[i]);
        d->ready = nmz_backend_query(names[i], &info) == NMZ_OK;
        if (!d->ready) {
            snprintf(d->reason, sizeof d->reason, "%s", info.note);
            continue;
        }
        snprintf(d->description, sizeof d->description, "%s", info.device);
        d->total_mb = mib(info.mem_total);
        d->free_mb = mib(info.mem_free);
        if (info.cc_major)
            snprintf(d->compute_capability, sizeof d->compute_capability, "%d.%d", info.cc_major % 100,
                     info.cc_minor % 100);
    }
    memset(&info, 0, sizeof info);
    if (nmz_backend_select("auto") == NMZ_OK) nmz_backend_info(&info);
    snprintf(s->default_device, sizeof s->default_device, "%s", info.backend);
    SDL_UnlockMutex(mutex);
}
