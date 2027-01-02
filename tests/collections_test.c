/* collections_test.c — (round 6d) collections, texts searched by meaning: the Collections tab of a project (on a server
 * with the capability collections), or of a text model's file here, shows what the neuromz program's `collections
 * list` lists; what is done there (create, add a text, add files with their progress, remove items, delete, search)
 * leaves the collection as the program's commands do, and a search shows the program's nearest items with their
 * scores. The Build tab of a model takes a collection of it as its context: the items it used are the program's
 * (`generate TEXT --context NAME --k N --prompt-only`). A reader sees and searches, and does nothing else; a server
 * without collections (the round-4a server) shows none of it. One scenario of those at the end, as connect_test.
 *
 * With LAB_TEST_SHOTS=FOLDER in its environment it writes pictures of the window there (NAME.bmp).
 *
 *   collections_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "runpage.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define ANN_TOKEN "ann-" TOKEN
#define QUERY "rain in the plain"
#define CHUNK "16"
#define OVERLAP "4"

static lab_project_view *project(void) { return &app->projects.one; }
static lab_model_view *model(void) { return &app->models.one; }
static int is_local(void) { return app->status && app->status->local; }
static lab_colls *colls(void) { return is_local() ? &model()->colls : &project()->colls; }
static lab_form *form(void) { return &app->form; }
static lab_build_view *build(void) { return &model()->build; }
static nodis_node *project_or_model_title(void);

/* ------------------------------------------------------------- pictures */

static void shot(const char *name) {
    const char *folder = SDL_GetEnvironmentVariable(SDL_GetEnvironment(), "LAB_TEST_SHOTS");
    SDL_Window **all;
    SDL_Surface *s;
    char path[1024];
    if (!folder || !*folder) return;
    all = SDL_GetWindows(NULL);
    s = all && all[0] ? SDL_RenderReadPixels(SDL_GetRenderer(all[0]), NULL) : NULL;
    SDL_free(all);
    snprintf(path, sizeof path, "%s/%s.bmp", folder, name);
    if (!s || !SDL_SaveBMP(s, path)) fprintf(stderr, "no picture %s: %s\n", path, SDL_GetError());
    else fprintf(stderr, "picture: %s\n", path);
    SDL_DestroySurface(s);
}

/* ------------------------------------------------------------- the models */

static char rain[1024], words_file[1024], notes_file[1024];

/* a text of some length, so a file's chunks take a while to embed */
static void write_rain(void) {
    static const char line[] = "The rain in Spain fell %d times, %d times in the plain. The cat sat on mat %d.\n";
    char *text = SDL_malloc(300 * (sizeof line + 16)), *to = text;
    int i;
    for (i = 0; i < 300; i++) to += sprintf(to, line, i * 7 % 200, i * i % 97, i);
    in_dir(rain, sizeof rain, "rain.txt");
    CHECK(write_private(rain, text) == 0);
    SDL_free(text);
}

/* a BPE text model with two Transformer blocks and a window of 128 tokens (two chunks and a question fit): its
 * embedding is the mean of its last layer's outputs */
#define WORDS_NEW "new", "text", "128", "16:embed", "16", "16", "300:out", "--vocab", rain, "--bpe", "300", \
                  "--seed", "3"

static void work_in_music(const char *login) {
    char state[1024];
    write_profile(gpu.port, login);
    in_dir(state, sizeof state, "client.state");
    CHECK(write_private(state, "gpu = music\n") == 0);
}

static int has_collections(void) { return server_has(&gpu, "collections"); }
static size_t colls_listed = 1; /* (the collections of music now: notes, and after the files the twin) */
static int is_slow_collect; /* (round 6d) the server makes a batch of each chunk ([collections] batch_tokens = 1) */

/* sam's model `words` in music */
static void with_words(void) {
    const char *const words[] = {WORDS_NEW, "--name", "words", NULL};
    gpu.others = "ann train " ANN_TOKEN "\n";
    if (server_knows("collections", "batch_tokens")) { /* (round 6d: not round 4a's) each chunk a batch of its own */
        gpu.more = "[collections]\nbatch_tokens = 1\n";
        is_slow_collect = 1;
    }
    with_server();
    write_rain();
    run_in_music(words);
    work_in_music("token = " TOKEN);
}
/* and its collection notes, of rain.txt */
static void with_notes(void) {
    const char *const create[] = {"-m", "words", "collections", "create", "notes", NULL};
    const char *const add[] = {"collections", "add", "notes", "--file", rain, "--chunk", CHUNK, "--overlap", OVERLAP,
                               NULL};
    with_words();
    if (!has_collections()) return; /* (the round-4a server) */
    run_in_music(create);
    run_in_music(add);
}
/* ann, who only reads in music */
static void with_reader_notes(void) {
    const char *const grant[] = {"name", "music", "user", "ann", "role", "reader", NULL};
    with_notes();
    as_admin(&gpu, "projects.grant", grant, NULL, 0);
    work_in_music("token = " ANN_TOKEN);
}
/* the same model as a file of this computer; its collections are files beside it */
static void with_local_words(void) {
    const char *args[] = {cli_program, "--profile", "local", "-o", words_file, WORDS_NEW, NULL};
    with_local();
    write_rain();
    in_dir(words_file, sizeof words_file, "words.nmz");
    in_dir(notes_file, sizeof notes_file, "notes.nmzc");
    cli_run(args);
}
static void with_local_notes(void) {
    const char *create[] = {cli_program, "--profile", "local", "-m", words_file, "collections", "create", notes_file,
                            NULL};
    const char *add[] = {cli_program, "--profile", "local", "collections", "add", notes_file, "--file", rain, "--chunk",
                         CHUNK, "--overlap", OVERLAP, NULL};
    with_local_words();
    cli_run(create);
    cli_run(add);
}

/* the program's own words, here (the collection is its file) or in music; --json */
static const char *ask_program(const char *const *words) {
    const char *args[24];
    size_t i = 0;
    args[i++] = cli_program, args[i++] = "--profile", args[i++] = is_local() ? "local" : "gpu";
    if (!is_local()) args[i++] = "--project", args[i++] = "music";
    args[i++] = "--json";
    while (*words && i < COUNT(args) - 1) {
        args[i++] = !strcmp(*words, "notes") && is_local() ? notes_file : !strcmp(*words, "words") && is_local() ? words_file
                                                                                                                  : *words;
        words++;
    }
    args[i] = NULL;
    return cli_run(args);
}
/* the number after "KEY": in the program's last JSON (the first one), -1: none */
static long long number_in(const char *json, const char *key) {
    char want[64];
    const char *at;
    snprintf(want, sizeof want, "\"%s\": ", key);
    at = strstr(json, want);
    return at ? atoll(at + strlen(want)) : -1;
}
static long long program_items(void) {
    const char *const show[] = {"collections", "show", "notes", NULL};
    return number_in(ask_program(show), "items");
}

/* ------------------------------------------------------------------ steps */

static int without; /* an older server: nothing of collections is there, and the steps after go by */

static nodis_node *colls_tab(void) { return is_local() ? model()->tab[LAB_MODEL_COLLECTIONS] : project()->colls_tab; }
static void to_tab_node(nodis_node *tabs, nodis_node *tab) {
    nodis_node *n = tab;
    int i = 0;
    while ((n = nodis_node_prev_sibling(n)) != NULL) i++;
    lab_check(nodis_node_set_int(tabs, "selected", i ? i - 1 : 1));
    lab_focus(tabs);
    press(i ? SDLK_RIGHT : SDLK_LEFT);
}

static void open_music(void) { lab_app_open_project(app, "music"); }
static int is_music(void) { return is_laid_out(project()->known) && is_laid_out(project()->items[0].table.view); }
static void go_to_models(void) { click(app->sidemenu.entries[LAB_PAGE_MODELS].button); }
static int is_models(void) { return is_laid_out(app->models.items.table.view) && app->models.items.table.count; }
static void open_words(void) {
    char folder[1024];
    in_dir(folder, sizeof folder, ".");
    if (is_local()) lab_app_open_file(app, folder, "words");
    else lab_models_page_open(&app->models, "words");
}
static int is_words(void) {
    return !strcmp(model()->name, "words") && is_laid_out(model()->known) &&
           (!app->status->model || !app->status->model->is_partial);
}

/* the tab: the last one, where the server has collections (here: a text model's file) */
static void at_place(void) {
    nodis_node *tab = colls_tab();
    without = !is_local() && !has_collections();
    if (without) { /* (the round-4a server: the tab is not there, and all else is as before) */
        CHECK(!nodis_node_parent(tab));
        CHECK(nodis_node_parent(project()->tab[LAB_ITEMS_JOBS]) != NULL);
        CHECK(!has(project()->about, "collections")); /* (nor their usage) */
        return;
    }
    CHECK(nodis_node_parent(tab) != NULL && !nodis_node_next_sibling(tab));
    to_tab_node(is_local() ? model()->tabs : project()->tabs, tab);
}
static int is_list(void) {
    return without || (colls()->is_known && !colls()->is_reading && is_laid_out(colls()->about));
}

/* --- the list, against the program's */

static int is_listed(const char *name, long long items) {
    size_t i;
    for (i = 0; i < colls()->count; i++)
        if (!strcmp(colls()->all[i].name, name)) return items < 0 || colls()->all[i].items == items;
    return 0;
}

static void open_create(void) {
    if (without) return;
    CHECK(colls()->count == 0 && says(project_or_model_title(), "title", "Collections (0)"));
    CHECK(is_laid_out(colls()->create));
    click(colls()->create);
}
static int is_form(void) { return without || (form()->dialog && nodis_node_rect(form()->send).w > 0); }
static void fill(size_t i, const char *text) {
    CHECK(is_wide_enough(form()->fields[i]));
    lab_str(form()->fields[i], "value", "");
    lab_focus(form()->fields[i]);
    type_text(text);
}
static int can_send(void) { return !(nodis_node_state(form()->send) & NODIS_STATE_DISABLED); }
static void type_number_name(void) {
    if (without) return;
    fill(0, "2048");
}
static int is_number_refused(void) {
    return without || (!can_send() && has(form()->note, "plain number"));
}
static void type_name(void) {
    if (without) return;
    fill(0, "notes");
    if (!is_local()) CHECK(says(form()->fields[1], "value", "words")); /* (the project's only model) */
}
static int may_send(void) { return without || (form()->dialog && can_send()); }
static void send_form(void) {
    if (!without) click(form()->send);
}
static int is_coll_done(void) { return without || (!form()->dialog && !colls()->is_reading && colls()->is_known); }
static int is_created(void) { return is_coll_done() && (without || is_listed("notes", 0)); }

static nodis_node *menu_button(const char *name) { return part_in(&colls()->table, name, LAB_TABLE_MENU); }
static int is_coll_menu(void) { return without || (nodis_node_state(colls()->menu) & NODIS_STATE_OPEN) != 0; }
static void pick_in_menu(const char *text) {
    nodis_node *n = nodis_node_first_child(colls()->menu);
    press(SDLK_HOME);
    for (; n && strcmp(texts(n) + 1, text); n = nodis_node_next_sibling(n)) press(SDLK_DOWN);
    CHECK(n != NULL);
    press(SDLK_RETURN);
}

static void at_created(void) {
    const char *const show[] = {"collections", "show", "notes", NULL};
    const char *said;
    if (without) return;
    said = ask_program(show);
    CHECK(number_in(said, "items") == 0 && number_in(said, "dim") == 16);
    CHECK(has(colls()->table.view, "|notes|") && has(colls()->table.view, "|words|"));
    CHECK(says(project_or_model_title(), "title", "Collections (1)"));
    activate(menu_button("notes"), SDLK_RETURN);
}
static void add_a_text(void) {
    if (without) return;
    CHECK(same_text(texts(colls()->menu), "|Search in it|Add a text…|Add files…|Remove items…|Delete…"));
    pick_in_menu("Add a text…");
}
static void type_text_item(void) {
    if (without) return;
    fill(0, "A text alone\\nof two lines.");
}
static int is_text_added(void) { return is_coll_done() && (without || is_listed("notes", 1)); }
static void at_text_added(void) {
    if (without) return;
    CHECK(program_items() == 1);
    activate(menu_button("notes"), SDLK_RETURN);
}
static void add_files(void) {
    if (without) return;
    pick_in_menu("Add files…");
}
static int saw_progress;
static char progress_seen[600];
static int saw_between; /* (round 6d) a server's job between its start and its end: "bytes 9000/24000  37%, 98 chunks
                           cut, 96 added" */
/* "bytes D/T" with 0 < D < T, and the chunks and items, more than none */
static int is_between(const char *text) {
    const char *at = strstr(text, "bytes ");
    long long done, total, chunks, added;
    const char *cut = strstr(text, " chunks cut, ");
    if (!at || !cut || sscanf(at, "bytes %lld/%lld", &done, &total) != 2) return 0;
    while (cut > text && isdigit((unsigned char)cut[-1])) cut--;
    if (sscanf(cut, "%lld chunks cut, %lld added", &chunks, &added) != 2) return 0;
    return done > 0 && done < total && chunks > 0 && added > 0;
}
static void choose_file(void) {
    if (without) return;
    CHECK(!can_send() && has(form()->dialog, "|No files yet"));
    lab_sourcelist_add(&form()->sources, rain);
    form()->sources.changed(form()->sources.user);
    fill(0, CHUNK);
}
static int is_chunk_typed(void) { return without || says(form()->fields[0], "value", CHUNK); }
static void type_overlap(void) {
    if (!without) fill(1, OVERLAP);
}
static int is_overlap_typed(void) { return without || (says(form()->fields[1], "value", OVERLAP) && may_send()); }
/* (the progress, as it goes: "Sending…", then the job's "chunks 120/500  24%", or here "embedding ...") */
static int are_files_added(void) {
    if (without) return 1;
    if (form()->dialog && form()->is_waiting) {
        static char last[sizeof progress_seen];
        const char *now = texts(form()->note);
        if (strcmp(now, last) && strlen(progress_seen) + strlen(now) + 2 < sizeof progress_seen) {
            snprintf(last, sizeof last, "%s", now);
            strcat(progress_seen, now), strcat(progress_seen, " ");
        }
        if (!is_local() && is_between(now)) { /* (the picture once it is drawn: the pass after the one that set it) */
            if (saw_between == 1 && !nodis_node_dirty(nodis_window_root(app->win))) shot("collections-progress");
            if (saw_between < 2) saw_between += saw_between == 0 || !nodis_node_dirty(nodis_window_root(app->win));
        }
        if ((strstr(now, "chunks ") && !strstr(now, "cuts")) || strstr(now, "embedding") || strstr(now, "%")) {
            if (saw_progress++ == 3 && is_local()) shot("collections-local-progress");
        }
        return 0;
    }
    return is_coll_done() && colls()->count == 1 && colls()->all[0].items > 1;
}
static void at_files_added(void) {
    if (without) return;
    fprintf(stderr, "progress seen %d times: %s\n", saw_progress, progress_seen);
    if (is_slow_collect) CHECK(saw_between); /* (round 6d) */
    { /* the same file with the same options, by the program into another collection: as many items */
        char twin[1024];
        const char *const create[] = {"-m", "words", "collections", "create", twin, NULL};
        const char *const add[] = {"collections", "add", twin, "--file", rain, "--chunk", CHUNK, "--overlap", OVERLAP,
                                   NULL};
        if (is_local()) in_dir(twin, sizeof twin, "twin.nmzc");
        else snprintf(twin, sizeof twin, "twin");
        ask_program(create);
        CHECK(number_in(ask_program(add), "added") == colls()->all[0].items - 1); /* (and the text alone) */
        colls_listed = 2;
    }
    CHECK(program_items() == colls()->all[0].items);
    CHECK(has(colls()->changer->outcome, "rain.txt: "));
    CHECK(colls()->all[0].sources == 1);
    /* the search, with the keyboard's Enter (what is typed goes where the focus is when it comes: one field is typed in) */
    lab_str(colls()->which, "value", "notes");
    lab_str(colls()->k, "value", "3");
    write_in(colls()->query, QUERY);
    press(SDLK_RETURN);
}
/* (round 6d) on a server the project's usage counts the collections as they are listed (notes and twin, the program's,
 * which came after a check: the usage is asked again), and its line says their part */
static long long listed_sizes(void) {
    long long sum = 0;
    size_t i;
    for (i = 0; i < colls()->count; i++) sum += colls()->all[i].size;
    return sum;
}
static int is_usage_counted(void) {
    const lab_details *d = app->status->details;
    char size[48], text[80];
    if (is_local()) return 1;
    if (!d || strcmp(d->name, "music") || !d->detail.has_collections || colls()->count != colls_listed) return 0;
    lab_format_bytes(listed_sizes(), size, sizeof size);
    snprintf(text, sizeof text, "· collections %s ·", size);
    return d->detail.collections == listed_sizes() && has(project()->about, text);
}
static int are_hits(void) {
    return without || (!colls()->is_searching && colls()->hit_count == 3 && are_rows_shown(&colls()->hits_table) &&
                       is_usage_counted());
}
static void check_hits(int exact) {
    const char *const search[] = {"search", "notes", QUERY, "--k", "3", exact ? "--exact" : NULL, NULL};
    const char *said = ask_program(search), *at = said;
    size_t i;
    for (i = 0; i < colls()->hit_count; i++) { /* the same items in the same order, with the same scores */
        char id[48], score[48], cell[64];
        const lab_hit *h = &colls()->hits[i];
        snprintf(id, sizeof id, "\"id\": %lld,", h->id);
        at = strstr(at, id);
        CHECK(at != NULL);
        if (!at) return;
        snprintf(score, sizeof score, "\"score\": ");
        CHECK(strstr(at, score) && fabs(strtod(strstr(at, score) + strlen(score), NULL) - h->score) < 1e-6);
        snprintf(cell, sizeof cell, "|%.4f|", h->score);
        CHECK(has(colls()->hits_table.view, cell));
    }
    CHECK(has(colls()->found, exact ? "an exact search" : "nearest items in notes"));
}
static void at_hits(void) {
    if (without) return;
    check_hits(0);
    CHECK(has(colls()->hits_table.view, "rain.txt:"));
    if (!is_local()) { /* (the whole usage is its parts) */
        const lab_details *d = app->status->details;
        CHECK(d->usage == d->detail.models + d->detail.datasets + d->detail.collections + d->detail.rest);
    }
    shot(is_local() ? "collections-local-search" : "collections-search");
    click(colls()->exact);
    click(colls()->go);
}
static int are_exact_hits(void) {
    return without || (are_hits() && has(colls()->found, "an exact search"));
}
static long long before;
static void at_exact_hits(void) {
    char id[32];
    if (without) return;
    check_hits(1);
    /* the best one out, by its id */
    before = colls()->all[0].items;
    snprintf(id, sizeof id, "%lld", colls()->hits[0].id);
    activate(menu_button("notes"), SDLK_RETURN);
    snprintf(progress_seen, sizeof progress_seen, "%s", id); /* (kept for the next step) */
}
static void remove_items(void) {
    if (without) return;
    pick_in_menu("Remove items…");
}
static void type_wrong_ids(void) {
    if (!without) fill(0, "7 x");
}
static int are_ids_refused(void) { return without || (!can_send() && has(form()->note, "whole numbers")); }
static void type_ids(void) {
    if (!without) fill(0, progress_seen);
}
static int is_removed(void) { return is_coll_done() && (without || is_listed("notes", before - 1)); }
static void at_removed(void) {
    if (without) return;
    CHECK(program_items() == before - 1);
    activate(menu_button("notes"), SDLK_RETURN);
}
static void ask_delete(void) {
    if (without) return;
    pick_in_menu("Delete…");
}
static int is_delete_asked(void) { return without || is_asked(); }
static void agree_delete(void) {
    if (without) return;
    CHECK(question_has("notes") && question_has(" items"));
    answer(1);
}
static int is_deleted(void) { return is_coll_done() && (without || !is_listed("notes", -1)); }
static void at_deleted(void) {
    const char *const list[] = {"collections", "list", NULL};
    char folder[1024];
    const char *const here[] = {"collections", "list", folder, NULL};
    if (!without) {
        in_dir(folder, sizeof folder, ".");
        CHECK(!strstr(ask_program(is_local() ? here : list), "\"notes\""));
        CHECK(has(colls()->changer->outcome, "notes is deleted"));
    }
    close_window();
}

/* --- a reader */

static void at_reader_list(void) {
    if (without) return;
    CHECK(is_listed("notes", -1) && !is_laid_out(colls()->create));
    activate(menu_button("notes"), SDLK_RETURN);
}
static void at_reader_menu(void) {
    if (without) return;
    CHECK(same_text(texts(colls()->menu), "|Search in it"));
    pick_in_menu("Search in it");
    lab_str(colls()->k, "value", "3");
    write_in(colls()->query, QUERY);
    press(SDLK_RETURN);
}
static void at_reader_hits(void) {
    if (!without) check_hits(0);
    close_window();
}

/* --- the Build tab's context */

static void to_build(void) {
    without = !is_local() && !has_collections();
    if (!nodis_node_parent(model()->tab[LAB_MODEL_BUILD])) { /* (a server before 2.3 has no Build tab: round 6b) */
        CHECK(without && !server_has(&gpu, "predict-ids"));
        return;
    }
    to_tab_node(model()->tabs, model()->tab[LAB_MODEL_BUILD]);
}
static int is_build(void) {
    if (!nodis_node_parent(model()->tab[LAB_MODEL_BUILD])) return without;
    return is_laid_out(build()->prime) && (without || build()->is_listed);
}
static void at_build(void) {
    if (without) { /* (the round-4a server: no context to choose, and the tab is as before) */
        CHECK(!nodis_node_parent(build()->context_row));
        return;
    }
    CHECK(is_laid_out(build()->context_row) && says(build()->context, "value", "none"));
    CHECK(build()->coll_count == 1 && !strcmp(build()->colls[0].name, "notes"));
    choose_in(build()->context, "notes");
}
static int is_chosen(void) { return without || says(build()->context, "value", "notes"); }
static void start_with_context(void) {
    if (without) return;
    lab_str(build()->context_k, "value", "2");
    lab_str(build()->count, "value", "3");
    lab_str(build()->prime, "value", "rain");
    click(build()->start);
}
static int is_built(void) {
    return without ||
           (build()->is_building && !build()->is_waiting && build()->next_count > 0 && are_rows_shown(&build()->nexts));
}
static void at_built(void) {
    const char *const words[] = {"-m", "words", "generate", "rain", "--context", "notes", "--k", "2", "--prompt-only",
                                 NULL};
    const char *said = without ? "" : ask_program(words), *items = strstr(said, "\"items\": ["), *at;
    const lab_build_view *x = build();
    int n = 0;
    if (without) {
        close_window();
        return;
    }
    CHECK(items != NULL);
    for (at = items; at && (at = strstr(at, "{\"id\": ")) != NULL; at++) { /* each item the program used is shown */
        char want[48];
        snprintf(want, sizeof want, "item %lld ·", atoll(at + 7));
        CHECK(has(x->used, want));
        if (strstr(at, "\"dropped\"") && strstr(at, "\"dropped\"") < strstr(at, "{\"id\": ")) break;
        n++;
    }
    CHECK(n >= 1 && has(x->used, "nearest item") && has(x->used, "notes"));
    /* the text so far is what the model read: the items before the question */
    CHECK(x->text.n > strlen("rain") && strstr(lab_text_of(&x->text), "rain") != NULL);
    CHECK(strncmp(lab_text_of(&x->text), "rain", 4) != 0);
    shot(is_local() ? "build-context-local" : "build-context");
    close_window();
}

/* --- the Run page: --context NAME --k N, and the items it used in the run's notes */

static void open_run_page(void) {
    without = !is_local() && !has_collections();
    activate(model()->actions[LAB_MODEL_RUN], SDLK_RETURN);
}
static int is_run_page(void) { return app->pages.current == LAB_PAGE_RUN && is_checked(); }
DEEDS(run_deeds, {GIVEN, "", "rain"}, {TYPE, "Length", "5"}, {TYPE, "Seed", "3"},
      {TYPE, "Sees so much at once, or a collection", "notes"}, {TYPE, "Items of the collection", "2"});
DEEDS(run_local_deeds, {GIVEN, "", "rain"}, {TYPE, "Length", "5"}, {TYPE, "Seed", "3"},
      {TYPE, "Sees so much at once, or a collection", "%/notes.nmzc"}, {TYPE, "Items of the collection", "2"});
static void do_run_deeds(void) {
    if (!without) start_deeds(is_local() ? run_local_deeds : run_deeds);
}
static int may_run_now(void) { return without || (is_done() && may_run()); }
static void run_it(void) {
    if (!without) press_run();
}
static int is_run_over(void) { return without || is_over(); }
static void at_run(void) {
    const char *const words[] = {"-m", "words", "generate", "rain", "--context", "notes", "--k", "2", "--length", "5",
                                 "--seed", "3", NULL};
    const char *said, *at;
    int n = 0;
    if (without) {
        close_window();
        return;
    }
    said = ask_program(words);
    CHECK(has(last()->card.panel, "Context: 2 items of collection "));
    for (at = strstr(said, "\"items\": ["); at && (at = strstr(at, "{\"id\": ")) != NULL; at++) {
        char want[48];
        if (strstr(at, "\"dropped\"") && strstr(at, "\"dropped\"") < at) break;
        snprintf(want, sizeof want, "item %lld · ", atoll(at + 7));
        CHECK(has(last()->card.panel, want));
        n++;
    }
    CHECK(n == 2);
    shot(is_local() ? "run-context-local" : "run-context");
    close_window();
}

/* (a helper above) the tab's title node */
static nodis_node *project_or_model_title(void) { return colls_tab(); }

/* (the same on a server and here, after the tab is open) */
#define IN_THE_TAB                                                                                                   \
    {is_list, open_create}, {is_form, type_number_name}, {is_number_refused, type_name}, {may_send, send_form},      \
        {is_created, at_created}, {is_coll_menu, add_a_text}, {is_form, type_text_item}, {may_send, send_form},      \
        {is_text_added, at_text_added}, {is_coll_menu, add_files}, {is_form, choose_file}, {is_chunk_typed, type_overlap}, \
        {is_overlap_typed, send_form},                                                                                \
        {are_files_added, at_files_added}, {are_hits, at_hits}, {are_exact_hits, at_exact_hits},                     \
        {is_coll_menu, remove_items}, {is_form, type_wrong_ids}, {are_ids_refused, type_ids}, {may_send, send_form}, \
        {is_removed, at_removed}, {is_coll_menu, ask_delete}, {is_delete_asked, agree_delete},                       \
        {is_deleted, at_deleted}

static const scenario scenarios[] = {
    {"collections", with_words, LONG_MS, LONG_MS, {{connected, open_music}, {is_music, at_place}, IN_THE_TAB}},
    {"collections-local", with_local_words, LONG_MS, LONG_MS, {{connected, open_words}, {is_words, at_place}, IN_THE_TAB}},
    {"collections-reader", with_reader_notes, LONG_MS, LONG_MS,
     {{connected, open_music}, {is_music, at_place}, {is_list, at_reader_list}, {is_coll_menu, at_reader_menu},
      {are_hits, at_reader_hits}}},
    {"collections-context", with_notes, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_models, open_words}, {is_words, to_build}, {is_build, at_build},
      {is_chosen, start_with_context}, {is_built, at_built}}},
    {"collections-run", with_notes, LONG_MS, LONG_MS,
     {{connected, go_to_models}, {is_models, open_words}, {is_words, open_run_page}, {is_run_page, do_run_deeds},
      {may_run_now, run_it}, {is_run_over, at_run}}},
    {"collections-run-local", with_local_notes, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, open_run_page}, {is_run_page, do_run_deeds}, {may_run_now, run_it},
      {is_run_over, at_run}}},
    {"collections-context-local", with_local_notes, LONG_MS, LONG_MS,
     {{connected, open_words}, {is_words, to_build}, {is_build, at_build},
      {is_chosen, start_with_context}, {is_built, at_built}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
