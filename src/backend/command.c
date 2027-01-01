/* command.c — the arguments of a command, and where in the form each comes from. */
#include "command.h"

#include "server.h"

#include <neuromz_client.h>

#include <stdlib.h>
#include <string.h>

static int make_room(lab_command *c) {
    size_t room = c->room ? c->room * 2 : 32;
    char **args;
    int *parts;
    if (c->count < c->room) return 1;
    args = realloc(c->args, room * sizeof *args);
    if (args) c->args = args;
    parts = realloc(c->parts, room * sizeof *parts);
    if (parts) c->parts = parts;
    if (args && parts) c->room = room;
    return args && parts;
}

void lab_command_add(lab_command *c, const char *text, int part) {
    if (make_room(c) && lab_copy_text(&c->args[c->count], text)) c->parts[c->count++] = part;
    else c->is_broken = 1;
}

void lab_command_copy(lab_command *to, const lab_command *from, lab_keep_fn keep, void *user) {
    size_t i;
    for (i = 0; i < from->count; i++)
        if (!keep || keep(from, i, user)) lab_command_add(to, from->args[i], from->parts[i]);
    to->is_broken |= from->is_broken;
}

void lab_command_replace(lab_command *c, size_t i, const char *text) {
    char *copy;
    if (!lab_copy_text(&copy, text)) {
        c->is_broken = 1;
        return;
    }
    free(c->args[i]);
    c->args[i] = copy;
}

size_t lab_command_find(const lab_command *c, const char *text) {
    size_t i = 0;
    while (i < c->count && strcmp(c->args[i], text)) i++;
    return i;
}

void lab_command_free(lab_command *c) {
    size_t i;
    for (i = 0; i < c->count; i++) free(c->args[i]);
    free(c->args);
    free(c->parts);
    memset(c, 0, sizeof *c);
}

/* (round 6c) a typed text as the neuromz program reads it: the command layer's own reading (nmzc_text_unescape), so
 * that Lab and the program read a text alike */
char *lab_typed_text(const char *typed, size_t *n) {
    char *bytes = nmzc_text_unescape(typed, n), *out;
    size_t len;
    if (!bytes) return NULL;
    len = n ? *n : strlen(bytes);
    out = malloc(len + 1); /* (Lab's own memory: freed with free, as all of Lab's texts) */
    if (out) {
        memcpy(out, bytes, len);
        out[len] = '\0';
    }
    nmzc_free(bytes);
    return out;
}

/* In a text \n is a line break, and \\ a backslash; any other backslash is one (the layer's reading: it is never
 * longer than the text). Without memory for it the text stays as it is: 0 then, else 1. */
int lab_text_unescape(char *text) {
    size_t n = 0;
    char *bytes = lab_typed_text(text, &n);
    if (!bytes) return 0;
    memcpy(text, bytes, n + 1);
    free(bytes);
    return 1;
}

void lab_command_read_texts(lab_command *c) {
    static const char *const options[] = {"--end", "--chat-user", "--chat-agent"};
    size_t i, at;
    for (i = 0; i < sizeof options / sizeof options[0]; i++) {
        at = lab_command_find(c, options[i]) + 1;
        if (at < c->count) lab_text_unescape(c->args[at]);
    }
}

void lab_wish_set(lab_wish *w, const char *name, const char *folder) {
    free(w->name);
    free(w->folder);
    w->name = w->folder = NULL;
    if (!lab_copy_text(&w->name, name ? name : "") || !lab_copy_text(&w->folder, folder ? folder : ""))
        w->command.is_broken = 1;
}

void lab_wish_copy(lab_wish *to, const lab_wish *from) {
    *to = *from;
    memset(&to->command, 0, sizeof to->command);
    to->name = to->folder = NULL;
    lab_command_copy(&to->command, &from->command, NULL, NULL);
    lab_wish_set(to, from->name, from->folder);
}

void lab_wish_free(lab_wish *w) {
    lab_command_free(&w->command);
    free(w->name);
    free(w->folder);
    w->name = w->folder = NULL;
}
