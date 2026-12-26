/* loader.c — data of this computer, read for a model: what the neuromz program does with the files that a command
 * names, for a training and for a run. */
#include "loader.h"

#include "devices.h"

#include <neuromz_layer.h>

#include <stdio.h>
#include <string.h>

typedef struct loader {
    nmz_net *net;
    const lab_order *o;
    const lab_traits *t;
    const lab_loading *how;
    char *err;
    size_t errn;
} loader;

/* The numbers of a sample are the model's. */
static int fits(const loader *l, const char *spec, nmz_dataset *d) {
    int in = nmz_net_input_size(l->net), out = nmz_net_target_size(l->net);
    int needs_targets = !l->how->inputs_only || (l->o->targets && d->n_outputs);
    if (needs_targets && nmz_dataset_match_classes(d, l->net, l->how->learns) != NMZ_OK) {
        snprintf(l->err, l->errn, "%s: %s", spec, nmz_last_error());
        return 0;
    }
    if (d->n_inputs == in && (!needs_targets || d->n_outputs == out)) return 1;
    snprintf(l->err, l->errn, "%s has %d inputs and %d target values in a sample%s, but the model has %d inputs and "
                              "reads %d targets", spec, d->n_inputs, d->n_outputs,
             d->n_classes ? " (one for each class)" : "", in, out);
    return 0;
}

static nmz_status load_text(const loader *l, const char *spec, nmz_dataset **d) {
    const nmz_net *net = l->net;
    const nmz_vocab *v = nmz_net_vocab(net);
    nmz_text_opts to = nmz_text_defaults();
    to.bpe = nmz_net_tokenizer(net);
    to.vocab = v;
    to.items = v ? v->items : 0;
    to.seq_len = l->o->train.seq_len > 0 ? l->o->train.seq_len : 64;
    to.max_len = nmz_net_context_length(net) > 0 ? nmz_net_context_length(net) : 0;
    to.input_column = l->o->inputs;
    to.output_column = l->o->targets;
    nmz_net_image_input(net, &to.image[0], &to.image[1], &to.image[2], &to.image_steps);
    to.image_resize = l->o->resize;
    return lab_source_is_csv(spec) ? nmz_dataset_load_text_csv(d, spec, &to) : nmz_dataset_load_text(d, spec, &to);
}

/* pairs of images, or of a text and an image */
static nmz_status load_images(const loader *l, const char *spec, nmz_dataset **d) {
    const nmz_layer *first = nmz_net_layer(l->net, 0);
    nmz_text_opts to = nmz_text_defaults();
    nmz_status s;
    int i;
    to.image_resize = l->o->resize;
    if (l->t->is_diffusion) return nmz_dataset_load_diffusion(d, spec, l->net, &to, l->how->seed);
    for (i = 0; i < 3 && first->in_rank == 3; i++) to.image[i] = first->in_shape[i];
    to.input_column = l->o->inputs;
    s = nmz_dataset_load_images(d, spec, &to);
    return s == NMZ_OK && l->o->noise > 0 ? nmz_dataset_set_noise(*d, l->o->noise, l->how->seed) : s;
}

/* a set of images with labels that has a name, or files of its kind */
static nmz_status load_set(const loader *l, const char *spec, nmz_dataset **d) {
    char images[1024], labels[1024], paths[5][1024], why[64];
    const char *all[5];
    int i, count;
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        lab_source_idx(spec, l->how->validates, images, labels, sizeof images, why, sizeof why); /* (it was checked) */
        return nmz_dataset_load_idx(d, images, labels, l->how->limit);
    }
    count = lab_source_cifar(spec, l->how->validates, paths, why, sizeof why);
    for (i = 0; i < count; i++) all[i] = paths[i];
    return nmz_dataset_load_cifar10(d, all, count, l->how->limit);
}

static nmz_status load_rows(const loader *l, const char *spec, nmz_dataset **d) {
    const lab_order *o = l->o;
    int inputs = nmz_net_input_size(l->net), has_columns = o->inputs || o->targets || o->windowed;
    nmz_table_opts to = nmz_table_defaults();
    nmz_select select = nmz_select_defaults();
    nmz_window_opts w = o->window;
    nmz_table *table = NULL;
    nmz_status s;
    if (!has_columns && !l->how->inputs_only && !l->how->wants_names && !lab_source_nmzd(spec)) {
        nmz_csv_opts csv = nmz_csv_defaults();
        csv.n_inputs = inputs;
        csv.header = o->header;
        return nmz_dataset_load_csv(d, spec, &csv);
    }
    s = nmz_table_load(&table, spec, &to);
    if (s != NMZ_OK) return s;
    select.inputs = o->inputs;
    select.targets = o->targets;
    select.header = o->header;
    select.name = spec;
    select.inputs_only = l->how->inputs_only;
    if (!o->inputs && !o->targets) select.n_inputs = inputs;
    w.lazy = 1; /* (a window is cut when its batch needs it) */
    if (l->how->validates && o->val_rows) w.rows = o->val_rows;
    s = o->windowed ? nmz_table_windows(table, &select, &w, d) : nmz_table_dataset(table, &select, d);
    nmz_table_free(table);
    return s;
}

int lab_load(nmz_net *net, const lab_order *o, const lab_traits *t, const char *spec, const lab_loading *how,
             nmz_dataset **out, char *err, size_t errn) {
    loader l;
    int is_set = lab_source_kind_of(spec) != LAB_SOURCE_FILE;
    nmz_status s;
    l.net = net;
    l.o = o;
    l.t = t;
    l.how = how;
    l.err = err;
    l.errn = errn;
    if (t->draws_images) s = load_images(&l, spec, out);
    else if (t->is_sequence) s = load_text(&l, spec, out);
    else if (is_set) s = load_set(&l, spec, out);
    else s = load_rows(&l, spec, out);
    if (s != NMZ_OK) {
        snprintf(err, errn, "%s", nmz_last_error());
        return -1;
    }
    if (how->limit && !is_set) nmz_dataset_truncate(*out, how->limit);
    return t->draws_images || t->is_sequence || fits(&l, spec, *out) ? 0 : -1;
}

int lab_choose_device(const lab_config *c, const char *device, const char *driver, const char *kernels) {
    nmz_cpu_kernels k = NMZ_CPU_FAST;
    nmz_gpu_driver d = NMZ_GPU_NATIVE;
    if (!kernels) kernels = c->cpu_kernels;
    if (!driver) driver = c->gpu_driver;
    lab_devices_prepare(c);
    if (*kernels) nmz_cpu_kernels_parse(kernels, &k);
    if (*driver) nmz_gpu_driver_parse(driver, &d);
    return nmz_cpu_kernels_set_thread((int)k) == NMZ_OK && nmz_gpu_driver_set_thread((int)d) == NMZ_OK &&
                   nmz_backend_select_thread(device && *device ? device : "auto") == NMZ_OK
               ? 0
               : -1;
}
