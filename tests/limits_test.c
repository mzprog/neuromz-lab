/* limits_test.c — what Lab reads and keeps has no fixed number of parts and no fixed length: each case is past what Lab
 * held before (16 settings, 4 devices, a fixed number of facts, texts of a few hundred bytes), and all of it is
 * there, whole, also in the copy that the window gets. No server and no window: the readers get what a server could
 * send.
 *
 *   limits_test */
#include "backend/server.h"
#include "backend/text.h"
#include "testing.h"

#include <nmzp.h>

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

int main(void) {
    check_settings();
    check_devices();
    check_job();
    check_texts();
    return checks_done("limits");
}
