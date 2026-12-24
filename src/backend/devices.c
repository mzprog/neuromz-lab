/* devices.c — this computer's devices, as the neuromz program's `show device` gets them. */
#include "devices.h"

#include <neuromz.h>

#include <stdio.h>
#include <string.h>

void lab_devices_setup(const lab_config *c) {
    nmz_cpu_kernels kernels = NMZ_CPU_FAST;
    nmz_gpu_driver driver = NMZ_GPU_NATIVE;
    if (c->cpu_kernels[0]) nmz_cpu_kernels_parse(c->cpu_kernels, &kernels); /* (lab_config_read checked both) */
    if (c->gpu_driver[0]) nmz_gpu_driver_parse(c->gpu_driver, &driver);
    nmz_cpu_kernels_set(kernels);
    nmz_gpu_driver_set(driver);
    if (c->cudnn_path[0]) nmz_cudnn_path_set(c->cudnn_path);
    if (c->cuda_module[0]) nmz_cuda_module_set(c->cuda_module);
}

static double mib(size_t bytes) { return (double)bytes / 1048576.0; }

void lab_devices_read(lab_status *s) {
    static const char *const names[] = {"cpu", "cuda"};
    nmz_device_info info;
    size_t i;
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
}
