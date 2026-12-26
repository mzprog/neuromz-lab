/* json.c — a text in JSON. */
#include "json.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void add(lab_json *j, const char *s) { lab_text_add(&j->out, s, strlen(s)); }

static void new_line(lab_json *j) {
    int i;
    add(j, "\n");
    for (i = 0; i < j->depth; i++) add(j, "  ");
}

/* before a value: what divides it from the one before it */
static void begin(lab_json *j) {
    if (!j->is_value) {
        if (j->has_one) add(j, ",");
        if (j->depth) new_line(j);
    }
    j->is_value = 0;
    j->has_one = 1;
}

void lab_json_begin_value(lab_json *j, int depth) {
    memset(j, 0, sizeof *j);
    j->depth = depth;
    j->is_value = 1;
}

void lab_json_open(lab_json *j, char bracket) {
    begin(j);
    lab_text_add(&j->out, &bracket, 1);
    j->depth++;
    j->has_one = 0;
}

void lab_json_close(lab_json *j, char bracket) {
    j->depth--;
    if (j->has_one) new_line(j);
    lab_text_add(&j->out, &bracket, 1);
    j->has_one = 1;
}

static void add_quoted(lab_json *j, const char *text) {
    size_t left = strlen(text);
    const char *p = text;
    add(j, "\"");
    while (left) {
        const char *before = p;
        Uint32 c = SDL_StepUTF8(&p, &left);
        char code[8];
        if (!c) break;
        if (c == '"' || c == '\\') add(j, "\\");
        if (c == '\n') add(j, "\\n");
        else if (c == '\t') add(j, "\\t");
        else if (c == '\r') add(j, "\\r");
        else if (c < 0x20) {
            snprintf(code, sizeof code, "\\u%04x", (unsigned)c);
            add(j, code);
        } else if (c == SDL_INVALID_UNICODE_CODEPOINT) add(j, "\xef\xbf\xbd");
        else lab_text_add(&j->out, before, (size_t)(p - before));
    }
    add(j, "\"");
}

void lab_json_key(lab_json *j, const char *key) {
    begin(j);
    add_quoted(j, key);
    add(j, ": ");
    j->is_value = 1;
}

void lab_json_string(lab_json *j, const char *text) {
    begin(j);
    add_quoted(j, text);
}

static size_t count_digits(const char *p) { return strspn(p, "0123456789"); }

/* It is a number as JSON writes them. */
static int is_number(const char *p) {
    size_t n;
    if (*p == '-') p++;
    n = count_digits(p);
    if (!n || (*p == '0' && n > 1)) return 0;
    p += n;
    if (*p == '.') {
        n = count_digits(++p);
        if (!n) return 0;
        p += n;
    }
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '+' || *p == '-') p++;
        n = count_digits(p);
        if (!n) return 0;
        p += n;
    }
    return !*p;
}

void lab_json_number(lab_json *j, const char *text) {
    char own[40], *end;
    double value;
    if (is_number(text)) {
        begin(j);
        add(j, text);
        return;
    }
    value = strtod(text, &end); /* (".5" is one, too) */
    if (end == text || *end || !isfinite(value)) {
        lab_json_string(j, text);
        return;
    }
    snprintf(own, sizeof own, "%.15g", value);
    if (strtod(own, NULL) != value) snprintf(own, sizeof own, "%.17g", value);
    begin(j);
    add(j, own);
}

void lab_json_unsigned(lab_json *j, unsigned long long n) {
    char text[32];
    snprintf(text, sizeof text, "%llu", n);
    lab_json_raw(j, text);
}

void lab_json_bool(lab_json *j, int is_true) { lab_json_raw(j, is_true ? "true" : "false"); }
void lab_json_null(lab_json *j) { lab_json_raw(j, "null"); }

void lab_json_raw(lab_json *j, const char *value) {
    begin(j);
    add(j, value);
}
