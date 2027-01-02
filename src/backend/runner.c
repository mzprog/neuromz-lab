/* runner.c — a run of a model: its command, as Lab shows it, run by the neuromz program's command layer, here or by a
 * server; what came of it is read from what the command printed and from its result in JSON. */
#include "runner.h"

#include "../format.h"
#include "asking.h"
#include "json.h"
#include "layer.h"
#include "library.h"
#include "platform.h"
#include "states.h"
#include "trainer.h"

#include <SDL3/SDL.h>

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define USUAL_SEED 1 /* of the program, where not another one is drawn each time */

/* ------------------------------------------------------------ the command */

const char **lab_run_words(const lab_running *r, int *count) {
    const char *word = lab_way_command(r->way);
    const lab_command *c = &r->base.command;
    const char **all = calloc(c->count + 4, sizeof *all);
    static char views[LAB_WAY_COUNT][24];
    size_t i;
    int n = 0;
    if (!all) return NULL;
    if (!strncmp(word, "show ", 5)) { /* (the view is a word of its own) */
        snprintf(views[r->way], sizeof views[r->way], "%s", word + 5);
        all[n++] = "show";
        all[n++] = views[r->way];
    } else all[n++] = word;
    for (i = 0; i < c->count; i++) all[n++] = c->args[i];
    *count = n;
    return all;
}

char *lab_run_model(const lab_running *r) {
    char *out = NULL;
    if (r->base.is_local) return lab_trainer_find(lab_or_none(r->base.folder), lab_or_none(r->base.model));
    return lab_say(&out, "%s", lab_or_none(r->base.model)) ? NULL : out;
}

int lab_run_option_part(const lab_running *r, const char *option) {
    const lab_command *c = &r->base.command;
    size_t at = lab_command_find(c, option);
    return at < c->count ? c->parts[at] : LAB_PART_NONE;
}

/* ------------------------------------------------------------ while it runs */

typedef struct running {
    const lab_running *r;
    const volatile sig_atomic_t *stop;
    lab_run_fn fn;
    void *user;
    int stopped;
    char *phase; /* what it is at, whole (the layer's words, as it wrote them: round 5c cut them at 160 bytes) */
} running;

static void on_text(void *user, int stream, const char *text, size_t n) {
    running *x = user;
    if (stream == NMZC_OUT && n && !x->stopped) x->stopped = x->fn(NULL, text, n, x->user) != 0;
}

static void on_progress(const nmzc_progress *p, void *user) {
    running *x = user;
    lab_sent s;
    if (p->what == NMZC_PROGRESS_TEXT) lab_say(&x->phase, "%s", lab_or_none(p->text));
    else if (p->what == NMZC_PROGRESS_LINE && p->phase && !strncmp(p->phase, "pass ", 5)) { /* a ranking's passes */
        char left[40];
        lab_format_duration(p->left > 0 ? p->left : 0, left, sizeof left);
        lab_say(&x->phase, "computing, %s, time left %s", p->phase, left);
    } else if (p->what == NMZC_PROGRESS_LINE) lab_say(&x->phase, "%s", p->phase ? p->phase : "");
    else if (lab_layer_sent(p, &s)) /* (the file's name whole: round 5c cut it at 100 bytes) */
        lab_say(&x->phase, "%s %s %.0f%%", s.state == LAB_SENT_READING ? "reading" : "sending", s.file,
                s.size > 0 ? 100.0 * (double)s.done / (double)s.size : 0.0);
    else return;
    if (!x->stopped && x->phase) x->stopped = x->fn(x->phase, NULL, 0, x->user) != 0;
}

/* its job waits: Lab says so in its own words (and what it does then, the progress tells) */
static void on_job(const char *job, const char *state, const char *waiting, void *user) {
    running *x = user;
    (void)waiting;
    if (!lab_job_waits(state)) return;
    lab_say(&x->phase, "Job %s waits for its turn", job); /* (whole: round 5c cut it at 40 bytes) */
    if (!x->stopped && x->phase) x->stopped = x->fn(x->phase, NULL, 0, x->user) != 0;
}

static int on_stop(void *user) {
    running *x = user;
    if (x->r->base.is_local) lab_library_yield();
    if (!x->stopped) x->stopped = x->fn(NULL, NULL, 0, x->user) != 0;
    return x->stopped || *x->stop;
}

/* --------------------------------------------------------- what came of it */

static char *copy_text(const char *text) {
    size_t n = strlen(text);
    char *copy = malloc(n + 1);
    if (copy) memcpy(copy, text, n + 1);
    return copy;
}

static void add_number(lab_result *out, const char *name, const char *format, ...) {
    lab_number *more = realloc(out->numbers, (out->number_count + 1) * sizeof *more), x = {NULL, NULL};
    va_list args;
    if (!more) return; /* (the text has it, too) */
    out->numbers = more;
    va_start(args, format);
    if (!lab_say(&x.name, "%s", name) && !lab_vsay(&x.value, format, args)) more[out->number_count++] = x; /* (whole) */
    else free(x.name), free(x.value);
    va_end(args);
}

static int has(const json *j, const char *key) {
    const json *v = json_get(j, key);
    return v && v->kind == '0';
}

static double number_of(const json *j, const char *key) {
    const json *v = json_get(j, key);
    return v && v->kind == '0' ? strtod(v->text, NULL) : NAN;
}

static void add_accuracy(lab_result *out, const char *name, double accuracy) {
    if (isnan(accuracy)) add_number(out, name, "n/a");
    else add_number(out, name, "%.1f%%", 100 * accuracy);
}

/* the figures of a test */
static void take_test(const lab_running *r, const json *step, lab_result *out) {
    const lab_traits *t = &r->base.traits;
    const json *heads = json_get(step, "heads"), *each = json_get(step, "output_accuracy");
    size_t i;
    int shown = 0;
    if (t->draws_images) {
        add_number(out, "Images", "%s", json_text(json_get(step, "samples")));
        if (t->is_diffusion) {
            add_number(out, "Error of the noise (mse)", "%.6g", number_of(step, "loss"));
            return;
        }
        add_number(out, "Error (L1)", "%.6g", number_of(step, "loss"));
        add_number(out, "PSNR", "%.2f dB", number_of(step, "psnr"));
        add_number(out, "PSNR of the noisy images", "%.2f dB", number_of(step, "input_psnr"));
        return;
    }
    add_number(out, "Samples", "%s", json_text(json_get(step, "samples")));
    add_number(out, "Loss", "%.6g", number_of(step, "loss"));
    if (has(step, "perplexity")) add_number(out, "Perplexity", "%.3f", number_of(step, "perplexity"));
    add_accuracy(out, "Accuracy", number_of(step, "accuracy"));
    for (i = 0; heads && i < heads->count; i++) {
        const json *h = heads->items[i];
        long long first = atoll(json_text(json_get(h, "first"))), count = atoll(json_text(json_get(h, "count")));
        double right = number_of(h, "accuracy");
        char name[120], also[40] = "";
        snprintf(name, sizeof name, "Outputs %lld-%lld (%s, weight %g)", first, first + count - 1,
                 json_text(json_get(h, "kind")), number_of(h, "weight"));
        if (!isnan(right)) snprintf(also, sizeof also, ", accuracy %.1f%%", 100 * right);
        add_number(out, name, "loss %.6g%s", number_of(h, "loss"), also);
    }
    for (i = 0; each && i < each->count; i++) shown += each->items[i]->kind == '0';
    for (i = 0; each && i < each->count && shown > 1; i++) {
        char name[60];
        snprintf(name, sizeof name, "Accuracy of output %zu", i + 1);
        if (each->items[i]->kind == '0') add_number(out, name, "%.1f%%", 100 * strtod(each->items[i]->text, NULL));
    }
}

/* how often a class was taken for which */
static int take_confusion(const json *step, lab_result *out) {
    const json *rows = json_get(step, "confusion"), *names = json_get(step, "classes");
    size_t k, i, classes = rows && rows->kind == '[' ? rows->count : 0;
    if (classes < 2) return 0;
    out->confusion = calloc(classes * classes, sizeof *out->confusion);
    out->class_names = names && names->count == classes ? calloc(classes, sizeof *out->class_names) : NULL;
    if (!out->confusion) return -1;
    out->classes = (int)classes;
    for (k = 0; k < classes; k++)
        for (i = 0; i < classes && i < rows->items[k]->count; i++)
            out->confusion[k * classes + i] = atoll(json_text(rows->items[k]->items[i]));
    for (k = 0; out->class_names && k < classes; k++) /* (whole) */
        if (lab_say(&out->class_names[k].name, "%s", json_text(names->items[k])) ||
            lab_say(&out->class_names[k].value, "%s", ""))
            return -1; /* (lab_result_clear frees them) */
    return 0;
}

/* The outputs of a sample, as the program prints them: "output:  0.95" or "output:  cat 0.9000  dog 0.1000", then
 * "predicted class: cat (90.0%)   true class: dog". Each becomes an object of the output, and of one sample the
 * figures, too. */
static void take_outputs(const char *text, int is_one, lab_json *said, lab_result *out) {
    const char *line;
    int is_open = 0;
    size_t rows = 0;
    lab_json_open(said, '[');
    for (line = text; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        size_t n = strcspn(line, "\n");
        char *row = malloc(n + 1), **words = malloc((n / 2 + 1) * sizeof *words), *at, number[24];
        size_t count = 0, k; /* (the outputs of a sample) */
        int named;
        if (!row || !words) { /* (the text has it, too) */
            free(row);
            free(words);
            continue;
        }
        if (!strncmp(line, "predicted class: ", 17) && is_open) {
            char *true_at;
            snprintf(row, n + 1, "%.*s", (int)(n - 17), line + 17);
            true_at = strstr(row, "   true class: ");
            if (true_at) *true_at = '\0';
            lab_json_key(said, "Predicted class");
            lab_json_string(said, row);
            if (is_one) add_number(out, "Predicted class", "%s", row);
            if (true_at) {
                lab_json_key(said, "True class");
                lab_json_string(said, true_at + 15);
                if (is_one) add_number(out, "True class", "%s", true_at + 15);
            }
            free(row);
            free(words);
            continue;
        }
        if (strncmp(line, "output:", 7)) {
            free(row);
            free(words);
            continue;
        }
        if (is_open) lab_json_close(said, '}');
        snprintf(row, n + 1, "%.*s", (int)(n - 7), line + 7); /* (the whole line: a word of it is at least 2 bytes) */
        for (at = strtok(row, " "); at; at = strtok(NULL, " ")) words[count++] = at;
        named = count > 1 && count % 2 == 0 && strtod(words[0], &at) == 0 && at == words[0];
        lab_json_open(said, '{');
        is_open = 1;
        rows++;
        for (k = 0; k < count; k += named ? 2 : 1) {
            const char *name = named ? words[k] : number, *value = named ? words[k + 1] : words[k];
            if (!named) snprintf(number, sizeof number, count > 1 ? "Output %zu" : "Output", k + 1);
            lab_json_key(said, name);
            lab_json_number(said, value);
            if (is_one) add_number(out, name, "%s", value);
        }
        free(row);
        free(words);
    }
    if (is_open) lab_json_close(said, '}');
    lab_json_close(said, ']');
    (void)rows;
}

/* what a generation wrote, as the result has it */
/* the text that the model went on with: the program's text is the prompt and that */
static const char *went_on(const char *text, const char *prompt) {
    size_t n = prompt ? strlen(prompt) : 0;
    return n && !strncmp(text, prompt, n) ? text + n : text;
}

/* (round 6d) with --context NAME the model read `read`, the items before the text (NULL: none): what came after it,
 * or after the text */
static const char *went_on_read(const char *text, const char *prompt, const char *read) {
    const char *after = went_on(text, read);
    return after != text ? after : went_on(text, prompt);
}

/* the text a model wrote, as the program printed it: after the prompt, without the line's end that it adds */
static void say_printed(lab_json *said, const char *printed, const char *prompt, const char *read) {
    const char *text = went_on_read(printed, prompt, read);
    size_t n = strlen(text);
    char *copy;
    if (n && text[n - 1] == '\n') n--;
    copy = malloc(n + 1);
    if (!copy) return;
    memcpy(copy, text, n);
    copy[n] = '\0';
    lab_json_string(said, copy);
    free(copy);
}

/* a text model's result: its step's texts or items; else (out of --json the step has no `text`) what it printed */
static void take_written(const json *step, const char *prompt, const char *printed, lab_json *said) {
    const char *read = json_get(step, "prompt") ? json_text(json_get(step, "prompt")) : NULL;
    const json *texts = json_get(step, "texts"), *items = json_get(step, "items");
    size_t i;
    if (items || texts) {
        lab_json_open(said, '[');
        for (i = 0; items && i < items->count; i++) {
            const json *known = json_get(items->items[i], "known");
            lab_json_open(said, '{');
            lab_json_key(said, "text");
            lab_json_string(said, json_text(json_get(items->items[i], "text")));
            lab_json_key(said, "in-training-data");
            lab_json_bool(said, known && known->kind == 't');
            lab_json_close(said, '}');
        }
        for (i = 0; texts && i < texts->count; i++) {
            lab_json_open(said, '{');
            lab_json_key(said, "seed");
            lab_json_number(said, json_text(json_get(texts->items[i], "seed")));
            lab_json_key(said, "text");
            lab_json_string(said, went_on_read(json_text(json_get(texts->items[i], "text")), prompt, read));
            lab_json_close(said, '}');
        }
        lab_json_close(said, ']');
    } else if (json_get(step, "text")) {
        lab_json_string(said, went_on_read(json_text(json_get(step, "text")), prompt, read));
    } else if (*printed) {
        say_printed(said, printed, prompt, read);
    }
}

/* (round 6d) the items of --context COLLECTION that came before the text, in the notes: "Context: 3 items of notes
 * (exact search)", then each "1. item 12 · 0.8731 · notes.txt:3", as the program lists them at a terminal */
static void take_context(const json *step, lab_result *out) {
    const json *c = json_get(step, "context"), *items = json_get(c, "items"), *dropped = json_get(c, "dropped");
    lab_text t = {0};
    size_t i, n = items && items->kind == '[' ? items->count : 0;
    if (!c || c->kind != '{') return;
    lab_text_say(&t, "%sContext: %zu item%s of collection %s (%s search)\n", out->notes ? out->notes : "", n,
                 n == 1 ? "" : "s", json_text(json_get(c, "collection")), json_text(json_get(c, "search")));
    for (i = 0; i < n; i++) {
        const json *it = items->items[i];
        const char *source = json_text(json_get(it, "source"));
        lab_text_say(&t, "  %zu. item %s · %.4f · ", i + 1, json_text(json_get(it, "id")),
                     strtod(json_text(json_get(it, "score")), NULL));
        if (*source) lab_text_say(&t, "%s:%s\n", source, json_text(json_get(it, "line")));
        else lab_text_say(&t, "a text\n");
    }
    if (dropped && dropped->kind == '[' && dropped->count) {
        lab_text_say(&t, "  Left out, as they did not fit the model's window with the text:");
        for (i = 0; i < dropped->count; i++) lab_text_say(&t, " item %s", json_text(dropped->items[i]));
        lab_text_say(&t, "\n");
    }
    if (!t.is_broken && t.s) {
        free(out->notes);
        out->notes = copy_text(t.s);
    }
    lab_text_free(&t);
}

static int add_file(lab_result *out, const char *path, int keep) {
    lab_written *more;
    if (!*path) return 0;
    more = realloc(out->files, (out->file_count + 1) * sizeof *more);
    if (!more) return -1;
    out->files = more;
    more += out->file_count++;
    memset(more, 0, sizeof *more);
    more->path = lab_platform_resolve(path, "");
    if (!more->path) {
        out->file_count--;
        return -1;
    }
    if (keep) { /* (another run may write another image there) */
        size_t n = 0;
        void *bytes = SDL_LoadFile(more->path, &n);
        more->bytes = bytes ? malloc(n + 1) : NULL;
        if (more->bytes) memcpy(more->bytes, bytes, n), more->size = n;
        SDL_free(bytes);
    }
    return 0;
}

/* the files that it wrote: `file`, `files` and the `outputs` of generate */
static int take_files(const json *step, lab_result *out, lab_json *said) {
    const json *files = json_get(step, "files"), *outputs = json_get(step, "outputs");
    size_t i;
    int failed = 0;
    if (json_get(step, "file") && json_get(step, "file")->kind == '"')
        failed |= add_file(out, json_text(json_get(step, "file")), out->are_images);
    for (i = 0; files && files->kind == '[' && i < files->count; i++) {
        const json *f = files->items[i];
        failed |= add_file(out, f->kind == '"' ? json_text(f) : json_text(json_get(f, "file")), out->are_images);
    }
    for (i = 0; outputs && outputs->kind == '[' && i < outputs->count; i++)
        if (json_get(outputs->items[i], "file"))
            failed |= add_file(out, json_text(json_get(outputs->items[i], "file")), out->are_images);
    if (out->are_images && out->file_count && said) { /* (the output of a drawing is where its images are) */
        lab_json_open(said, '[');
        for (i = 0; i < out->file_count; i++) lab_json_string(said, out->files[i].path);
        lab_json_close(said, ']');
    }
    return failed;
}

/* what it says besides: its lines on the error stream, but not the error that it ended with */
static char *notes_of(const lab_layer_ran *ran) {
    const char *all = lab_text_of(&ran->err), *line;
    lab_text t = {0};
    int skip = 0;
    for (line = all; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        size_t n = strcspn(line, "\n");
        if (!strncmp(line, "error: ", 7)) skip = 1;
        else if (strncmp(line, "hint: ", 6) && strncmp(line, "  ", 2)) skip = 0;
        if (!skip && n) lab_text_say(&t, "%.*s\n", (int)n, line);
    }
    if (t.is_broken) lab_text_free(&t);
    return t.s;
}

/* the text that --file gave the model */
static int take_given(const lab_ask *a, lab_result *out) {
    char *text;
    if (!a->text_file) return 0;
    text = SDL_LoadFile(a->text_file, NULL); /* (it ends with a 0) */
    if (text && *text) out->given = copy_text(text);
    SDL_free(text);
    return 0;
}

/* a remark of the program, "(...)" on a line of its own */
static int is_remark(const char *line, size_t n) { return n >= 2 && line[0] == '(' && line[n - 1] == ')'; }

/* it names a server as HOST:PORT ("sent to server 127.0.0.1:6769"): Lab tells of its server in its own words */
static int names_server(const char *line, size_t n) {
    const char *at = line, *end = line + n;
    while ((at = strstr(at, "server ")) != NULL && at + 7 < end) {
        const char *word = at + 7, *colon;
        size_t k = strcspn(word, " ,;)\n");
        colon = memchr(word, ':', k);
        if (colon && colon + 1 < word + k && isdigit((unsigned char)colon[1])) return 1;
        at = word;
    }
    return 0;
}

/* The program's output as the result's text: what Lab shows apart is not in it. A run's (is_run) "Wrote ..." (the files
 * it wrote) and its remarks go to the notes, as Lab's own did, and all of it when the results went into files
 * (to_files); a remark that names the server is left out. A view of the model (trace, show, a ranking) is the
 * program's text as it is. NULL: nothing is left. */
static char *result_text(const char *all, int is_run, int to_files, int has_context, char **notes) {
    lab_text text = {0}, said = {0};
    const char *line;
    int in_context = 0; /* (round 6d: the items of --context NAME, as the program lists them first; the notes have them
                           from its step) */
    if (*notes) lab_text_say(&said, "%s", *notes);
    for (line = all; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        size_t n = strcspn(line, "\n");
        if (has_context && line == all && !strncmp(line, "Context: ", 9)) in_context = 1;
        else if (in_context && strncmp(line, "  ", 2)) in_context = 0;
        if (in_context) continue;
        if (!is_run) lab_text_say(&text, "%.*s%s", (int)n, line, line[n] ? "\n" : "");
        else if (is_remark(line, n) ? !names_server(line, n) : to_files || !strncmp(line, "Wrote ", 6))
            lab_text_say(&said, "%.*s\n", (int)n, line);
        else if (!is_remark(line, n)) lab_text_say(&text, "%.*s%s", (int)n, line, line[n] ? "\n" : "");
    }
    if (!said.is_broken && said.s) {
        free(*notes);
        *notes = copy_text(said.s);
    }
    lab_text_free(&said);
    if (text.is_broken || !text.s || !*text.s) {
        lab_text_free(&text);
        return NULL;
    }
    line = copy_text(text.s);
    lab_text_free(&text);
    return (char *)line;
}

/* The rows that went into the file, as the table: a file without the names of its columns (--no-out-header) is
 * given them as the program names them, out0, out1, ... NULL: it cannot be read. */
static char *table_of(const char *path, int no_header) {
    char *rows = SDL_LoadFile(path, NULL), *table = NULL; /* (it ends with a 0) */
    lab_text t = {0};
    size_t columns = 1, i;
    const char *p;
    if (!rows) return NULL;
    if (!no_header) {
        table = copy_text(rows);
        SDL_free(rows);
        return table;
    }
    for (p = rows; *p && *p != '\n' && *p != '\r'; p++) columns += *p == ',';
    for (i = 0; i < columns; i++) lab_text_say(&t, "%sout%zu", i ? "," : "", i);
    lab_text_say(&t, "\n%s", rows);
    if (!t.is_broken && t.s) table = copy_text(t.s);
    lab_text_free(&t);
    SDL_free(rows);
    return table;
}

static void take_result(const lab_running *r, const lab_ask *a, const lab_layer_ran *ran, int stopped,
                        lab_result *out) {
    const json *step = ran->step, *interrupted = json_get(step, "interrupted");
    const char *text;
    lab_json said;
    lab_json_begin_value(&said, 2); /* (in the list of the runs) */
    out->are_images = r->way == LAB_WAY_DRAW || r->way == LAB_WAY_IMAGE;
    out->notes = notes_of(ran);
    out->text = result_text(lab_text_of(&ran->out), r->way < LAB_WAY_IMPORTANCE, /* (the Run page's ways) */
                            a->out && (r->way == LAB_WAY_WRITE || r->way == LAB_WAY_DRAW || r->way == LAB_WAY_IMAGE ||
                                       r->way == LAB_WAY_FILE),
                            r->way == LAB_WAY_WRITE && json_get(step, "context") != NULL, &out->notes);
    text = out->text ? out->text : "";
    out->is_stopped = stopped || (interrupted && interrupted->kind == 't');
    out->seed = has(step, "seed") ? strtoull(json_text(json_get(step, "seed")), NULL, 10)
                : a->o.has_seed ? a->o.seed : USUAL_SEED;
    snprintf(out->job, sizeof out->job, "%s", lab_layer_job(ran)[0] ? lab_layer_job(ran) : ran->followed);
    if (ran->detached && out->job[0]) { /* stopped while it waited for the job: that goes on */
        lab_text goes = {0};
        /* (with the server as the layer names it, "server HOST:PORT": round 5c said "on the server") */
        lab_text_say(&goes, "%sJob %s goes on on %s: its page has the %s when it is done\n",
                     out->notes ? out->notes : "", out->job, ran->where.n ? lab_text_of(&ran->where) : "the server",
                     r->way == LAB_WAY_IMPORTANCE ? "ranking" : "rows");
        if (!goes.is_broken && goes.s) {
            free(out->notes);
            out->notes = copy_text(goes.s);
        }
        lab_text_free(&goes);
    }
    take_given(a, out);
    switch (r->way) {
    case LAB_WAY_WRITE: /* (round 6d: with --context COLLECTION the model read "prompt", the items before the text) */
        take_written(step, a->text, text, &said);
        take_context(step, out);
        break;
    case LAB_WAY_NUMBERS:
    case LAB_WAY_SAMPLE: take_outputs(text, 1, &said, out); break;
    case LAB_WAY_ROWS: take_outputs(text, 0, &said, out); break;
    case LAB_WAY_FILE:
        if (a->out) out->table = table_of(a->out, a->no_out_header);
        break;
    case LAB_WAY_TEST:
        take_test(r, step, out);
        take_confusion(step, out);
        break;
    default: break;
    }
    take_files(step, out, out->are_images ? &said : NULL);
    if (said.out.s && !said.out.is_broken && said.out.n) out->output = said.out.s;
    else lab_text_free(&said.out);
}

/* the part of the form that a server's refusal is about, as far as its words tell */
static int find_part(const lab_running *r, const lab_layer_ran *ran) {
    static const char *const words[][2] = {
        {"keep_alive", "--keep-alive"}, {"tag", "--tag"},         {"batch ", "--queue-batch"}, {"cuda", "--device"},
        {"device", "--device"},         {"noise", "--noise"},     {"window", "--window"},      {"inputs", "--inputs"},
        {"targets", "--targets"},       {"gpu_driver", "--gpu-driver"}, {"sample", "--sample"}, {"image", "--image"},
        {"context", "--context"},       {"length", "--length"},   {"new_only", "--new-only"},  {"steps", "--steps"},
    };
    size_t i;
    if (!ran->reached || ran->code <= 0) return LAB_PART_NONE;
    for (i = 0; i < sizeof words / sizeof words[0]; i++)
        if (strstr(lab_text_of(&ran->error), words[i][0]) && lab_run_option_part(r, words[i][1]) != LAB_PART_NONE)
            return lab_run_option_part(r, words[i][1]);
    return LAB_PART_NONE;
}

/* ---------------------------------------------------------------- the run */

int lab_runner_run(const lab_config *c, const lab_running *r, const volatile sig_atomic_t *stop, lab_run_fn fn,
                   void *user, lab_result **out, int *part, char **err) {
    lab_login l = {c->profile, c->password, NULL};
    lab_ask *a = calloc(1, sizeof *a);
    lab_startable checked;
    lab_layer_calls calls = {0};
    lab_layer_ran ran;
    running x = {0};
    char *model = NULL; /* (whole: a path has any length) */
    const char **words = NULL;
    int count = 0, failed = -1;
    *part = LAB_PART_NONE;
    *out = calloc(1, sizeof **out);
    if (!a || !*out) {
        lab_say(err, "Out of memory");
    } else if (lab_ask_read(a, r, &checked)) {
        lab_say(err, "%s", checked.error);
        *part = checked.part;
    } else if ((words = lab_run_words(r, &count)) == NULL || (model = lab_run_model(r)) == NULL) {
        lab_say(err, "Out of memory");
    } else {
        x.r = r;
        x.stop = stop;
        x.fn = fn;
        x.user = user;
        calls.user = &x;
        calls.text = on_text;
        calls.progress = on_progress;
        calls.job = on_job;
        calls.stop_flag = stop; /* (a job's wait, too) */
        calls.stop = on_stop;
        if (r->way == LAB_WAY_COMPARE) { /* (the first of the models that it compares is the run's) */
            memmove(words + 2, words + 1, (size_t)(count - 1) * sizeof *words);
            words[1] = model;
            count++;
        }
        fn(r->base.is_local ? "reading the model" : "asking the server", NULL, 0, user);
        if (r->base.is_local) lab_library_lock();
        failed = lab_layer_run_words(&l, r->base.is_local ? "" : c->project, r->way == LAB_WAY_COMPARE ? "" : model,
                                     count, words, &calls, &ran);
        if (r->base.is_local) lab_library_unlock();
        take_result(r, a, &ran, x.stopped || *stop, *out);
        if (failed && (x.stopped || *stop) && !ran.reached) failed = 0; /* (it was stopped before its end) */
        if (failed) {
            lab_say(err, "%s", lab_text_of(&ran.error));
            *part = find_part(r, &ran);
            if (*part == LAB_PART_NONE && strstr(lab_text_of(&ran.error), model) && r->base.is_local) *part = LAB_PART_MODEL;
        }
        lab_layer_ran_free(&ran);
    }
    free(x.phase);
    free(words);
    free(model);
    if (a) lab_ask_free(a);
    free(a);
    return failed ? -1 : 0;
}
