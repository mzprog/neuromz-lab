/* server_test.c — the Server page: what it shows is what the neuromz program says with `show server --full`, `show
 * device --full`, `user list`, `token list`, `show storage --detail` and `settings show`, and what is done there leaves
 * the server as the program's commands do. One scenario of those at the end, as connect_test.
 *
 *   server_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "backend/jsonread.h"
#include "backend/text.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define ANN_TOKEN "ann-" TOKEN
#define NEW_PASSWORD "another \"one\" ثمانية"
/* a password past the 511 bytes that Lab's form took (round 5c), and the program's prompt: 641 bytes */
#define PASSWORD_64 "a password of sixty-four bytes, which Lab's form once refused..."
#define LONG_PASSWORD_HEAD PASSWORD_64 PASSWORD_64 PASSWORD_64 PASSWORD_64 PASSWORD_64 PASSWORD_64 PASSWORD_64 \
    PASSWORD_64 PASSWORD_64 PASSWORD_64
#define LONG_PASSWORD LONG_PASSWORD_HEAD "!"

static lab_server_page *page(void) { return &app->server; }
static lab_table *people(void) { return &app->server.people.table; }
static lab_table *tokens(void) { return &app->server.tokens.table; }
static lab_table *kept(void) { return &app->server.kept.table; }
static const lab_site *site(void) { return app->status->site; }

/* ----------------------------------------------------------- the server */

static const char boss_login[] = "user = boss\npassword_command = echo " PASSWORD;

/* boss is an admin, sam trains, ann only reads; sam has a model, a dataset and a job */
static void with_people(void) {
    static const char *const make[] = {"new", "2", "3", "1", "--seed", "1", "--name", "xor", NULL};
    char path[1024];
    const char *const train[] = {"-m", "xor", "train", path, "--inputs", "0-1", "--targets", "2", "--epochs", "2",
                                 "--device", "cpu", NULL};
    gpu.others = "ann read " ANN_TOKEN "\n";
    with_server();
    write_table("songs.csv", 40, 0);
    in_dir(path, sizeof path, "songs.csv");
    run_in_music(make);
    run_in_music(train);
}
static void with_boss(void) {
    with_people();
    write_profile(gpu.port, boss_login);
}
static void with_ann(void) {
    with_people();
    write_profile(gpu.port, "token = " ANN_TOKEN);
}
static void with_saved(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword = " PASSWORD);
}

/* ------------------------------------------------------------- the program */

static json *said;
/* What a command says in JSON; it goes with the next call. */
static const json *asked(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--json", "--full", a, b, c, d, NULL};
    const char *text = strchr(cli_run(args), '{');
    json_free(said);
    said = json_read(text ? text : "");
    CHECK(said != NULL);
    return json_at(json_get(said, "steps"), 0);
}
static long long number_of(const json *j, const char *key) { return strtoll(json_text(json_get(j, key)), NULL, 10); }
static int is_true(const json *j, const char *key) { return json_get(j, key) && json_get(j, key)->kind == 't'; }

/* whether the program can sign in with this (and with this password, when the login names the variable for it) */
static int signs_in(const char *login, const char *password) {
    const char *const args[] = {cli_program, "--profile", "gpu", "show", "server", NULL};
    char before[2048];
    char *file = SDL_LoadFile(conf, NULL);
    int code = 0;
    snprintf(before, sizeof before, "%s", file ? file : "");
    SDL_free(file);
    set_variable("LAB_TEST_PASSWORD", password);
    write_profile(gpu.port, login);
    SDL_free(run_program(args, NULL, &code));
    CHECK(write_private(conf, before) == 0);
    return code == 0;
}
static int signs_in_with(const char *user, const char *password) {
    char login[300];
    snprintf(login, sizeof login, "user = %s\npassword_env = LAB_TEST_PASSWORD", user);
    return signs_in(login, password);
}

/* ------------------------------------------------------------------ steps */

static void go_to_page(void) { click(app->topbar.avatar); }
static int is_avatar_menu(void) { return (nodis_node_state(app->topbar.menu) & NODIS_STATE_OPEN) != 0; }
static void choose_server(void) { /* the one before the last */
    press(SDLK_END);
    press(SDLK_UP);
    press(SDLK_RETURN);
}
static int is_page(void) { return app->pages.current == LAB_PAGE_SERVER && is_laid_out(page()->cards); }
static int is_form(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_done(void) { return !app->form.dialog && outcome_of(&page()->changer, ""); }
static void forget_outcome(void) { lab_str(page()->changer.outcome, "text", ""); }
static void show_tab(lab_server_tab k) {
    lab_check(nodis_node_set_int(page()->tabs, "selected", k ? k - 1 : 1));
    lab_focus(page()->tabs);
    press(k ? SDLK_RIGHT : SDLK_LEFT);
}
static int are_people(void) { return is_laid_out(people()->view) && are_rows_shown(people()); }
static int are_tokens(void) { return is_laid_out(tokens()->view) && are_rows_shown(tokens()); }
static int is_storage(void) { return is_laid_out(page()->kinds) && are_rows_shown(kept()); }
static int are_limits(void) { return is_laid_out(page()->limits_lines); }

/* as `show server --full`, and what `show device --full` says besides */
static void check_overview(void) {
    const lab_site *x = site();
    size_t i;
    const char *text;
    char library[300];
    text = cli("show", "server", "--full", NULL);
    value_in(page()->cards, "Library", library, sizeof library);
    CHECK(strlen(library) > 20 && strstr(library, " (build ") && library[strlen(library) - 1] == ')');
    library[strcspn(library, " ")] = '\0';
    CHECK(strstr(text, library) != NULL);
    for (i = 0; i < x->fact_count; i++) {
        const lab_site_fact *f = &x->facts[i];
        if (!strcmp(f->card, "The server's limits")) CHECK(strstr(text, f->name) && strstr(text, f->value));
    }
    CHECK(i > 10);
    text = cli("show", "device", "--full", NULL);
    for (i = 0; i < x->fact_count; i++)
        if (!strcmp(x->facts[i].card, "Devices") && !strcmp(x->facts[i].name, "cpu"))
            CHECK(strstr(text, x->facts[i].value) != NULL);
    CHECK(has(page()->cards, "|This program|NeuroMZ Lab|") && has(page()->cards, "|Signed in with|"));
}

/* the users as `user list` has them, with the tokens as `user show` */
static void check_people(void) {
    const json *all = asked("user", "list", NULL, NULL);
    const json *list = json_get(all, "users");
    size_t i, k;
    CHECK(list && list->count == site()->user_count && row_count(people()) == list->count);
    for (i = 0; list && i < list->count && i < site()->user_count; i++) {
        const lab_user *u = &site()->users[i];
        const json *x = json_at(list, i), *in = json_get(x, "projects");
        char want[200 + LAB_NAME_SIZE];
        CHECK(same_text(u->name, json_text(json_get(x, "name"))) && u->is_admin == is_true(x, "admin"));
        CHECK(u->has_password == is_true(x, "password") && u->created == number_of(x, "created"));
        CHECK(same_text(u->project, json_text(json_get(x, "default_project"))));
        for (k = 0; in && k < in->count; k++) {
            snprintf(want, sizeof want, "%s (%s)", json_text(json_get(json_at(in, k), "name")),
                     json_text(json_get(json_at(in, k), "role")));
            CHECK(strstr(u->projects, want) != NULL);
        }
        snprintf(want, sizeof want, "|%s|", u->name);
        CHECK(has(row_in(people(), u->name), want));
        CHECK(has(row_in(people(), u->name), u->has_password ? "|password" : "|tokens only"));
        snprintf(want, sizeof want, "API tokens: %lld\n", u->tokens);
        CHECK(strstr(cli("user", "show", u->name, NULL), want) != NULL);
    }
}

static void check_tokens(int is_admin) {
    const json *all = asked("token", "list", is_admin ? "--all" : NULL, NULL);
    const json *list = json_get(all, "tokens");
    size_t i, k;
    CHECK(list && list->count == site()->token_count && row_count(tokens()) == list->count);
    for (i = 0; list && i < site()->token_count; i++) {
        const lab_token *t = &site()->tokens[i];
        for (k = 0; k < list->count; k++) {
            const json *x = json_at(list, k);
            if (!strcmp(json_text(json_get(x, "user")), t->user) && !strcmp(json_text(json_get(x, "name")), t->name)) {
                CHECK(same_text(t->scope, json_text(json_get(x, "scope"))));
                CHECK(same_text(t->key, json_text(json_get(x, "key_id"))));
                CHECK(t->expires == number_of(x, "expires") && t->created == number_of(x, "created"));
                break;
            }
        }
        CHECK(k < list->count && has(row_in(tokens(), t->id), t->scope));
        CHECK(t->expires || has(row_in(tokens(), t->id), "|never"));
    }
}

/* the figures of `show storage --detail`, or for another user the same of `user quota`, and its lines from the largest
 * on */
static void check_storage(const char *user) {
    const json *all = asked(user ? "user" : "show", user ? "quota" : "storage", user, NULL);
    const json *items = json_get(all, "items");
    const lab_storage *s = &site()->storage;
    size_t i, k;
    CHECK(s->is_known && s->used == number_of(all, "used") && s->quota_mb == number_of(all, "quota_mb"));
    CHECK(s->models == number_of(all, "models") && s->datasets == number_of(all, "datasets"));
    CHECK(s->jobs == number_of(all, "jobs") && s->uploads == number_of(all, "uploads"));
    CHECK(s->imports == number_of(all, "imports") && s->client_models == number_of(all, "client_models"));
    CHECK(same_text(site()->user, json_text(json_get(all, "user"))));
    CHECK(items && items->count == site()->kept_count && row_count(kept()) == items->count);
    for (i = 0; items && i < site()->kept_count; i++) {
        const lab_kept *x = &site()->kept[i];
        for (k = 0; k < items->count; k++) {
            const json *y = json_at(items, k);
            if (!strcmp(json_text(json_get(y, "name")), x->name) && !strcmp(json_text(json_get(y, "kind")), x->kind) &&
                number_of(y, "size") == x->size)
                break;
        }
        CHECK(k < items->count && (!i || x[-1].size >= x->size));
    }
}

/* `settings show` of a user, and --system */
static void check_settings(const char *user) {
    const json *all = asked("settings", "show", user ? "--user" : "--system", user);
    const json *list = json_get(all, "settings");
    const lab_setting *own = user ? site()->settings : site()->system;
    size_t i, count = user ? site()->setting_count : site()->system_count;
    CHECK(list && list->count == count && count > 3);
    for (i = 0; list && i < count; i++) {
        const json *x = json_get(list, own[i].name);
        char value[80];
        const char *label = lab_format_setting(own[i].name, own[i].value, value, sizeof value);
        CHECK(same_text(own[i].value, json_text(json_get(x, "value"))));
        CHECK(same_text(own[i].source, json_text(json_get(x, "source"))));
        CHECK(has(user ? page()->limits_lines : page()->system_lines, label));
        CHECK(has(user ? page()->limits_lines : page()->system_lines, value));
    }
}

/* --------------------------------------------------------- steps: an admin */

/* a hero as the other pages have (round 4c, item 9): the address, what one is there, and its buttons */
static void check_hero(const char *mark) {
    const lab_status *s = app->status;
    char want[400];
    CHECK(says(page()->hero.title, "text", s->host) && same_text(texts(page()->hero.marks), mark));
    snprintf(want, sizeof want, "Profile %s · %s %s · up ", s->profile, s->server, s->version);
    CHECK(has(page()->hero.facts, want));
    snprintf(want, sizeof want, " · signed in as %s with %s", s->user, s->signed_in);
    CHECK(has(page()->hero.facts, want) && s->server[0] && s->version[0]);
}
static void at_overview(void) {
    CHECK(says(page()->title, "text", "Server") && in_window(page()->release) && in_window(page()->own_password));
    CHECK(nodis_node_parent(page()->release) == page()->hero.buttons);
    check_hero("|admin");
    check_page_top();
    check_overview();
    show_tab(LAB_SERVER_USERS);
}
static void at_people(void) {
    CHECK(says(page()->tab[LAB_SERVER_USERS], "title", "Users (3)"));
    check_people();
    CHECK(!part_in(people(), "boss", LAB_TABLE_CHECKBOX)); /* (the last admin) */
    activate(page()->new_user, SDLK_RETURN);
}
static void type_new_user(void) {
    lab_str(app->form.fields[0], "value", "zoe");
    lab_focus(app->form.fields[1]);
    type_text("short");
}
static int is_short(void) { return strstr(texts(app->form.dialog), "needs at least 8 characters") != NULL; }
static void type_long(void) {
    type_text("er than that");
}
static int is_long(void) { return says(app->form.fields[1], "value", "shorter than that"); }
static void type_other(void) {
    lab_focus(app->form.fields[2]);
    type_text("shorter than this");
}
static int is_other(void) { return strstr(texts(app->form.dialog), "are not the same") != NULL; }
static void type_same(void) {
    press_with(SDLK_A, SDL_KMOD_CTRL);
    type_text("shorter than that");
    press(SDLK_RETURN);
}
static void at_created(void) {
    CHECK(has(page()->changer.outcome, "|zoe is created"));
    check_people();
    CHECK(signs_in_with("zoe", "shorter than that") && !signs_in_with("zoe", "shorter than this"));
    forget_outcome();
    open_menu(&page()->people, "zoe");
}
static void set_theirs(void) {
    CHECK(same_text(menu_texts(), "|Set password…|Delete…"));
    pick("Set password…");
}
static void type_theirs(void) {
    CHECK(app->form.count == 2 && strlen(PASSWORD_64) == 64); /* (theirs is not saved in one's own profile) */
    lab_str(app->form.fields[0], "value", LONG_PASSWORD);
    lab_str(app->form.fields[1], "value", LONG_PASSWORD_HEAD);
    lab_focus(app->form.fields[1]);
    press(SDLK_END);
    type_text("!");
    press(SDLK_RETURN);
}
static void at_theirs(void) { /* (whole, through the layer's prompt for it) */
    CHECK(has(page()->changer.outcome, "|The password of zoe is changed"));
    CHECK(signs_in_with("zoe", LONG_PASSWORD) && !signs_in_with("zoe", "shorter than that"));
    CHECK(!signs_in_with("zoe", LONG_PASSWORD_HEAD)); /* (not cut) */
    forget_outcome();
    show_tab(LAB_SERVER_TOKENS);
}
static void at_tokens(void) {
    check_tokens(1);
    activate(page()->new_token, SDLK_RETURN);
}
static void make_token(void) {
    CHECK(app->form.count == 4);
    lab_str(app->form.fields[0], "value", "night");
    lab_str(app->form.fields[1], "value", "read");
    lab_str(app->form.fields[2], "value", "48");
    lab_focus(app->form.fields[3]);
    type_text("sam");
    press(SDLK_RETURN);
}
static int is_secret(void) { return page()->forms.secret && nodis_node_rect(page()->forms.secret).w > 0; }
static void copy_secret(void) {
    CHECK(has(page()->forms.secret, "|The token night") && !app->status->secret[0]);
    SDL_SetClipboardText("");
    press(SDLK_RETURN);
}
static char secret[128];
static int is_secret_copied(void) {
    char *text = SDL_GetClipboardText();
    snprintf(secret, sizeof secret, "%s", text ? text : "");
    SDL_free(text);
    return secret[0] != '\0';
}
static void at_secret(void) {
    char login[200];
    /* what came of Copy is said beside it; the button keeps its text (round 4c, item 13) */
    CHECK(has(page()->forms.secret, "|The token is copied|Close|Copy") && !has(page()->forms.secret, "Copied"));
    CHECK(strlen(secret) == 52 && !strncmp(secret, "nmz_", 4));
    snprintf(login, sizeof login, "token = %s", secret);
    CHECK(signs_in(login, NULL));
    press(SDLK_ESCAPE);
}
static int is_secret_gone(void) { return !page()->forms.secret && is_done() && are_tokens(); }
static void at_token_made(void) {
    CHECK(!page()->forms.token[0] && has(page()->changer.outcome, "|The token night is created"));
    check_tokens(1);
    CHECK(has(row_in(tokens(), "sam/night"), "|read|"));
    forget_outcome();
    open_menu(&page()->tokens, "sam/night");
}
static void delete_token(void) {
    CHECK(same_text(menu_texts(), "|Delete…"));
    pick("Delete…");
}
static void agree_token(void) {
    CHECK(question_has("|Delete the token sam/night?|"));
    answer(1);
}
static void at_token_gone(void) {
    char login[200];
    CHECK(has(page()->changer.outcome, "|sam/night is deleted") && !lab_table_row(tokens(), "sam/night"));
    check_tokens(1);
    snprintf(login, sizeof login, "token = %s", secret);
    CHECK(!signs_in(login, NULL));
    forget_outcome();
    show_tab(LAB_SERVER_USERS);
}
static void open_sam(void) { activate(part_in(people(), "sam", 0), SDLK_RETURN); }
static int is_sams(void) { return is_storage() && !strcmp(site()->user, "sam"); }
static void at_sams(void) {
    CHECK(says(page()->users.dropdown, "value", "sam") && site()->kept_count == 3);
    check_storage("sam");
    show_tab(LAB_SERVER_LIMITS);
}
static void at_sams_limits(void) {
    CHECK(has(page()->limits_title, "|The limits of sam") && in_window(page()->limits.button));
    check_settings("sam");
    check_settings(NULL);
    activate(page()->limits.button, SDLK_RETURN);
}
/* in a dialog, as Lab's other changes (round 4c, item 6) */
static void choose_quota(void) {
    CHECK(has(app->form.dialog, "|Change a limit of sam|"));
    choose_in(app->form.fields[0], "Project storage");
}
static int is_quota(void) { return is_form() && says(app->form.fields[0], "value", "Project storage"); }
static void set_quota(void) {
    write_in(app->form.fields[1], "300");
    press(SDLK_RETURN);
}
static void at_quota(void) {
    CHECK(has(page()->changer.outcome, "|The limit is changed"));
    check_settings("sam");
    CHECK(strstr(cli("user", "quota", "sam", NULL), " of 300 MiB") && has(page()->limits_lines, "this user"));
    forget_outcome();
    activate(page()->limits.button, SDLK_RETURN);
}
static void inherit_quota(void) {
    char label[200];
    lab_str(app->form.fields[0], "value", lab_format_setting("quota_mb", "", label, sizeof label));
    lab_form_check(&app->form);
    activate(app->form.fields[2], SDLK_SPACE); /* "Inherit it" */
}
static int is_inherit(void) { return is_form() && lab_form_is_checked(&app->form, 2); }
static void send_inherit(void) { activate(app->form.send, SDLK_RETURN); }
static void at_inherited(void) {
    CHECK(has(page()->changer.outcome, "|The limit is changed") && !has(page()->limits_lines, "this user"));
    check_settings("sam");
    forget_outcome();
    activate(page()->release, SDLK_RETURN);
}
/* This server has no GPU: its own words, as the program shows them. */
static void at_released(void) {
    const char *const args[] = {cli_program, "--profile", "gpu", "release", NULL};
    const char *text = "";
    int code = 0;
    char *told = run_program(args, NULL, &code);
    nodis_node_get_string(page()->changer.outcome, "text", &text);
    CHECK(code && told && strlen(text) > 10 && strstr(told, text));
    SDL_free(told);
    forget_outcome();
    show_tab(LAB_SERVER_USERS);
}
static void delete_two(void) {
    static const char *const names[] = {"zoe", "sam", NULL};
    select_these(people(), names);
}
static void press_delete(void) { activate(bulk_button(&page()->people, LAB_CHANGE_DELETE_USER), SDLK_RETURN); }
static void agree_delete(void) {
    CHECK(question_has("|Delete 2 users?|"));
    answer(1);
}
static void at_deleted(void) {
    CHECK(has(page()->changer.outcome, "|2 users are deleted") && same_text(rows_in(people()), " ann boss"));
    check_people();
    CHECK(!signs_in("token = " TOKEN, NULL));
    show_tab(LAB_SERVER_STORAGE);
}
static int is_own(void) { return is_storage() && !strcmp(site()->user, "boss"); }
static void at_own(void) { /* (sam, who was chosen there, is no more) */
    CHECK(says(page()->users.dropdown, "value", "You") && !page()->wanted[0]);
    check_storage(NULL);
    close_window();
}

/* ------------------------------------------------- steps: one who only reads */

static void at_reader(void) {
    CHECK(!in_window(page()->release) && !in_window(page()->own_password));
    check_hero("");
    check_overview();
    show_tab(LAB_SERVER_USERS);
}
static void at_reader_people(void) {
    CHECK(same_text(rows_in(people()), " ann") && !in_window(page()->new_user));
    CHECK(!part_in(people(), "ann", LAB_TABLE_MENU));
    CHECK(strstr(cli("user", "show", NULL, NULL), "ann") != NULL);
    show_tab(LAB_SERVER_STORAGE);
}
static void at_reader_storage(void) {
    CHECK(!in_window(page()->users.dropdown));
    check_storage(NULL);
    show_tab(LAB_SERVER_LIMITS);
}
static void at_reader_limits(void) {
    CHECK(!in_window(page()->limits.button));
    check_settings("ann");
    check_settings(NULL);
    show_tab(LAB_SERVER_TOKENS);
}
static void at_reader_tokens(void) {
    check_tokens(0);
    activate(page()->new_token, SDLK_RETURN);
}
static void make_reader_token(void) {
    CHECK(app->form.count == 3 && says(app->form.fields[1], "value", "read"));
    CHECK(nodis_node_child_count(app->form.fields[1]) == 1);
    if (server_has(&gpu, "no-fixed-limits")) /* (past the 876,000 hours that Lab took, round 5c) */
        lab_str(app->form.fields[2], "value", "900000");
    lab_focus(app->form.fields[0]);
    type_text("mine");
    press(SDLK_RETURN);
}
static void close_secret(void) { press(SDLK_ESCAPE); }
static void at_reader_token(void) {
    check_tokens(0);
    CHECK(has(row_in(tokens(), "ann/mine"), "|read|") && part_in(tokens(), "ann/mine", LAB_TABLE_MENU));
    close_window();
}

/* ------------------------------------------------ steps: one's own password */

static void open_own(void) { activate(page()->own_password, SDLK_RETURN); }
static void type_own(void) {
    CHECK(app->form.count == 3);
    lab_str(app->form.fields[0], "value", NEW_PASSWORD);
    lab_focus(app->form.fields[1]);
    type_text(NEW_PASSWORD);
    press(SDLK_RETURN);
}
static void at_own_changed(void) {
    CHECK(has(page()->changer.outcome, "|Your password is changed. Lab knows it until it closes"));
    CHECK(signs_in_with("boss", NEW_PASSWORD) && !signs_in_with("boss", PASSWORD));
    stop_server(&gpu);
    lab_backend_refresh(app->backend);
}
static void start_again(void) {
    start_server(&gpu);
    lab_backend_refresh(app->backend);
}
/* It signs in with the new one, though the profile has the old one. */
static void at_again(void) {
    CHECK(!app->status->ask_password);
    app->pages.current == LAB_PAGE_SERVER ? open_own() : go_to_page();
}
static void save_own(void) {
    lab_check(nodis_node_set_bool(app->form.fields[2], "checked", 1));
    lab_str(app->form.fields[0], "value", PASSWORD "!");
    lab_focus(app->form.fields[1]);
    type_text(PASSWORD "!");
    press(SDLK_RETURN);
}
static void at_saved(void) {
    char *file = SDL_LoadFile(conf, NULL);
    CHECK(has(page()->changer.outcome, "|Your password is changed, and saved"));
    CHECK(file && strstr(file, "password = " PASSWORD "!") && signs_in_with("boss", PASSWORD "!"));
    SDL_free(file);
    close_window();
}

/* ---------------------------------------------------- steps: this computer */

static void at_here(void) {
    char want[300];
    const char *text;
    CHECK(says(page()->title, "text", "This computer") && says(app->topbar.server, "text", "This computer"));
    CHECK(!in_window(page()->release) && !in_window(page()->own_password) && nodis_node_child_count(page()->tabs) == 1);
    snprintf(want, sizeof want, "Profile %s · local", lab_or_none(app->status->profile));
    CHECK(says(page()->hero.title, "text", "This computer") && says(page()->hero.facts, "text", want));
    text = cli("version", "--full", NULL, NULL);
    value_in(page()->cards, "Library", want, sizeof want);
    CHECK(strlen(want) > 10 && strstr(want, " (build ") != NULL);
    want[strcspn(want, " ")] = '\0';
    CHECK(strstr(text, want) != NULL);
    text = cli("show", "device", "--full", NULL);
    value_in(page()->cards, "CPU kernels", want, sizeof want);
    CHECK(strlen(want) > 10 && strstr(text, want) != NULL);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"users", with_boss, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_avatar_menu, choose_server}, {is_page, at_overview}, {are_people, at_people},
      {is_form, type_new_user}, {is_short, type_long}, {is_long, type_other}, {is_other, type_same},
      {is_done, at_created}, {is_menu, set_theirs}, {is_form, type_theirs}, {is_done, at_theirs},
      {are_tokens, at_tokens}, {is_form, make_token}, {is_secret, copy_secret}, {is_secret_copied, at_secret},
      {is_secret_gone, at_token_made},
      {is_menu, delete_token}, {is_asked, agree_token}, {is_done, at_token_gone}, {are_people, delete_two},
      {are_selected, press_delete}, {is_asked, agree_delete}, {is_done, at_deleted}, {is_own, at_own}}},
    {"limits", with_boss, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_avatar_menu, choose_server}, {is_page, at_overview}, {are_people, open_sam},
      {is_sams, at_sams}, {are_limits, at_sams_limits}, {is_form, choose_quota}, {is_quota, set_quota},
      {is_done, at_quota}, {is_form, inherit_quota}, {is_inherit, send_inherit},
      {is_done, at_inherited}, {is_done, at_released}, {are_people, close_window}}},
    {"reader", with_ann, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_avatar_menu, choose_server}, {is_page, at_reader}, {are_people, at_reader_people},
      {is_storage, at_reader_storage}, {are_limits, at_reader_limits}, {are_tokens, at_reader_tokens},
      {is_form, make_reader_token}, {is_secret, close_secret}, {is_secret_gone, at_reader_token}}},
    {"password", with_saved, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_avatar_menu, choose_server}, {is_page, open_own}, {is_form, type_own},
      {is_done, at_own_changed}, {not_connected, start_again}, {connected, at_again}, {is_form, save_own},
      {is_done, at_saved}}},
    {"local", with_local, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_avatar_menu, choose_server}, {is_page, at_here}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    json_free(said);
    return code;
}
