/* limits_test.c — what Lab reads and keeps has no fixed number of parts and no fixed length: each case is past what Lab
 * held before (16 settings, 4 devices, a fixed number of facts, texts of a few hundred bytes), and all of it is
 * there, whole, also in the copy that the window gets. No server and no window: the readers get what a server could
 * send. Paths and tags too (round 5c): a path longer than the 1,100 or 1,200 bytes Lab held of one, and more tags than
 * 4, longer than 24 characters. What Lab holds goes when nothing has it (round 5d, A6), and the numbers, texts and
 * models of a run past the bounds Lab had of its own (B1, B2).
 *
 *   limits_test DIR (a folder of its own, for the files of the paths) */
#include "backend/asking.h"
#include "backend/chore.h"
#include "backend/order.h"
#include "backend/platform.h"
#include "backend/server.h"
#include "backend/sources.h"
#include "backend/text.h"
#include "backend/trainer.h"
#include "jobcells.h"
#include "spec.h"
#include "testing.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* a text of n bytes, of the letter c, with its number at the start: to free */
static char *long_text(size_t n, char c, int number) {
    char *s = malloc(n + 1);
    int k;
    if (!s) return NULL;
    memset(s, c, n);
    s[n] = '\0';
    k = snprintf(s, n + 1, "%d:", number);
    if (k > 0 && (size_t)k < n) s[k] = c; /* (snprintf's end) */
    return s;
}

/* 20 settings, as `settings.show` gives them; the source of the last one is 90 bytes */
static void check_settings(void) {
    nmzp_buf b;
    nmzp_mw w;
    nmzp_val *all;
    lab_setting *read = NULL;
    size_t count = 99, i;
    char err[200], name[32], source[100];
    nmzp_buf_init(&b);
    nmzp_mw_init(&w, &b);
    nmzp_mw_map(&w);
    nmzp_mw_key(&w, "settings");
    nmzp_mw_map(&w);
    for (i = 0; i < 20; i++) {
        snprintf(name, sizeof name, "setting_%02d", (int)i);
        if (i == 19) snprintf(source, sizeof source, "project:%086d", 0);
        else snprintf(source, sizeof source, "system");
        nmzp_mw_key(&w, name);
        nmzp_mw_map(&w);
        nmzp_mw_kint(&w, "value", (long long)i * 1000);
        nmzp_mw_kstr(&w, "source", source);
        nmzp_mw_end_map(&w);
    }
    nmzp_mw_end_map(&w);
    nmzp_mw_end_map(&w);
    CHECK(nmzp_mw_done(&w) == 0 && !b.oom);
    all = nmzp_decode(b.data, b.len, err, sizeof err);
    CHECK(all != NULL);
    CHECK(lab_read_settings(nmzp_get(all, "settings"), &read, &count) == 0 && read && count == 20);
    for (i = 0; read && i < count; i++) {
        char value[32];
        snprintf(name, sizeof name, "setting_%02d", (int)i);
        snprintf(value, sizeof value, "%d", (int)i * 1000);
        CHECK(same_text(read[i].name, name) && same_text(read[i].value, value));
    }
    snprintf(source, sizeof source, "project:%086d", 0);
    CHECK(read && same_text(read[19].source, source));
    free(read);
    nmzp_val_free(all);
    nmzp_buf_free(&b);
}

/* 6 devices, with descriptions and reasons of 2,000 bytes: the window's copy has them whole */
static void check_devices(void) {
    lab_device all[6], *copy;
    size_t i;
    memset(all, 0, sizeof all);
    for (i = 0; i < 6; i++) {
        snprintf(all[i].name, sizeof all[i].name, "cuda:%d", (int)i);
        all[i].description = long_text(2000, 'd', (int)i);
        all[i].reason = long_text(2000 + i, 'r', (int)i);
        CHECK(all[i].description && all[i].reason);
    }
    copy = lab_devices_copy(all, 6);
    CHECK(copy != NULL);
    for (i = 0; copy && i < 6; i++) {
        CHECK(same_text(copy[i].name, all[i].name) && copy[i].description != all[i].description);
        CHECK(same_text(copy[i].description, all[i].description) && same_text(copy[i].reason, all[i].reason));
    }
    lab_devices_free(copy, 6);
    for (i = 0; i < 6; i++) {
        free(all[i].description);
        free(all[i].reason);
    }
}

/* A job with 100 facts, a fact of 5,000 bytes, and what it waits for, its failure and a target of a rank as long:
 * all of them are in the copy. */
static void check_job(void) {
    lab_job_details *d = calloc(1, sizeof *d), *copy;
    char *big = long_text(5000, 'x', 0);
    size_t i;
    CHECK(d && big);
    if (!d || !big) return;
    for (i = 0; i < 100; i++)
        CHECK(lab_fact_add(&d->facts, &d->fact_count, "Fact", "%d: %s", (int)i, i == 99 ? big : "") == 0);
    CHECK(lab_fact_add(&d->notes, &d->note_count, big, "%s", big) == 0);
    CHECK(lab_say(&d->waits_for, "%s", big) == 0 && lab_say(&d->failure, "failed: %s", big) == 0);
    d->ranks = calloc(1, sizeof *d->ranks);
    CHECK(d->ranks && lab_say(&d->ranks[0].name, "%s", big) == 0 && lab_say(&d->ranks[0].targets, "%s", big) == 0);
    d->rank_count = d->ranks ? 1 : 0;
    copy = lab_job_details_copy(d);
    CHECK(copy && copy->fact_count == 100 && copy->note_count == 1 && copy->rank_count == 1);
    if (copy && copy->fact_count == 100) {
        char want[5100];
        snprintf(want, sizeof want, "99: %s", big);
        CHECK(same_text(copy->facts[99].value, want) && same_text(copy->facts[0].value, "0: "));
        CHECK(same_text(copy->notes[0].name, big) && same_text(copy->notes[0].value, big));
        CHECK(same_text(copy->waits_for, big) && strlen(copy->failure) == 5008);
        CHECK(same_text(copy->ranks[0].name, big) && same_text(copy->ranks[0].targets, big));
    }
    lab_job_details_free(copy);
    lab_job_details_free(d);
    free(big);
}

/* Lab's texts: lab_say and lab_text are whole past any buffer */
static void check_texts(void) {
    char *big = long_text(100000, 'y', 7), *said = NULL;
    lab_text t = {0};
    CHECK(big != NULL);
    if (!big) return;
    CHECK(lab_say(&said, "<%s>", big) == 0 && said && strlen(said) == 100002 && !strncmp(said + 1, big, 100000));
    lab_text_say(&t, "%s", big);
    lab_text_add(&t, "!", 1);
    CHECK(!t.is_broken && t.n == 100001 && !strncmp(lab_text_of(&t), big, 100000));
    lab_text_free(&t);
    free(said);
    free(big);
}

/* A path of 1,500 bytes and more, in folders of 200-byte names: Lab finds the files in it, by a pattern, by its folder
 * and by its name, and keeps it whole (round 5c: sources.c gave up past 1,100 bytes, and said nothing). */
static void check_paths(const char *dir) {
    lab_text deep = {0};
    lab_sources s = {0};
    char *file = NULL, *spec = NULL, *model = NULL, *found, *why = NULL, name[LAB_NAME_SIZE];
    int i;
    lab_text_say(&deep, "%s", dir);
    for (i = 0; i < 8; i++) {
        char piece[201];
        memset(piece, 'a' + i, 200);
        piece[200] = '\0';
        lab_text_say(&deep, "/%s", piece);
    }
    CHECK(!deep.is_broken && deep.n > 1500);
    if (deep.is_broken) return;
    CHECK(SDL_CreateDirectory(lab_text_of(&deep)));
    CHECK(lab_say(&file, "%s/day1.csv", lab_text_of(&deep)) == 0 && SDL_SaveFile(file, "x,y\n1,2\n", 8));
    CHECK(lab_say(&model, "%s/lab.nmz", lab_text_of(&deep)) == 0);
    CHECK(lab_say(&spec, "%s/day*.csv", lab_text_of(&deep)) == 0);
    CHECK(file && spec && model);
    if (!file || !spec || !model) return;
    CHECK(lab_sources_add(&s, spec, 0, &why) == 0 && s.count == 1 && same_text(s.all[0], file));
    CHECK(lab_sources_add(&s, lab_text_of(&deep), 0, &why) == 0 && s.count == 2 &&
          same_text(s.all[1], file));
    CHECK(lab_sources_name(&s, file, 0, &why) == 0 && s.count == 3 && same_text(s.all[2], file));
    if (why) fprintf(stderr, "  %s\n", why);
    free(why);
    lab_sources_free(&s);
    CHECK(SDL_SaveFile(model, "NMZ", 3));
    found = lab_platform_resolve("day1.csv", lab_text_of(&deep));
    CHECK(found && same_text(found, file));
    free(found);
    found = lab_trainer_find(lab_text_of(&deep), "lab"); /* (its .nmz left out) */
    CHECK(found && same_text(found, model));
    free(found);
    lab_chore_model_name(model, 0, name, sizeof name);
    CHECK(same_text(name, "lab"));
    free(spec);
    free(model);
    free(file);
    lab_text_free(&deep);
}

/* A job of 6 tags of 100 characters: all of them are in it, whole, and in its cell (round 5c: Lab kept 4 of 24). */
static void check_tags(void) {
    nmzp_buf b;
    nmzp_mw w;
    nmzp_val *item;
    lab_job j, other;
    lab_text want = {0};
    char err[200], *cell;
    int i;
    nmzp_buf_init(&b);
    nmzp_mw_init(&w, &b);
    nmzp_mw_map(&w);
    nmzp_mw_kstr(&w, "id", "j1");
    nmzp_mw_key(&w, "tags");
    nmzp_mw_arr(&w);
    for (i = 0; i < 6; i++) {
        char tag[101];
        memset(tag, 'a' + i, 100);
        tag[100] = '\0';
        nmzp_mw_str(&w, tag);
        lab_text_say(&want, "%s%s", i ? ", " : "", tag);
    }
    nmzp_mw_end_arr(&w);
    nmzp_mw_end_map(&w);
    item = nmzp_decode(b.data, b.len, err, sizeof err);
    CHECK(item != NULL);
    if (item) {
        lab_read_job(item, &j);
        lab_read_job(item, &other);
        CHECK(j.tags == other.tags && !memcmp(&j, &other, sizeof j)); /* (the same tags: the same text) */
        cell = calloc(1, want.n + 1);
        CHECK(cell != NULL);
        if (cell) lab_job_cell(&j, LAB_JOB_TAGS, cell, want.n + 1);
        CHECK(cell && same_text(cell, lab_text_of(&want)));
        free(cell);
    }
    nmzp_val_free(item);
    nmzp_buf_free(&b);
    lab_text_free(&want);
}

/* An input of 40 characters, a layer of 40 digits, and a value of 40: read, and written back, whole (round 5c: the
 * input kept 31 characters, a layer's number 23 and was cut, a value 31, and a word of the command 63). */
static void check_layers(void) {
    static const char number[] = "1234567890123456789012345678901234567890";
    static const char kernel[] = "8:conv:k=3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3x3";
    static const char size[] = "1x8x8x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1";
    lab_spec *s = calloc(1, sizeof *s);
    lab_command c = {0}, back = {0};
    char *why = NULL;
    size_t i;
    int has_number = 0, has_kernel = 0, has_size = 0;
    CHECK(s && lab_spec_init(s) == 0);
    if (!s) return;
    lab_command_add(&c, size, 0);
    lab_command_add(&c, kernel, 0);
    lab_command_add(&c, number, 0);
    lab_command_add(&c, "1", 0);
    if (lab_spec_read(s, &c, &why)) fprintf(stderr, "  the model's command: %s\n", why ? why : "");
    free(why);
    lab_spec_command(s, &back);
    for (i = 0; i < back.count; i++) {
        has_number |= !strcmp(back.args[i], number);
        has_kernel |= !strcmp(back.args[i], kernel);
        has_size |= !strcmp(back.args[i], size);
    }
    CHECK(strlen(kernel) > 64 && strlen(size) >= 40 && has_number && has_kernel && has_size);
    if (!has_number || !has_kernel || !has_size)
        for (i = 0; i < back.count; i++) fprintf(stderr, "  written: %s\n", back.args[i]);
    lab_command_free(&back);
    lab_command_free(&c);
    lab_spec_free(s);
    free(s);
}

/* A6: what Lab holds of the texts it reads goes when nothing has it any more. 5,000 jobs of tags of their own and as
 * many models' commands of values of their own, each read and let go: as many texts are held after them as before
 * (round 5c kept every one for as long as Lab ran). And 5,000 held at once are 5,000 more, until they are let go. */
static void check_held(void) {
    enum { MANY = 5000 };
    size_t before = lab_held_count();
    const char **all = calloc(MANY, sizeof *all);
    char text[64];
    int i;
    CHECK(all != NULL);
    if (!all) return;
    for (i = 0; i < MANY; i++) {
        nmzp_buf b;
        nmzp_mw w;
        nmzp_val *item;
        lab_job j;
        char err[200];
        nmzp_buf_init(&b);
        nmzp_mw_init(&w, &b);
        nmzp_mw_map(&w);
        snprintf(text, sizeof text, "j%d", i);
        nmzp_mw_kstr(&w, "id", text);
        nmzp_mw_key(&w, "tags");
        nmzp_mw_arr(&w);
        snprintf(text, sizeof text, "tag-%d", i);
        nmzp_mw_str(&w, text);
        nmzp_mw_end_arr(&w);
        nmzp_mw_end_map(&w);
        item = nmzp_decode(b.data, b.len, err, sizeof err);
        CHECK(item != NULL);
        if (item) {
            lab_read_job(item, &j);
            CHECK(lab_held_count() > before);
            lab_job_let_go(&j);
        }
        nmzp_val_free(item);
        nmzp_buf_free(&b);
    }
    CHECK(lab_held_count() == before);
    for (i = 0; i < MANY; i++) {
        lab_spec *s = calloc(1, sizeof *s);
        lab_command c = {0}, back = {0};
        char *why = NULL;
        CHECK(s && lab_spec_init(s) == 0);
        if (!s) break;
        snprintf(text, sizeof text, "%d", 1000 + i); /* (a layer's value of its own) */
        lab_command_add(&c, "4", 0);
        lab_command_add(&c, text, 0);
        lab_command_add(&c, "1", 0);
        if (lab_spec_read(s, &c, &why) && i == 0) fprintf(stderr, "  the model's command: %s\n", why ? why : "");
        free(why);
        lab_spec_command(s, &back);
        lab_command_free(&back);
        lab_command_free(&c);
        lab_spec_free(s);
        free(s);
    }
    CHECK(lab_held_count() == before);
    if (lab_held_count() != before) fprintf(stderr, "  %zu held, %zu before\n", lab_held_count(), before);
    for (i = 0; i < MANY; i++) {
        snprintf(text, sizeof text, "value %d", i);
        all[i] = lab_hold(text);
    }
    CHECK(lab_held_count() == before + MANY && all[MANY - 1] == lab_hold("value 4999")); /* (one text: one copy) */
    lab_let_go(all[MANY - 1]);
    for (i = 0; i < MANY; i++) lab_let_go(all[i]);
    CHECK(lab_held_count() == before);
    free(all);
}

/* Each number of a run one past the bound that Lab had of its own (round 5c), read: the program, the library or the
 * server says what is too many, when it is asked. */
static void check_asked(void) {
    static const struct {
        lab_way way;
        const char *key, *value;
        size_t at; /* of the number in lab_ask */
    } all[] = {
        {LAB_WAY_WRITE, "--count", "10001", offsetof(lab_ask, count)},  /* (it was 1 to 10000) */
        {LAB_WAY_DRAW, "--count", "1025", offsetof(lab_ask, count)},    /* (1 to 1024, of images) */
        {LAB_WAY_WRITE, "--top-k", "1000001", offsetof(lab_ask, top_k)}, /* (0 to 1000000) */
        {LAB_WAY_IMAGE, "--steps", "100001", offsetof(lab_ask, steps)},  /* (1 to 100000) */
        {LAB_WAY_FILE, "--batch", "1000001", offsetof(lab_ask, batch)},  /* (1 to 1000000) */
        {LAB_WAY_ATTENTION, "--layer", "100001", offsetof(lab_ask, layer)},
        {LAB_WAY_ATTENTION, "--head", "100001", offsetof(lab_ask, head)},  /* (1 to 100000) */
        {LAB_WAY_COMPARE, "--repeats", "1000001", offsetof(lab_ask, repeats)},
        {LAB_WAY_WRITE, "--count", "9223372036854775807", offsetof(lab_ask, count)},
    };
    static const struct {
        lab_way way;
        const char *key, *value;
        size_t at; /* of the number in lab_ask */
    } fractions[] = {
        {LAB_WAY_WRITE, "--temperature", "1e40", offsetof(lab_ask, temperature)},              /* (above 0 to 1e30) */
        {LAB_WAY_WRITE, "--repetition-penalty", "101", offsetof(lab_ask, repetition_penalty)}, /* (1 to 100) */
        {LAB_WAY_IMAGE, "--guidance", "101", offsetof(lab_ask, guidance)},                     /* (0 to 100) */
    };
    size_t i;
    for (i = 0; i < sizeof all / sizeof *all; i++) {
        lab_running r = {0};
        lab_ask a;
        lab_startable out;
        int64_t read;
        r.way = all[i].way;
        r.base.model = "m"; /* (a fixed word: lab_let_go leaves it) */
        lab_command_add(&r.base.command, all[i].key, LAB_PART_NONE);
        lab_command_add(&r.base.command, all[i].value, LAB_PART_NONE);
        lab_ask_read(&a, &r, &out); /* (it may want more: the data, a text; not this number) */
        memcpy(&read, (const char *)&a + all[i].at, sizeof read);
        CHECK(read == strtoll(all[i].value, NULL, 10));
        if (read != strtoll(all[i].value, NULL, 10))
            fprintf(stderr, "  %s %s: %s\n", all[i].key, all[i].value, out.error ? out.error : "");
        free(out.error);
        lab_ask_free(&a);
        lab_command_free(&r.base.command);
    }
    for (i = 0; i < sizeof fractions / sizeof *fractions; i++) {
        lab_running r = {0};
        lab_ask a;
        lab_startable out;
        double read;
        r.way = fractions[i].way;
        r.base.model = "m"; /* (a fixed word: lab_let_go leaves it) */
        lab_command_add(&r.base.command, fractions[i].key, LAB_PART_NONE);
        lab_command_add(&r.base.command, fractions[i].value, LAB_PART_NONE);
        lab_ask_read(&a, &r, &out);
        memcpy(&read, (const char *)&a + fractions[i].at, sizeof read);
        CHECK(read == strtod(fractions[i].value, NULL));
        if (read != strtod(fractions[i].value, NULL))
            fprintf(stderr, "  %s %s: %s\n", fractions[i].key, fractions[i].value, out.error ? out.error : "");
        free(out.error);
        lab_ask_free(&a);
        lab_command_free(&r.base.command);
    }
}

/* B1: 17 texts that end a text (round 5c: "At most 16 texts can end it"), and a comparison of 7 models and of 30,
 * past Z (round 5c: "At most 6 models are compared"): Lab says nothing of them; the program letters them. */
static void check_many(void) {
    int i, models;
    {
        lab_running r = {0};
        lab_ask a;
        lab_startable out;
        r.way = LAB_WAY_WRITE;
        r.base.model = "m"; /* (a fixed word: lab_let_go leaves it) */
        for (i = 0; i < 17; i++) {
            char stop[16];
            snprintf(stop, sizeof stop, "end %d", i);
            lab_command_add(&r.base.command, "--stop", LAB_PART_NONE);
            lab_command_add(&r.base.command, stop, LAB_PART_NONE);
        }
        lab_ask_read(&a, &r, &out);
        CHECK(!out.error || !strstr(out.error, "texts can end it"));
        if (out.error && strstr(out.error, "texts can end it")) fprintf(stderr, "  %s\n", out.error);
        free(out.error);
        lab_ask_free(&a);
        lab_command_free(&r.base.command);
    }
    for (models = 7; models <= 30; models += 23) {
        lab_running r = {0};
        lab_ask a;
        lab_startable out;
        r.way = LAB_WAY_COMPARE;
        r.base.model = "m"; /* (a fixed word: lab_let_go leaves it) */
        for (i = 1; i < models; i++) {
            char model[16];
            snprintf(model, sizeof model, "m%d", i);
            lab_command_add(&r.base.command, model, LAB_PART_NONE);
        }
        lab_ask_read(&a, &r, &out);
        CHECK(!out.error || !strstr(out.error, "models are compared"));
        if (out.error && strstr(out.error, "models are compared")) fprintf(stderr, "  %s\n", out.error);
        free(out.error);
        lab_ask_free(&a);
        lab_command_free(&r.base.command);
    }
}

/* A training on 70 validation files, in a folder that is DIR's: all of them read (round 5c: Lab took 64 at most, and
 * refused more itself). */
static void check_validations(const char *dir) {
    enum { FILES = 70 };
    lab_training t = {0};
    lab_order o;
    lab_startable out;
    char *file = NULL;
    int i, failed;
    t.use = LAB_USE_TRAIN;
    t.is_local = 1;
    t.knows_model = 1;
    t.traits.inputs = t.traits.outputs = 1;
    t.folder = lab_hold(dir);
    t.model = lab_hold("m");
    for (i = 0; i <= FILES; i++) {
        CHECK(lab_say(&file, "%s/v%d.csv", dir, i) == 0 && SDL_SaveFile(file, "x,y\n1,2\n", 8));
        if (i) lab_command_add(&t.command, "--val-file", LAB_PART_VALIDATION + i);
        lab_command_add(&t.command, file, i ? LAB_PART_VALIDATION + i : LAB_PART_DATA);
        free(file);
        file = NULL;
    }
    failed = lab_order_read(&o, &t, NULL, &out);
    CHECK(!failed && o.validation.count == FILES && out.validations == FILES);
    if (failed) fprintf(stderr, "  %s\n", out.error ? out.error : "(no words)");
    free(out.error);
    lab_order_free(&o);
    lab_training_free(&t);
}

/* --shuffle-files-from past the 1000000 that Lab took (round 5c): an epoch is an int, as the program reads it */
static void check_curriculum(const char *dir) {
    lab_training t = {0};
    lab_order o;
    lab_startable out;
    char *file = NULL;
    int failed;
    t.use = LAB_USE_TRAIN;
    t.is_local = 1;
    t.knows_model = 1;
    t.traits.inputs = t.traits.outputs = 1;
    t.folder = lab_hold(dir);
    t.model = lab_hold("m");
    CHECK(lab_say(&file, "%s/c.csv", dir) == 0 && SDL_SaveFile(file, "x,y\n1,2\n", 8));
    lab_command_add(&t.command, file, LAB_PART_DATA);
    lab_command_add(&t.command, "--shuffle-files-from", LAB_PART_OPTION);
    lab_command_add(&t.command, "1000001", LAB_PART_OPTION);
    failed = lab_order_read(&o, &t, NULL, &out);
    CHECK(!failed && o.shuffle_files_from == 1000001);
    if (failed) fprintf(stderr, "  %s\n", out.error ? out.error : "(no words)");
    free(out.error);
    lab_order_free(&o);
    lab_command_add(&t.command, "--shuffle-files-from", LAB_PART_OPTION + 1); /* (the last one counts) */
    lab_command_add(&t.command, "2147483648", LAB_PART_OPTION + 1);             /* (past an int: the program's words) */
    failed = lab_order_read(&o, &t, NULL, &out);
    CHECK(failed && out.error && strstr(out.error, "It needs an epoch, 1 or more"));
    free(out.error);
    lab_order_free(&o);
    lab_training_free(&t);
    free(file);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: limits_test DIR\n");
        return 2;
    }
    check_settings();
    check_devices();
    check_job();
    check_texts();
    check_paths(argv[1]);
    check_tags();
    check_layers();
    check_asked();
    check_many();
    check_held();
    check_validations(argv[1]);
    check_curriculum(argv[1]);
    return checks_done("limits");
}
