/* structure.c — what a model is: the lines that the neuromz program's `show` prints, from the same file and by the same
 * library. */
#include "structure.h"

#include "library.h"
#include "platform.h"
#include "server.h"
#include "text.h"

#include <SDL3/SDL.h>
#include <neuromz.h>
#include <neuromz_layer.h>

#include <inttypes.h>
#include <stdarg.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------- texts */

/* (without memory for one, the model is not read: `broken` says so; like all of the reading, it is under the
 * library's lock) */
static int broken;

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static void add(lab_model *m, const char *name, const char *format, ...) {
    va_list args;
    va_start(args, format);
    if (lab_fact_vadd(&m->facts, &m->fact_count, name, format, args)) broken = 1;
    va_end(args);
}

/* a text as it is typed: a line's end as \n, a \ as \\ ("" for NULL) */
static void escape(const char *text, lab_text *out) {
    for (; text && *text; text++) {
        if (*text == '\n' || *text == '\\') lab_text_add(out, "\\", 1);
        lab_text_add(out, *text == '\n' ? "n" : text, 1);
    }
}

/* ----------------------------------------------------------- the facts */

static void add_input(lab_model *m, nmz_net *net) {
    char shape[100] = "";
    const nmz_layer *first = nmz_net_layer(net, 0);
    size_t used = 0;
    int i;
    for (i = 0; i < first->in_rank && used < sizeof shape; i++) {
        used += (size_t)snprintf(shape + used, sizeof shape - used, i ? "x" : "");
        if (first->in_shape[i] == NMZ_ANY_LENGTH) used += (size_t)snprintf(shape + used, sizeof shape - used, "T");
        else used += (size_t)snprintf(shape + used, sizeof shape - used, "%" PRId64, first->in_shape[i]);
    }
    add(m, "Input", "%s (%" PRId64 " value%s per sample)", shape, nmz_net_input_size(net),
        nmz_net_input_size(net) == 1 ? "" : "s");
    add(m, "Outputs", "%" PRId64, nmz_net_output_size(net));
}

static void add_tokenizer(lab_model *m, const nmz_bpe *b) {
    int digits = nmz_bpe_digits(b);
    char rule[60] = "";
    if (digits == 1) snprintf(rule, sizeof rule, ", digits one by one");
    else if (digits == NMZ_BPE_DIGITS_RUNS) snprintf(rule, sizeof rule, ", each run of digits on its own");
    else if (digits != NMZ_BPE_DIGITS_GROUPED) snprintf(rule, sizeof rule, ", digits in groups of up to %d", digits);
    add(m, "Tokenizer", "byte-level BPE, %d tokens (%d merges)%s", nmz_bpe_size(b), nmz_bpe_merge_count(b), rule);
}

/* a model that reads text, or draws from it */
static void add_text(lab_model *m, const nmz_net *net) {
    const nmz_vocab *v = nmz_net_vocab(net);
    const nmz_bpe *b = nmz_net_tokenizer(net);
    const char *unit = nmz_net_unit_name(net, 0);
    nmz_diffusion d;
    char *line;
    int64_t c, h, w;
    int n, draws = nmz_net_diffusion(net, &d);
    if (draws && nmz_net_image_output(net, &c, &h, &w))
        add(m, "Input", "a text, an image %" PRId64 "x%" PRId64 "x%" PRId64 " with noise and its timestep", c, h, w);
    else
        add(m, "Input", "text: %s ids, any number of them%s", unit ? unit : "character",
            v && v->items ? ", one item per line" : "");
    if (v) add(m, "Vocabulary", "%d characters%s", v->size, v->normalize ? ", Arabic text normalization on" : "");
    if (b) add_tokenizer(m, b);
    if ((n = nmz_net_text_line(net, NULL, 0)) > 0) { /* (whole: the library says how long it is) */
        if ((line = malloc((size_t)n + 1)) == NULL) broken = 1;
        else if (nmz_net_text_line(net, line, (size_t)n + 1) > 0) add(m, "In one line", "%s", line);
        free(line);
    }
    if (draws)
        add(m, "Diffusion", "%d timesteps, cosine schedule, predicts the noise; text dropped in %g%% of training rows",
            d.timesteps, 100.0 * d.text_drop);
}

static void add_normalization(lab_model *m, const nmz_net *net) {
    int fitted = 0;
    int64_t groups = 0;
    nmz_norm norm = nmz_net_normalization(net, &fitted, &groups, NULL, NULL);
    if (norm == NMZ_NORM_NONE) return;
    add(m, "Normalization", "%s, %s", nmz_norm_name(norm),
        !fitted ? "not fitted yet (fitted at the first train)" : groups == 1 ? "fitted (1 group)" : "fitted");
}

static void add_steps(lab_model *m, const nmz_net *net) {
    int64_t t = 0;
    int kind = nmz_net_optimizer_state(net, &t);
    add(m, "Training steps", "%" PRId64, nmz_net_step(net));
    if (kind == NMZ_OPT_ADAM)
        add(m, "Optimizer state", "Adam's, at step %" PRId64 ": training continues where it stopped", t);
    if (kind == NMZ_OPT_SGD) add(m, "Optimizer state", "SGD's velocity: training continues where it stopped");
}

/* all of them, with their whole names */
static void add_classes(lab_model *m, const nmz_net *net) {
    lab_text text = {0};
    int i, n = nmz_net_class_count(net);
    if (!n) return;
    for (i = 0; i < n; i++) lab_text_say(&text, "%s%d=%s", i ? "  " : "", i + 1, nmz_net_class_name(net, i));
    if (text.is_broken) broken = 1;
    else add(m, "Classes", "%s", lab_text_of(&text));
    lab_text_free(&text);
}

/* -------------------------------------------------------- the settings */

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static int add_setting(lab_model *m, const char *name, const char *format, ...) {
    va_list args;
    int failed;
    va_start(args, format);
    failed = lab_fact_vadd(&m->settings, &m->setting_count, name, format, args);
    va_end(args);
    return failed;
}

/* one that is a text as it is typed */
static int add_escaped(lab_model *m, const char *name, const char *text) {
    lab_text t = {0};
    int failed;
    escape(text, &t);
    failed = t.is_broken || add_setting(m, name, "%s", lab_text_of(&t));
    lab_text_free(&t);
    return failed;
}

/* 0 = ok; -1 = there is no memory */
static int add_settings(lab_model *m, const nmz_net *net) {
    int i;
    for (i = 0; i < nmz_train_setting_count(); i++) { /* (each whole: the steps of lr-steps have any number) */
        size_t n = nmz_net_train_setting_size(net, i); /* (with its end; round 5c cut one at 999 bytes) */
        char *value = malloc(n ? n : 1);
        int failed = !value;
        if (value) *value = '\0';
        if (value && n) nmz_net_train_setting(net, i, value, n);
        failed = failed || add_setting(m, nmz_train_setting_name(i), "%s", value);
        free(value);
        if (failed) return -1;
    }
    if (!nmz_net_is_sequence(net) &&
        add_setting(m, "normalize", "%s", nmz_norm_name(nmz_net_normalization(net, NULL, NULL, NULL, NULL))))
        return -1;
    if (!nmz_net_vocab(net) && !nmz_net_tokenizer(net)) return 0;
    if (nmz_net_diffusion(net, NULL)) return 0;
    if (nmz_net_gen_length(net) > 0 ? add_setting(m, "length", "%" PRId64, nmz_net_gen_length(net))
                                    : add_setting(m, "length", "none"))
        return -1;
    if (nmz_net_gen_temperature(net) > 0 ? add_setting(m, "temperature", "%g", nmz_net_gen_temperature(net))
                                         : add_setting(m, "temperature", "none"))
        return -1;
    return add_escaped(m, "end", nmz_net_gen_end(net)) || add_escaped(m, "chat-user", nmz_net_chat_user(net)) ||
                   add_escaped(m, "chat-agent", nmz_net_chat_agent(net))
               ? -1
               : 0;
}

int lab_structure_settings(const nmz_net *net, lab_fact **settings, size_t *count) {
    lab_model m = {0};
    int failed = add_settings(&m, net);
    *settings = m.settings;
    *count = m.setting_count;
    return failed;
}

/* ---------------------------------------------------------- all of it */

static lab_traits traits_of(nmz_net *net) {
    lab_traits t = {0};
    int64_t in[3], out[3];
    int i;
    const nmz_layer *first = nmz_net_layer_count(net) ? nmz_net_layer(net, 0) : NULL;
    t.is_sequence = nmz_net_is_sequence(net);
    t.is_diffusion = nmz_net_diffusion(net, NULL);
    t.draws_images = nmz_net_image_output(net, &out[0], &out[1], &out[2]);
    t.reads_images = t.draws_images || nmz_net_image_input(net, &in[0], &in[1], &in[2], NULL);
    t.can_denoise = t.draws_images && first && first->in_rank == 3 && first->in_shape[0] == out[0] &&
                    first->in_shape[1] == out[1] && first->in_shape[2] == out[2];
    t.writes_text = t.is_sequence && (nmz_net_vocab(net) || nmz_net_tokenizer(net)) &&
                    nmz_net_generate_check(net) == NMZ_OK;
    t.has_normalization = nmz_net_normalization(net, NULL, NULL, NULL, NULL) != NMZ_NORM_NONE;
    t.inputs = t.is_sequence || !first ? 0 : nmz_net_input_size(net);
    t.outputs = first ? nmz_net_output_size(net) : 0;
    t.writes_items = nmz_net_vocab(net) && nmz_net_vocab(net)->items;
    t.has_tokens = nmz_net_tokenizer(net) != NULL;
    t.can_chat = t.writes_text && nmz_net_chat_user(net) && nmz_net_chat_agent(net);
    t.names_classes = !t.is_sequence && t.outputs > 1 && nmz_net_class_count(net) == t.outputs;
    t.tells_classes = !t.is_sequence && t.outputs > 1 && nmz_net_loss_kind(net) == NMZ_LOSS_CROSS_ENTROPY;
    t.length = t.writes_text ? nmz_net_gen_length(net) : 0;
    t.context = t.is_sequence ? nmz_net_context_length(net) : 0;
    t.has_units = t.is_sequence && nmz_net_unit_count(net) > 0;
    for (i = 0; i < nmz_net_layer_count(net); i++) {
        const nmz_layer *l = nmz_net_layer(net, i);
        const char *type = nmz_layer_type(l);
        t.has_gates |= !strcmp(type, "lstm") || !strcmp(type, "gru");
        t.has_filters |= !strcmp(type, "conv2d");
        t.has_attention |= nmz_layer_has_attention(l) != 0;
        t.is_recurrent |= nmz_layer_is_recurrent(l) != 0;
    }
    return t;
}

static int read_net(nmz_net *net, lab_model *m) {
    int i, k, n = nmz_net_layer_count(net);
    m->traits = traits_of(net);
    m->layers = calloc((size_t)n + 1, sizeof *m->layers);
    if (!m->layers) return -1;
    m->layer_count = (size_t)n;
    broken = 0;
    if (n && nmz_net_is_sequence(net)) add_text(m, net);
    else if (n) add_input(m, net);
    add_normalization(m, net);
    add_steps(m, net);
    add_classes(m, net);
    if (broken) return -1;
    for (i = 0; i < n; i++) {
        nmz_layer *l = nmz_net_layer(net, i);
        int length = nmz_layer_describe(l, NULL, 0); /* (whole: the library says how long it is) */
        m->layers[i].description = malloc(length > 0 ? (size_t)length + 1 : 1);
        if (!m->layers[i].description) return -1;
        m->layers[i].description[0] = '\0';
        if (length > 0) nmz_layer_describe(l, m->layers[i].description, (size_t)length + 1);
        for (k = 0; k < nmz_layer_param_count(l); k++)
            m->layers[i].params += nmz_layer_param_value(l, k)->size;
    }
    if (add_settings(m, net)) return -1;
    { /* what one more Transformer block adds: the library grows the structure (it computes nothing) */
        int64_t before = nmz_net_param_count(net);
        if (nmz_net_grow(net, 1) == NMZ_OK) m->grow_params = nmz_net_param_count(net) - before;
    }
    return 0;
}

int lab_structure_read_file(const char *path, lab_model *m, char **err) {
    nmz_net *net = NULL;
    int failed;
    lab_library_lock();
    failed = nmz_net_load_structure(&net, path) != NMZ_OK;
    if (failed) lab_say(err, "This Lab cannot read the model: %s", nmz_last_error());
    if (!failed && read_net(net, m)) {
        lab_say(err, "out of memory");
        failed = 1;
    }
    nmz_net_free(net);
    lab_library_unlock();
    return failed ? -1 : 0;
}

int lab_structure_open_failure(const char *path, char **err) {
    nmz_net *net = NULL;
    int failed;
    lab_library_lock();
    if (nmz_net_load_structure(&net, path) != NMZ_OK) failed = lab_say(err, "%s", nmz_last_error());
    else failed = lab_say(err, "The file %s is there now", path); /* (it came meanwhile) */
    nmz_net_free(net);
    lab_library_unlock();
    return failed;
}

int lab_structure_grown(const lab_model *m, long long add, long long *params, long long *bytes, char **err) {
    char *temporary = NULL; /* (the system's folder for them, and a short name: whole) */
    const char *path = m->structure_path;
    nmz_net *net = NULL;
    int failed, is_temporary = !m->structure_path;
    if (!m->structure && !m->structure_path) {
        lab_say(err, "The structure of the model is not known");
        return -1;
    }
    if (is_temporary && !(path = temporary = lab_platform_temporary_file(m->structure, m->structure_size))) {
        lab_say(err, "A temporary file is needed to read the model, and cannot be written: %s", SDL_GetError());
        return -1;
    }
    lab_library_lock();
    failed = nmz_net_load_structure(&net, path) != NMZ_OK ||
             nmz_net_grow(net, add > INT_MAX ? INT_MAX : (int)add) != NMZ_OK; /* (the library says what is too many) */
    if (failed) lab_say(err, "%s", nmz_last_error()); /* (the library's words whole: round 5c cut them at the caller's size) */
    if (!failed) {
        *params = nmz_net_param_count(net);
        *bytes = (long long)nmz_net_param_bytes(net);
    }
    nmz_net_free(net);
    lab_library_unlock();
    if (is_temporary) SDL_RemovePath(path);
    free(temporary);
    return failed ? -1 : 0;
}

int lab_structure_read(const void *file, size_t size, lab_model *m, char **err) {
    char *path = lab_platform_temporary_file(file, size); /* (the library reads files; whole) */
    int failed;
    if (!path) {
        lab_say(err, "A temporary file is needed to read the model, and cannot be written: %s", SDL_GetError());
        return -1;
    }
    failed = lab_structure_read_file(path, m, err);
    SDL_RemovePath(path);
    free(path);
    return failed;
}

