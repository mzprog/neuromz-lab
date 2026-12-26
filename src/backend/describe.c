/* describe.c — what a model is, as the neuromz program's `show` says it before the weights. */
#include "look.h"
#include "library.h"
#include "loader.h"
#include "trainer.h"

#include <neuromz_layer.h>

#include <stdlib.h>
#include <string.h>

#define VERSIONS 12 /* that are named */

/* ------------------------------------------------------ where it is kept */

/* the saved versions of a server's model, in the order in which they have their numbers */
static int say_versions(lab_look *k, const char *base) {
    const size_t length = strlen(base);
    lab_text *t = &k->x->text;
    lab_stored *all = NULL;
    size_t i, count = 0, shown = 0;
    if (lab_far_models(k, &all, &count)) {
        free(all);
        return -1;
    }
    for (i = 0; i < count; i++) {
        if (strncmp(all[i].name, base, length) || all[i].name[length] != '@') continue;
        if (shown < VERSIONS)
            lab_text_say(t, "%s%s (v%lld)", shown ? ", " : "  saved versions  ", all[i].name, all[i].version);
        shown++;
    }
    free(all);
    if (shown > VERSIONS) lab_text_say(t, " and %d more (`models` lists them)", (int)(shown - VERSIONS));
    if (shown) lab_text_say(t, "\n");
    else lab_text_say(t, "  saved versions  none (`train ... --as LABEL` saves one as %s@LABEL)\n", base);
    return 0;
}

static int say_place(lab_look *k) {
    const char *name = k->x->r->base.model, *at = strchr(name, '@');
    lab_text *t = &k->x->text;
    char base[200], path[1200];
    if (!k->far) {
        lab_trainer_find(k->x->r->base.folder, name, path, sizeof path);
        lab_text_say(t, "Network %s\n", path);
        return 0;
    }
    snprintf(base, sizeof base, "%.*s", at ? (int)(at - name) : (int)strlen(name), name);
    lab_text_say(t, "Model %s", name);
    if (at) lab_text_say(t, " (a saved version of %s, read-only)", base);
    lab_text_say(t, " on the server in project %s, version %lld\n", k->far->v->project, k->far->version);
    return say_versions(k, base);
}

/* ------------------------------------------------------- what it reads */

/* in quotes, on one line */
static void say_quoted(lab_text *t, const char *text) {
    lab_text_say(t, "\"");
    for (; *text; text++) {
        if (*text == '\n') lab_text_say(t, "\\n");
        else if (*text == '\\') lab_text_say(t, "\\\\");
        else lab_text_say(t, "%c", *text);
    }
    lab_text_say(t, "\"");
}

static void say_tokenizer(lab_text *t, const nmz_bpe *b) {
    const int digits = nmz_bpe_digits(b);
    lab_text_say(t, "  tokenizer    byte-level BPE, %d tokens (%d merges)", nmz_bpe_size(b), nmz_bpe_merge_count(b));
    if (digits == 1) lab_text_say(t, ", digits one by one");
    else if (digits == NMZ_BPE_DIGITS_RUNS) lab_text_say(t, ", each run of digits on its own");
    else if (digits != NMZ_BPE_DIGITS_GROUPED) lab_text_say(t, ", digits in groups of up to %d", digits);
    lab_text_say(t, "\n");
}

static void say_writing(lab_text *t, const nmz_net *net) {
    const double heat = nmz_net_gen_temperature(net);
    const char *end = nmz_net_gen_end(net), *user = nmz_net_chat_user(net), *agent = nmz_net_chat_agent(net);
    if (nmz_net_gen_length(net) > 0) lab_text_say(t, "  generate     length %d", nmz_net_gen_length(net));
    else lab_text_say(t, "  generate     length none (generate --length N, or set length N)");
    lab_text_say(t, ", temperature %g%s, end ", heat > 0 ? heat : (double)NMZ_GEN_TEMPERATURE,
                 heat > 0 ? "" : " (default)");
    if (end && *end) say_quoted(t, end);
    else lab_text_say(t, "none");
    lab_text_say(t, "\n  chat         ");
    if (!user && !agent) {
        lab_text_say(t, "none (set chat-user TEXT and chat-agent TEXT)\n");
        return;
    }
    lab_text_say(t, "user ");
    if (user) say_quoted(t, user);
    else lab_text_say(t, "none");
    lab_text_say(t, ", agent ");
    if (agent) say_quoted(t, agent);
    else lab_text_say(t, "none");
    lab_text_say(t, "\n");
}

static void say_sequence(lab_text *t, const nmz_net *net) {
    const nmz_vocab *v = nmz_net_vocab(net);
    nmz_diffusion d;
    const int is_diffusion = nmz_net_diffusion(net, &d);
    int c = 0, h = 0, w = 0;
    char line[512];
    nmz_net_image_output(net, &c, &h, &w);
    if (is_diffusion)
        lab_text_say(t, "a text, an image %dx%dx%d with noise and its timestep: CSV rows of text,image\n", c, h, w);
    else
        lab_text_say(t, "text: T %s ids per sequence (any T)%s\n",
                     nmz_net_unit_count(net) ? nmz_net_unit_name(net, 0) : "character",
                     v && v->items ? ", one item per line" : "");
    if (v)
        lab_text_say(t, "  vocabulary   %d characters (`show vocab` lists them)%s\n", v->size,
                     v->normalize ? ", Arabic text normalization on" : "");
    if (nmz_net_tokenizer(net)) say_tokenizer(t, nmz_net_tokenizer(net));
    if (nmz_net_text_line(net, line, sizeof line) > 0) lab_text_say(t, "  layers       %s\n", line);
    if (is_diffusion) {
        nmz_diffuse_opts g = nmz_diffuse_defaults();
        lab_text_say(t, "  diffusion    %d timesteps, cosine schedule, predicts the noise; text dropped in %g%% of "
                        "training rows\n", d.timesteps, 100.0 * (double)d.text_drop);
        lab_text_say(t, "  generate     \"TEXT\" --out FILE.png: DDIM, %d steps, guidance %g (--steps, --guidance)\n",
                     g.steps, (double)g.guidance);
    } else say_writing(t, net);
}

static void say_input(lab_text *t, nmz_net *net) {
    const nmz_layer *first = nmz_net_layer(net, 0);
    int i;
    lab_text_say(t, "  input        ");
    if (nmz_net_is_sequence(net)) {
        say_sequence(t, net);
        return;
    }
    for (i = 0; i < first->in_rank; i++) {
        if (first->in_shape[i] == NMZ_ANY_LENGTH) lab_text_say(t, i ? "xT" : "T");
        else lab_text_say(t, i ? "x%d" : "%d", first->in_shape[i]);
    }
    lab_text_say(t, " (%d value(s) per sample)\n", nmz_net_input_size(net));
}

/* ----------------------------------------------- what it has, and how it learns */

static void say_layers(lab_text *t, nmz_net *net) {
    int i, j;
    for (i = 0; i < nmz_net_layer_count(net); i++) {
        nmz_layer *l = nmz_net_layer(net, i);
        size_t count = 0;
        char what[256];
        for (j = 0; j < nmz_layer_param_count(l); j++) count += nmz_layer_param_value(l, j)->size;
        nmz_layer_describe(l, what, sizeof what);
        if (count) lab_text_say(t, "  [layer %d]  %-58s %zu params\n", i, what, count);
        else lab_text_say(t, "  [layer %d]  %s\n", i, what);
    }
}

static void say_settings(lab_text *t, const nmz_net *net, int all) {
    const int n = nmz_train_setting_count();
    int i, is_first = 1;
    char value[256];
    lab_text_say(t, "  training     ");
    for (i = 0; i < n; i++) {
        if (!all && !nmz_train_setting_main(i)) continue;
        nmz_net_train_setting(net, i, value, sizeof value);
        if (all) lab_text_say(t, "%s%-13s %s\n", is_first ? "" : "               ", nmz_train_setting_name(i), value);
        else lab_text_say(t, "%s%s %s", is_first ? "" : ", ", nmz_train_setting_name(i), value);
        is_first = 0;
    }
    if (!all) lab_text_say(t, "\n               (--full: all %d; `set NAME VALUE` changes one)\n", n);
}

int lab_look_describe(lab_look *k) {
    nmz_net *net = k->net;
    lab_text *t = &k->x->text;
    int is_fitted, groups, i;
    const nmz_norm norm = nmz_net_normalization(net, &is_fitted, &groups, NULL, NULL);
    long steps = 0;
    if (say_place(k)) return -1;
    if (nmz_net_layer_count(net) > 0) say_input(t, net);
    if (norm != NMZ_NORM_NONE)
        lab_text_say(t, "  normalize    %s, %s\n", nmz_norm_name(norm),
                     !is_fitted ? "not fitted yet (fitted at the first train)" : groups == 1 ? "fitted (1 group)"
                                                                                             : "fitted");
    say_layers(t, net);
    lab_text_say(t, "  parameters   %zu\n", nmz_net_param_count(net));
    lab_text_say(t, "  steps        %ld backward pass(es) so far\n", nmz_net_step(net));
    switch (nmz_net_optimizer_state(net, &steps)) {
    case NMZ_OPT_ADAM:
        lab_text_say(t, "  optimizer    Adam state stored (t = %ld): training continues where it stopped\n", steps);
        break;
    case NMZ_OPT_SGD:
        lab_text_say(t, "  optimizer    SGD velocity stored: training continues where it stopped\n");
        break;
    default: break;
    }
    say_settings(t, net, k->x->ask.full);
    if (nmz_net_class_count(net)) lab_text_say(t, "  classes     ");
    for (i = 0; i < nmz_net_class_count(net); i++) lab_text_say(t, " %d=%s", i + 1, nmz_net_class_name(net, i));
    if (nmz_net_class_count(net)) lab_text_say(t, "\n");
    return 0;
}
