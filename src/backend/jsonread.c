/* jsonread.c — a text in JSON, read strictly. */
#include "jsonread.h"

#include <SDL3/SDL.h>

#include <stdlib.h>
#include <string.h>

static json *read_value(const char **p, int repeats);

static void skip(const char **p) { *p += strspn(*p, " \t\r\n"); }

static int take(const char **p, char c) {
    skip(p);
    if (**p != c) return 0;
    ++*p;
    return 1;
}

static int read_hex(const char **p, unsigned *out) {
    char digits[5] = "", *end;
    size_t i;
    for (i = 0; i < 4 && (*p)[i]; i++) digits[i] = (*p)[i];
    if (strspn(digits, "0123456789abcdefABCDEF") != 4) return 0;
    *out = (unsigned)strtoul(digits, &end, 16);
    *p += 4;
    return 1;
}

/* the bytes of a string, behind its opening quote, up to its closing quote (or where it is broken) */
static size_t string_length(const char *p) {
    const char *at = p;
    while (*at && *at != '"' && (unsigned char)*at >= 0x20) at += at[0] == '\\' && at[1] ? 2 : 1;
    return (size_t)(at - p);
}

/* behind the opening quote; to free. (round 6d) The string is measured once: it measured all the text behind it, for
 * each of its bytes, and a long result (a model trained for many epochs) took seconds to read. */
static char *read_string(const char **p) {
    const char *end = *p + string_length(*p);
    char *out = malloc((size_t)(end - *p) + 1), *to = out; /* (what it means is no longer than how it is written) */
    while (out && **p != '"') {
        static const char codes[] = "\"\\/bfnrt", means[] = "\"\\/\b\f\n\r\t";
        const char *at;
        unsigned c;
        size_t left = (size_t)(end - *p);
        if ((unsigned char)**p < 0x20) break; /* (the end, too) */
        if (**p != '\\') {
            const char *from = *p;
            if (SDL_StepUTF8(p, &left) == SDL_INVALID_UNICODE_CODEPOINT && strncmp(from, "\xef\xbf\xbd", 3)) break;
            memcpy(to, from, (size_t)(*p - from));
            to += *p - from;
            continue;
        }
        ++*p;
        if (**p == 'u') {
            ++*p;
            if (!read_hex(p, &c) || c >= 0x80) break; /* (Lab writes others as they are) */
            *to++ = (char)c;
            continue;
        }
        at = **p ? strchr(codes, **p) : NULL;
        if (!at) break;
        *to++ = means[at - codes];
        ++*p;
    }
    if (out && **p == '"') {
        ++*p;
        *to = '\0';
        return out;
    }
    free(out);
    return NULL;
}

static size_t count_digits(const char *p) { return strspn(p, "0123456789"); }

static int read_number(const char **p, json *j) {
    const char *from = *p, *at = from + (*from == '-');
    size_t n = count_digits(at);
    if (!n || (n > 1 && *at == '0')) return 0;
    at += n;
    if (*at == '.') {
        n = count_digits(at + 1);
        if (!n) return 0;
        at += 1 + n;
    }
    if (*at == 'e' || *at == 'E') {
        at += 1 + (at[1] == '+' || at[1] == '-');
        n = count_digits(at);
        if (!n) return 0;
        at += n;
    }
    j->text = SDL_strndup(from, (size_t)(at - from));
    *p = at;
    return 1;
}

static int add(json *j, json *item) {
    json **more = item ? realloc(j->items, (j->count + 1) * sizeof *more) : NULL;
    if (!more) {
        json_free(item);
        return 0;
    }
    j->items = more;
    more[j->count++] = item;
    return 1;
}

static int read_items(const char **p, json *j, int repeats) {
    char end = j->kind == '{' ? '}' : ']';
    if (take(p, end)) return 1;
    do {
        char *key = NULL;
        json *item;
        if (j->kind == '{') {
            key = take(p, '"') ? read_string(p) : NULL;
            if (!key || !take(p, ':') || (!repeats && json_get(j, key))) {
                free(key);
                return 0;
            }
        }
        item = read_value(p, repeats);
        if (item) item->key = key;
        else free(key);
        if (!add(j, item)) return 0;
    } while (take(p, ','));
    return take(p, end);
}

static json *read_value(const char **p, int repeats) {
    json *j = calloc(1, sizeof *j);
    int is_ok = 0;
    if (!j) return NULL;
    skip(p);
    j->kind = **p;
    if (**p == '{' || **p == '[') {
        ++*p;
        is_ok = read_items(p, j, repeats);
    } else if (**p == '"') {
        ++*p;
        j->text = read_string(p);
        is_ok = j->text != NULL;
    } else if (!strncmp(*p, "true", 4) || !strncmp(*p, "null", 4) || !strncmp(*p, "false", 5)) {
        *p += **p == 'f' ? 5 : 4;
        is_ok = 1;
    } else {
        j->kind = '0';
        is_ok = read_number(p, j);
    }
    if (is_ok) return j;
    json_free(j);
    return NULL;
}

static json *read_all(const char *text, int repeats) {
    const char *p = text;
    json *j = read_value(&p, repeats);
    skip(&p);
    if (!*p) return j;
    json_free(j);
    return NULL;
}

json *json_read(const char *text) { return read_all(text, 0); }
json *json_read_repeats(const char *text) { return read_all(text, 1); }

void json_free(json *j) {
    size_t i;
    if (!j) return;
    for (i = 0; i < j->count; i++) json_free(j->items[i]);
    free(j->items);
    free(j->key);
    free(j->text);
    free(j);
}

const json *json_at(const json *j, size_t i) { return j && i < j->count ? j->items[i] : NULL; }

const json *json_get(const json *j, const char *key) {
    size_t i;
    for (i = 0; j && i < j->count; i++)
        if (j->items[i]->key && !strcmp(j->items[i]->key, key)) return j->items[i];
    return NULL;
}

const char *json_text(const json *j) { return j && j->text ? j->text : ""; }
