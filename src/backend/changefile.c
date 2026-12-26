/* changefile.c — what is changed in a model's file on this computer: the NeuroMZ library does it, as for the neuromz
 * program with `-m FILE ... -o FILE`. */
#include "changefile.h"

#include "command.h"
#include "library.h"
#include "platform.h"
#include "trainer.h"

#include <SDL3/SDL_filesystem.h>
#include <neuromz.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_change_is_of_file(lab_change_kind kind) {
    return kind == LAB_CHANGE_COPY || kind == LAB_CHANGE_GROW || kind == LAB_CHANGE_REINIT || kind == LAB_CHANGE_SET;
}

/* ------------------------------------------------------------- a setting */

const char *lab_read_length(const char *value, long long *out) {
    char *end;
    *out = 0;
    if (!strcmp(value, "none")) return NULL;
    *out = strtoll(value, &end, 10);
    if (*value && !*end && *out >= 1 && *out <= 100000000) return NULL;
    return "The length is a number of characters or tokens, 1 or more, or none";
}

const char *lab_read_temperature(const char *value, double *out) {
    char *end;
    *out = 0;
    if (!strcmp(value, "none")) return NULL;
    *out = strtod(value, &end);
    return *value && !*end && *out > 0 && *out <= 1000 ? NULL : "The temperature is a number above 0, or none";
}

/* one that is for writing text. 1 = it is none of these; 0 = ok; -1 = err says why not, or stays "" when the library
 * does */
static int set_writing(nmz_net *net, const char *name, const char *value, char *err, size_t errn) {
    static const char *const names[] = {"length", "temperature", "end", "chat-user", "chat-agent"};
    const char *wrong = NULL;
    char text[1000];
    long long length;
    double temperature;
    size_t i = 0;
    while (i < sizeof names / sizeof *names && strcmp(names[i], name)) i++;
    if (i == sizeof names / sizeof *names) return 1;
    if (!nmz_net_vocab(net) && !nmz_net_tokenizer(net)) wrong = "Only a model that writes text has this setting";
    snprintf(text, sizeof text, "%s", value);
    lab_text_unescape(text);
    if (i == 0 && !wrong && !(wrong = lab_read_length(value, &length)))
        return nmz_net_set_gen_length(net, (int)length) == NMZ_OK ? 0 : -1;
    if (i == 1 && !wrong && !(wrong = lab_read_temperature(value, &temperature)))
        return nmz_net_set_gen_temperature(net, (float)temperature) == NMZ_OK ? 0 : -1;
    if (wrong) snprintf(err, errn, "%s", wrong);
    if (wrong) return -1;
    if (i == 2) return nmz_net_set_gen_end(net, text) == NMZ_OK ? 0 : -1;
    return (i == 3 ? nmz_net_set_chat_user(net, text) : nmz_net_set_chat_agent(net, text)) == NMZ_OK ? 0 : -1;
}

static int set(nmz_net *net, const char *name, const char *value, char *err, size_t errn) {
    nmz_norm norm;
    int failed = set_writing(net, name, value, err, errn);
    if (failed <= 0) return failed;
    if (!strcmp(name, "normalize"))
        return nmz_norm_parse(value, &norm) == NMZ_OK && nmz_net_set_normalization(net, norm) == NMZ_OK ? 0 : -1;
    return nmz_net_set_train_setting(net, name, value) == NMZ_OK ? 0 : -1;
}

/* ------------------------------------------------------------- the change */

/* the new file that the change makes. 0 = ok; -1 = it is there already */
static int find_new(const lab_change *c, char *out, size_t n, char *err, size_t errn) {
    lab_platform_resolve(c->other, c->project, out, n);
    if (!SDL_GetPathInfo(out, NULL) || (c->kind == LAB_CHANGE_COPY && c->flag)) return 0;
    snprintf(err, errn, "%s is there already", out);
    return -1;
}

static int change(const lab_change *c, const char *path, const char *new_path, char *err, size_t errn) {
    nmz_net *net = NULL;
    int failed;
    if (c->kind == LAB_CHANGE_COPY)
        return nmz_file_copy(path, new_path, c->number ? NMZ_SAVE_NO_OPTIMIZER : 0) == NMZ_OK ? 0 : -1;
    failed = nmz_net_load(&net, path) != NMZ_OK;
    if (!failed && c->kind == LAB_CHANGE_GROW) failed = nmz_net_grow(net, (int)c->number) != NMZ_OK;
    if (!failed && c->kind == LAB_CHANGE_REINIT)
        failed = nmz_net_reinit(net, c->number >= 0 ? (uint64_t)c->number : nmz_random_seed()) != NMZ_OK;
    if (!failed && c->kind == LAB_CHANGE_SET) failed = set(net, c->other, c->value, err, errn);
    failed = failed || nmz_net_save(net, *new_path ? new_path : path) != NMZ_OK;
    if (failed && !*err) snprintf(err, errn, "%s", nmz_last_error());
    nmz_net_free(net);
    return failed ? -1 : 0;
}

int lab_change_file(const lab_change *c, char *err, size_t errn) {
    char path[1200], new_path[1200] = "";
    int failed, makes_one = c->kind == LAB_CHANGE_COPY || (c->kind == LAB_CHANGE_GROW && *c->other);
    *err = '\0';
    lab_trainer_find(c->project, c->name, path, sizeof path);
    if (makes_one && find_new(c, new_path, sizeof new_path, err, errn)) return -1;
    lab_library_lock();
    failed = change(c, path, new_path, err, errn);
    if (failed && !*err) snprintf(err, errn, "%s", nmz_last_error());
    lab_library_unlock();
    return failed;
}
