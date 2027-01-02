/* projects_test.c — the Projects page: what it shows is what the neuromz program shows for the same server and user,
 * and what is done there is what the program's commands do. One scenario of those at the end, as connect_test.
 *
 *   projects_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define MANY 80
#define PAGES 1001 /* projects more than the server lists at once (1 000), with default and music */
#define MEMBERS 12

static lab_projects *page(void) { return &app->projects; }
static lab_project_view *one(void) { return &app->projects.one; }

/* ----------------------------------------------------------- the server */

static void add_dataset(const char *file, int rows) {
    char path[1024];
    write_table(file, rows, 0);
    in_dir(path, sizeof path, file);
    cli_in_music("datasets", "upload", path, NULL);
}

/* two datasets, a model and the job that trained it, and another user */
static void with_music(void) {
    const char *const create[] = {cli_program, "--profile", "gpu", "--project", "music", "new", "2", "3", "1",
                                  "--name", "xor", NULL};
    char songs[1024];
    const char *const train[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", "xor", "train", songs,
                                 "--inputs", "0-1", "--targets", "2", "--epochs", "2", "--device", "cpu", NULL};
    const char *const bob[] = {"name", "bob", NULL};
    with_server();
    as_admin(&gpu, "users.create", bob, NULL, 0);
    in_dir(songs, sizeof songs, "songs.csv");
    add_dataset("songs.csv", 40);
    add_dataset("more-songs.csv", 4000);
    cli_run(create);
    cli_run(train);
}

/* the same with a saved version of the model */
static void with_version(void) {
    char songs[1024];
    const char *const train[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", "xor", "train", songs,
                                 "--inputs", "0-1", "--targets", "2", "--epochs", "1", "--device", "cpu", "--label",
                                 "first", NULL};
    with_music();
    in_dir(songs, sizeof songs, "songs.csv");
    cli_run(train);
}

/* so many that they do not fit in the window */
static void with_many(void) {
    char name[32];
    const char *const project[] = {"name", name, "owner", "sam", NULL};
    int i;
    with_server();
    for (i = 2; i < MANY; i++) {
        snprintf(name, sizeof name, "project-%02d", i);
        as_admin(&gpu, "projects.create", project, NULL, 0);
    }
}

/* more than one page of the server's list */
static void with_pages(void) {
    const char *const owner[] = {"owner", "sam", NULL};
    with_server();
    as_admin_count(&gpu, "projects.create", "name", "page-%04d", PAGES, owner);
}

#define ANN_TOKEN "ann-" TOKEN
#define READ_TOKEN "read-" TOKEN

/* ann reads in `music`, and one login of hers may do more elsewhere; rita's may only read */
static void with_ann(void) {
    static const char *const users[] = {"ann", "rita"};
    char text[1024];
    size_t i;
    gpu.others = "ann train " ANN_TOKEN "\nrita read " READ_TOKEN "\n";
    with_server();
    for (i = 0; i < COUNT(users); i++) {
        const char *const grant[] = {"name", "music", "user", users[i], "role", i ? "owner" : "reader", NULL};
        as_admin(&gpu, "projects.grant", grant, NULL, 0);
    }
    snprintf(text, sizeof text,
             "default = ann\n[ann]\nhost = " HOST "\nport = %d\ntoken = " ANN_TOKEN "\n"
             "[rita]\nhost = " HOST "\nport = %d\ntoken = " READ_TOKEN "\n", gpu.port, gpu.port);
    CHECK(write_private(conf, text) == 0);
}

/* the user is the server's admin */
static void with_admin(void) {
    with_server();
    set_variable("LAB_TEST_PASSWORD", PASSWORD);
    write_profile(gpu.port, "user = boss\npassword_env = LAB_TEST_PASSWORD");
}

/* client.state, to free with SDL_free; NULL: there is none */
static char *remembered(void) {
    char path[1024];
    in_dir(path, sizeof path, "client.state");
    return SDL_LoadFile(path, NULL);
}

/* The program's `project use NAME` leaves client.state as Lab did. */
static void check_remembered(const char *name, const char *want) {
    char *lab = remembered(), *program;
    CHECK(same_text(lab ? lab : "", want));
    cli("project", "use", name, NULL);
    program = remembered();
    CHECK(same_text(lab ? lab : "", program ? program : ""));
    SDL_free(lab);
    SDL_free(program);
}

/* ------------------------------------------------------------------ steps */

static void go_to_page(void) { click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button); }
static int is_list(void) { return is_laid_out(page()->new_project); }
static lab_table *list(void) { return &page()->items.table; }
static int exists(const char *name);
static int is_listed(const char *name) { return lab_table_find(list(), name) < list()->count; }
/* what opens it: its name in the table */
static nodis_node *row(const char *name) {
    nodis_node *n = part_in(list(), name, 0);
    CHECK(n != NULL);
    return n;
}
/* all about this one shows */
static int is_open(const char *name) {
    return !strcmp(one()->name, name) && is_laid_out(one()->known);
}
static int is_music(void) { return is_open("music"); }
static void open_music(void) { activate(row("music"), SDLK_RETURN); }
static void go_back(void) { click(one()->back); }

static void agree(void) { answer(1); }

static int has_outcome(void) { return outcome_is(""); }

/* ------------------------------------------------------- steps: the list */

/* each project with its owner, the user's role, its size, and which is current, as `project list` says */
static void check_list(void) {
    const lab_status *s = app->status;
    char want[300 + 3 * LAB_NAME_SIZE], size[48];
    size_t i;
    cli("project", "list", NULL, NULL);
    CHECK(row_count(list()) == s->project_count && total_has(list(), "|"));
    for (i = 0; i < s->project_count; i++) {
        const lab_project *p = &s->projects[i];
        lab_format_bytes(p->usage, size, sizeof size);
        snprintf(want, sizeof want, "|%s%s%s|%s|%s|%s", p->name, strcmp(p->name, s->role_project) ? "" : " · current",
                 p->is_default ? " · your default" : "", p->owner, p->role, size);
        CHECK(has(row_in(list(), p->name), want));
        snprintf(want, sizeof want, "%s%-20s owner %-14s %-10s", p->is_default ? "*" : " ", p->name, p->owner, size);
        CHECK(cli_says(want));
    }
}
static void at_list(void) {
    CHECK(!in_window(page()->use_default) && !in_window(page()->missing) && says(page()->changer.outcome, "text", ""));
    CHECK(is_sorted_by(list(), 0, 0) && in_window(list()->search)); /* (a table as the others) */
    check_list();
    click(page()->new_project);
}
static int is_dialog(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static void type_new(void) {
    CHECK(app->form.count == 1); /* (sam is no admin: the project is sam's) */
    type_text("a-project-with-a-name-that-is-as-long-as-a-name-of-one-can-be-1x");
    press(SDLK_RETURN);
}
static int is_created(void) { return !app->form.dialog && app->status->project_count == 3; }
static void at_created(void) {
    check_list();
    close_window();
}

/* ------------------------------------------------ steps: a table of many */

/* pages of 50, a search, a sort, and the keyboard, as in Lab's other tables (round 4c, item 4) */
static void start_paging(void) {
    CHECK(app->status->project_count == MANY && total_has(list(), "|80 projects") && page_is(list(), "Page 1 of 2"));
    CHECK(row_count(list()) == 50);
    search_in(list(), "project-7");
}
static int is_searched(void) { return row_count(list()) == 10; }
static void at_searched(void) {
    CHECK(total_has(list(), "|10 of 80 projects") && !in_window(list()->pager));
    sort_by(list(), 0);
}
static int is_down(void) { return is_sorted_by(list(), 0, 1); }
static void at_down(void) {
    CHECK(!strncmp(rows_in(list()), " project-79 project-78 ", 23));
    activate(row("project-79"), SDLK_RETURN);
}
static int is_last_open(void) { return is_open("project-79"); }
static void at_opened(void) {
    CHECK(has_focus(one()->back));
    press(SDLK_SPACE); /* "All projects" */
}
/* a status in between leaves the focus where it is, also when a project is added before it */
static void add_before(void) {
    const char *const project[] = {"name", "another", "owner", "sam", NULL};
    as_admin(&gpu, "projects.create", project, NULL, 0);
    lab_backend_refresh(app->backend);
}
/* as it was left, with the focus on the one that was open */
static void at_list_again(void) {
    CHECK(is_sorted_by(list(), 0, 1) && says(list()->search, "value", "project-7") && is_current(list(), "project-79"));
    CHECK(!strcmp(one()->name, "") && !in_window(one()->view));
    add_before();
}
/* all of them, from every page */
static int are_pages(void) { return is_list() && app->status->project_count > 0; }
static void at_pages(void) {
    char count[32], total[64];
    lab_format_count(PAGES + 2, count, sizeof count);
    snprintf(total, sizeof total, "|%s projects", count);
    CHECK(app->status->project_count == PAGES + 2 && total_has(list(), total) && page_is(list(), "Page 1 of 21"));
    if (app->status->project_count != PAGES + 2) fprintf(stderr, "  %zu projects\n", app->status->project_count);
    search_in(list(), "page-1001");
}
static int is_last_found(void) { return row_count(list()) == 1; }
static void at_last_found(void) { close_window(); }

static int is_added(void) { return app->status->project_count == MANY + 1 && total_has(list(), "|10 of 81 projects"); }
static void at_added(void) {
    CHECK(is_current(list(), "project-79"));
    press(SDLK_RETURN); /* (opens it, as a click does) */
}
static void at_opened_again(void) { close_window(); }

/* ------------------------------------------ steps: several at once, from the list */

static void make_two(void) {
    cli("project", "create", "one-a", NULL);
    cli("project", "create", "one-b", NULL);
    lab_backend_refresh(app->backend);
    go_to_page();
}
static int are_two(void) { /* (its row may come a pass after the list: a portion each) */
    return is_list() && is_listed("one-a") && is_listed("one-b") && lab_table_row(list(), "one-b");
}
/* its menu: "Delete…" is red, as its button is */
static void open_menu_a(void) { open_menu(&page()->items, "one-a"); }
static void at_menu_a(void) {
    nodis_node *item = nodis_node_last_child(page()->items.menu);
    nodis_color red = {0, 0, 0, 0};
    CHECK(same_text(menu_texts(), "|Use|Delete…"));
    nodis_node_get_color(nodis_node_first_child(item), "color", &red);
    CHECK(!memcmp(&red, &nodis_window_theme(app->win)->danger_text, sizeof red));
    press(SDLK_ESCAPE);
    {
        static const char *const both[] = {"one-a", "one-b", NULL};
        select_these(list(), both);
    }
}
static void delete_both(void) {
    CHECK(same_text(bulk_texts(&page()->items), "|Delete…"));
    CHECK(says(bulk_button(&page()->items, LAB_CHANGE_DELETE), "variant", "danger"));
    activate(bulk_button(&page()->items, LAB_CHANGE_DELETE), SDLK_RETURN);
}
static void agree_both(void) {
    CHECK(question_has("|Delete 2 projects?|One that holds models or datasets stays"));
    answer(1);
}
static int is_answered(void) { return !page()->changer.agreed; }
static void at_answered(void) { /* it shows that it goes on, at once */
    if (!page()->changer.waiting && outcome_of(&page()->changer, "2 projects are deleted")) {
        /* (a 2.3 server deletes them before the step comes, a pass or two later: it said so meanwhile) */
        CHECK(has(page()->items.busy, "|Working on 2 projects…"));
        return;
    }
    CHECK(page()->changer.waiting && has(app->statusbar.work, "|Working on 2 projects…"));
    CHECK(in_window(page()->items.busy));
}
static int are_both_gone(void) { return outcome_of(&page()->changer, "2 projects are deleted"); }
static void at_both_gone(void) {
    CHECK(!is_listed("one-a") && !is_listed("one-b") && !exists("one-a") && !exists("one-b"));
    CHECK(!in_window(app->statusbar.work) && !in_window(page()->items.busy));
    close_window();
}

/* --------------------------------------------------- steps: all about one */

static void check_settings(void) {
    const lab_details *d = app->status->details;
    char want[300];
    size_t i;
    cli_in_music("settings", "show", NULL, NULL);
    CHECK(d->setting_count == 9);
    for (i = 0; i < d->setting_count; i++) {
        const lab_setting *x = &d->settings[i];
        char value[80], shown[200];
        const char *label = lab_format_setting(x->name, x->value, value, sizeof value);
        snprintf(want, sizeof want, "  %-24s %s", x->name, x->value);
        CHECK(cli_says(want) && cli_says(x->source));
        value_in(one()->limits_lines, label, shown, sizeof shown);
        CHECK(!strncmp(shown, value, strlen(value)));
    }
    CHECK(has(one()->limits_lines, "|Epochs of a job|77 · the server|"));
    CHECK(has(one()->limits_lines, "|Project storage|50 MiB · this project|"));
    CHECK(has(one()->limits_lines, "|Datasets are deleted|never · the server|"));
}

static void limit_music(void) {
    const char *const quota[] = {"project", "music", "key", "quota_mb", NULL};
    as_admin(&gpu, "settings.set", quota, "value", 50);
    open_music();
}

/* what the hero says of it is what the program says */
static void at_music(void) {
    const lab_details *d = app->status->details;
    char when[32], size[48], want[300];
    CHECK(says(one()->hero.title, "text", "music") && !texts(one()->hero.marks)[0] && in_window(one()->use));
    CHECK(in_window(one()->remove) && !in_window(one()->use_default)); /* (the user's default is the current one) */
    cli("project", "show", "music", NULL);
    lab_format_bytes(d->usage, size, sizeof size);
    lab_format_time(d->created, when, sizeof when);
    snprintf(want, sizeof want, "|%s stored · owner sam · your role owner · created %s", size, when);
    CHECK(strlen(when) == 16 && same_text(texts(one()->hero.facts), want));
    snprintf(want, sizeof want, "  music                owner sam            %s ", size);
    CHECK(cli_says(want) && cli_says(" sam (owner)"));
    CHECK(has(one()->members_box, "|Members (1)|Give a role…|sam|owner") && !in_window(one()->show_all));
    /* the limits are at the end, and closed */
    CHECK(!nodis_node_next_sibling(one()->limits_section) && !is_laid_out(one()->limits_lines));
    lab_focus(one()->limits_section);
    press(SDLK_RETURN);
}
static int are_limits_open(void) { return is_laid_out(one()->limits_lines); }
static void at_limits_open(void) {
    check_settings();
    press(SDLK_RETURN);
}
static int are_limits_closed(void) { return !(nodis_node_state(one()->limits_section) & NODIS_STATE_OPEN); }

/* --------------------------------------------- steps: the current project */

static int home_says(const char *text) { return strstr(texts(app->home.cards[LAB_CARD_PROJECTS].panel), text) != NULL; }

static void use_it(void) {
    CHECK(home_says("|default|current|") && !home_says("|music|current|"));
    click(one()->use);
}
static void at_used(void) {
    CHECK(has(one()->changer.outcome, "|music is the current project now") && has(one()->hero.marks, "|current"));
    CHECK(!in_window(one()->use) && home_says("|music|current|") && !home_says("|default|current|"));
    check_remembered("music", "gpu = music\n");
    CHECK(strstr(cli("project", "show", NULL, NULL), "  music  ")); /* (the program works in it, too) */
    CHECK(says(app->topbar.role, "text", "owner · gpu"));
    /* it stays when the connection is made anew */
    stop_server(&gpu);
    lab_backend_refresh(app->backend);
}
static int is_message(void) { return not_connected() && is_laid_out(page()->message.retry); }
static void at_message(void) {
    char want[100];
    snprintf(want, sizeof want, "|Can't reach " HOST "|cannot connect to " HOST ":%d: ", gpu.port); /* (A3: its port) */
    CHECK(has(page()->message.view, want));
    CHECK(!in_window(one()->view) && !in_window(page()->list_view));
    start_server(&gpu);
    click(page()->message.retry);
}
static int is_back(void) { return connected() && is_music(); }
static void at_back(void) {
    CHECK(!strcmp(app->status->role_project, "music") && has(one()->hero.marks, "|current"));
    go_back();
}
static int offers_default(void) { return is_list() && is_laid_out(page()->use_default); }
static void use_default(void) {
    CHECK(has(row_in(list(), "music"), "|music · current|"));
    click(page()->use_default);
}
static int has_notice(void) { return outcome_of(&page()->changer, ""); }
static void at_default(void) {
    CHECK(has(page()->changer.outcome, "|Your default project is the current one now"));
    CHECK(!in_window(page()->use_default) && has(row_in(list(), "default"), "|default · current"));
    check_remembered("-", "");
    /* one that is gone meanwhile is refused, and nothing is remembered */
    open_music();
}
static void delete_first(void) {
    const char *const project[] = {"name", "music", NULL};
    as_admin(&gpu, "projects.delete", project, NULL, 0);
    click(one()->use);
}
static void at_gone(void) {
    char *state = remembered();
    CHECK(same_text(state ? state : "", ""));
    SDL_free(state);
    CHECK(has(one()->changer.outcome, "|no project named 'music' (or not yours)") && !in_window(one()->known));
    CHECK(!strcmp(app->status->role_project, "default"));
    close_window();
}

/* ---------------------------------------------------------- steps: delete */

static int exists(const char *name) {
    char want[100];
    snprintf(want, sizeof want, "%-20s owner ", name);
    return strstr(cli("project", "list", NULL, NULL), want) != NULL;
}

static void make_empty(void) {
    cli("project", "create", "an-empty-one", NULL);
    lab_backend_refresh(app->backend);
}
static int has_empty(void) { return app->status->project_count == 3; }
static void open_empty(void) { activate(row("an-empty-one"), SDLK_RETURN); }
static int is_empty_open(void) { return is_open("an-empty-one"); }
static void click_delete(void) { click(one()->remove); }
static void refuse(void) {
    CHECK(question_has("|Delete the project an-empty-one?|It is empty. This cannot be undone.|Cancel|Delete"));
    answer(0);
}
static int is_not_asked(void) { return !one()->changer.agreed; }
static void at_kept(void) {
    /* something is in it since: then the server does not delete it, and says why; the page shows what is there */
    char path[1024];
    const char *const upload[] = {cli_program, "--profile", "gpu", "--project", "an-empty-one", "datasets", "upload",
                                  path, NULL};
    CHECK(exists("an-empty-one") && !one()->changer.waiting);
    in_dir(path, sizeof path, "songs.csv");
    cli_run(upload);
    click_delete();
}
static void at_refused(void) {
    /* (as the server says it: round 6d's server names collections too) */
    CHECK(same_text(texts(one()->changer.outcome),
                    server_has(&gpu, "collections")
                        ? "|project 'an-empty-one' holds models, datasets or collections (\"force\": true deletes "
                          "them too)"
                        : "|project 'an-empty-one' holds models or datasets (\"force\": true deletes them too)"));
    CHECK(says(one()->tab[LAB_ITEMS_DATASETS], "title", "Datasets (1)") && exists("an-empty-one"));
    click_delete();
}
/* the user goes on meanwhile: Home has a dialog open when the project is gone */
static void agree_all(void) {
    CHECK(question_has("|Delete the project an-empty-one?|All that is in it is deleted too: 1 dataset, "));
    CHECK(question_has("This cannot be undone.|Cancel|Delete"));
    answer(1);
}
static int goes_on(void) { /* (at once: the server is quick) */
    if (one()->changer.waiting && !one()->changer.agreed && app->pages.current == LAB_PAGE_PROJECTS) {
        lab_app_show(app, LAB_PAGE_HOME);
        lab_new_project_open(app);
    }
    return app->pages.current == LAB_PAGE_HOME;
}
static void look(void) {}
static int is_deleted_meanwhile(void) { return !one()->name[0] && is_dialog(); }
static void go_and_see(void) {
    CHECK(has_focus(app->form.fields[0]) && app->pages.current == LAB_PAGE_HOME);
    press(SDLK_ESCAPE);
    lab_app_show(app, LAB_PAGE_PROJECTS);
}
static int is_deleted(void) { return is_list() && has_notice(); }
static void at_deleted(void) {
    CHECK(has(page()->changer.outcome, "|an-empty-one is deleted") && app->status->project_count == 2);
    CHECK(!exists("an-empty-one"));
    check_list();
    open_music();
}
static void click_use(void) { click(one()->use); }

/* the current project, with a model and datasets in it */
static void at_current(void) {
    CHECK(has(one()->changer.outcome, "|music is the current project now"));
    click_delete();
}
static void agree_music(void) {
    CHECK(question_has("|Delete the project music?|All that is in it is deleted too: 1 model (2 with versions), "
                       "2 datasets, 2 jobs, "));
    CHECK(says(one()->tab[LAB_ITEMS_MODELS], "title", "Models (1)"));
    answer(1);
}
static void at_none(void) {
    /* the program goes on working in a project that is not there, until another is used; so does Lab, and says it */
    char *state = remembered();
    CHECK(same_text(state ? state : "", "gpu = music\n"));
    SDL_free(state);
    CHECK(!exists("music") && has(page()->changer.outcome, "|music is deleted"));
    CHECK(in_window(page()->missing) && has(page()->missing, "|The current project, music, does not exist"));
    CHECK(in_window(page()->use_default) && !strstr(texts(list()->table), "current"));
    click(page()->use_default);
}
static int is_default(void) { return !strcmp(app->status->role_project, "default") && !in_window(page()->missing); }
static void open_default(void) { activate(row("default"), SDLK_RETURN); }
static int is_default_open(void) { return is_open("default"); }
static void at_default_project(void) { /* (no user can delete it: so it is not offered) */
    CHECK(has(one()->hero.marks, "|current|your default") && !in_window(one()->remove) && exists("default"));
    close_window();
}

/* --------------------------------------------------------- steps: members */

static void click_give(void) { click(one()->give); }
/* in a dialog, as Lab's other changes (round 4c, item 6): without a name it cannot be sent */
static void type_nobody(void) {
    CHECK(has(app->form.dialog, "|Give a role in music|") && app->form.count == 2 && !app->form.is_right);
    CHECK(says(app->form.fields[1], "value", "reader") && has_focus(app->form.fields[0]));
    type_text("nobody");
    press(SDLK_RETURN);
}
static int is_unknown(void) {
    return app->form.dialog && !app->form.is_waiting && strstr(texts(app->form.note), "no user named") != NULL;
}
static void type_bob(void) {
    CHECK(!strstr(cli("project", "show", "music", NULL), "bob"));
    choose_in(app->form.fields[1], "trainer");
}
/* Round 5d: a message of the server of about 5 KB is shown whole, byte for byte, as the program has it: this round's
 * server echoes a user's name of 5,000 bytes whole (Lab's forms had fixed buffers of 1,000 to 1,400 bytes for a
 * message). A server without the capability no-fixed-limits (round 4a's) says something else (its own message is cut
 * at 699 bytes there, or the command layer says what it lacks): then Lab shows those words, as the program says them. */
static char long_user[5001], long_refusal[5100];
static void type_long(void) {
    memset(long_user, 'a', sizeof long_user - 1); /* (a to z: a name, for Lab's check too) */
    long_user[sizeof long_user - 1] = '\0';
    snprintf(long_refusal, sizeof long_refusal, "no user named '%s'", long_user);
    write_in(app->form.fields[0], long_user);
    press(SDLK_RETURN);
}
static const char *note_text(void) {
    const char *text = "";
    return nodis_node_get_string(app->form.note, "text", &text) == NODIS_OK && text ? text : "";
}
static int is_long_unknown(void) {
    return app->form.dialog && !app->form.is_waiting && *note_text() && strcmp(note_text(), "no user named 'nobody'");
}
static void at_long_unknown(void) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", "grant", long_user, "reader", NULL};
    const char *shown = note_text();
    char *said;
    int code = 0;
    said = run_program(args, NULL, &code); /* (the program says the same words, whole) */
    CHECK(code != 0 && said && strstr(said, shown));
    if (server_has(&gpu, "no-fixed-limits")) /* (NeuroMZ 2.3 on: the server writes it whole) */
        CHECK(strlen(long_refusal) > 5000 && !strcmp(shown, long_refusal) && said && strstr(said, long_refusal));
    if (server_has(&gpu, "no-fixed-limits") && strcmp(shown, long_refusal))
        fprintf(stderr, "  Lab shows %zu bytes, and %zu were asked for\n", strlen(shown), strlen(long_refusal));
    SDL_free(said);
    type_bob();
}
static int is_trainer(void) { return says(app->form.fields[1], "value", "trainer"); }
static void type_bob_now(void) {
    write_in(app->form.fields[0], "bob");
    press(SDLK_RETURN);
}
static int are_changed(void) { return !app->form.dialog && outcome_is("The members are changed"); }
static void at_granted(void) {
    CHECK(has(one()->members_box, "|Members (2)|Give a role…|sam|owner|bob|trainer|Remove"));
    cli("project", "show", "music", NULL);
    CHECK(cli_says("sam (owner), bob (trainer)"));
    /* the program takes it back and gives another role: the page follows */
    cli_in_music("revoke", "bob", NULL, NULL);
    cli_in_music("grant", "bob", "reader", NULL);
    lab_backend_refresh(app->backend);
}
static int is_reader(void) { return strstr(texts(one()->members), "|bob|reader|Remove") != NULL; }
static void click_remove(void) {
    nodis_node *bob = nodis_node_last_child(one()->members);
    click(nodis_node_last_child(bob));
}
static void agree_revoke(void) {
    CHECK(question_has("|Remove bob from music?|bob has no role in the project then. Their jobs and models stay."));
    answer(1);
}
static void at_revoked(void) {
    CHECK(has(one()->members_box, "|Members (1)|Give a role…|sam|owner"));
    CHECK(!strstr(cli("project", "show", "music", NULL), "bob"));
    close_window();
}
/* so many that the box shows only the first ones */
static void with_members(void) {
    char name[32];
    const char *const user[] = {"name", name, NULL};
    const char *const grant[] = {"name", "music", "user", name, "role", "reader", NULL};
    int i;
    with_server();
    for (i = 1; i < MEMBERS; i++) {
        snprintf(name, sizeof name, "user-%02d", i);
        as_admin(&gpu, "users.create", user, NULL, 0);
        as_admin(&gpu, "projects.grant", grant, NULL, 0);
    }
}
static size_t member_count(void) { return nodis_node_child_count(one()->members); }
static void show_all(void) {
    CHECK(has(one()->members_box, "|Members (12)|Show all 12|Give a role…|sam|owner|") && member_count() == 8);
    click(one()->show_all);
}
static int are_all_members(void) {
    return member_count() == MEMBERS && is_laid_out(nodis_node_last_child(one()->members));
}
static void show_few(void) {
    CHECK(has(one()->members_box, "|Members (12)|Show fewer|"));
    cli("project", "show", "music", NULL);
    CHECK(cli_says("sam (owner)") && cli_says("user-01 (reader)") && cli_says("user-11 (reader)"));
    click(one()->show_all);
}
static int are_few(void) { return member_count() == 8; }

/* the hero's buttons: the default project is offered while another one is current */
static void at_in_use(void) {
    CHECK(has(one()->hero.marks, "|current") && !in_window(one()->use) && in_window(one()->use_default));
    lab_str(one()->changer.outcome, "text", "");
    click(one()->use_default);
}
static void at_default_again(void) {
    CHECK(has(one()->changer.outcome, "|Your default project is the current one now") && !texts(one()->hero.marks)[0]);
    CHECK(in_window(one()->use) && !in_window(one()->use_default));
    check_remembered("-", "");
    close_window();
}
static void at_members(void) {
    CHECK(in_window(one()->give) && !app->form.dialog);
    click_give();
}

/* ----------------------------------------------------------- steps: Home */

static nodis_node *home_row(size_t i) {
    nodis_node *n = nodis_node_first_child(app->home.projects.rows.box);
    while (i--) n = nodis_node_next_sibling(n);
    return n;
}
static void click_in_home(void) {
    CHECK(app->pages.current == LAB_PAGE_HOME && has(home_row(1), "|music|"));
    click(home_row(1));
}
static void at_from_home(void) {
    CHECK(app->pages.current == LAB_PAGE_PROJECTS && has_focus(one()->back));
    CHECK(says(one()->tab[LAB_ITEMS_DATASETS], "title", "Datasets (2)"));
    lab_app_show(app, LAB_PAGE_HOME);
    lab_rows_focus(&app->home.projects.rows, "default");
    press(SDLK_RETURN);
}
static void at_default_open(void) {
    CHECK(app->pages.current == LAB_PAGE_PROJECTS && has(one()->hero.marks, "|current|your default"));
    CHECK(says(one()->tab[LAB_ITEMS_MODELS], "title", "Models (0)") && has(one()->tabs, "|No models"));
    /* a profile of another server, or none, closes it */
    lab_app_switch(app, "local");
}
static int is_local(void) { return connected() && app->status->local && is_laid_out(page()->message.view); }
static void at_switched(void) {
    CHECK(!one()->name[0]);
    lab_app_switch(app, "gpu");
}

/* ------------------------------------------------- steps: this computer */

static void at_local(void) {
    const char *const args[] = {cli_program, "project", "list", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 1 && said && strstr(said, "is a neuromz-server's command; this is local mode"));
    SDL_free(said);
    CHECK(has(page()->message.view, "|This computer has no projects|Projects are on a server. To see them, switch to a "
                               "profile that has one.|Switch profile"));
    CHECK(!in_window(page()->message.retry) && !in_window(page()->list_view));
    close_window();
}

/* ------------------------------------------------- steps: another's project */

static int has_owner(const char *name, const char *owner) {
    char want[200];
    snprintf(want, sizeof want, "%-20s owner %-14s", name, owner);
    return strstr(cli("project", "list", NULL, NULL), want) != NULL;
}
static void click_new(void) { click(page()->new_project); }
static void type_nobodys(void) {
    CHECK(app->form.count == 2 && says(app->form.fields[1], "placeholder", "Owner (you, when it is empty)"));
    type_text("for-sam");
    press(SDLK_TAB);
    type_text("nobody");
    press(SDLK_RETURN);
}
static int is_no_user(void) { return !app->form.is_waiting && strstr(texts(app->form.note), "nobody") != NULL; }
static void type_sam(void) {
    lab_str(app->form.fields[1], "value", "");
    lab_focus(app->form.fields[1]);
    type_text("sam");
    press(SDLK_RETURN);
}
static int is_made(void) { return !app->form.dialog && is_listed("for-sam"); }
static void at_sams(void) {
    const char *const same[] = {cli_program, "--profile", "gpu", "project", "create", "by-program", "--owner", "sam",
                                NULL};
    cli_run(same);
    CHECK(has_owner("for-sam", "sam") && has_owner("by-program", "sam"));
    click_new();
}
static void type_own(void) {
    type_text("for-me");
    press(SDLK_RETURN);
}
static int is_own_made(void) { return !app->form.dialog && is_listed("for-me"); }
static void open_sams(void) {
    CHECK(has_owner("for-me", "boss"));
    activate(row("for-sam"), SDLK_RETURN);
}
static int is_sams(void) { return is_open("for-sam"); }
/* an admin may do all that its owner may */
static void at_sams_open(void) {
    CHECK(in_window(one()->use) && in_window(one()->remove) && in_window(one()->give) && in_window(one()->limits.button));
    close_window();
}

/* ---------------------------------------------------------- steps: limits */

/* what is in force, and what sets it, as Lab and the program say it */
static int is_limit(const char *key, const char *value, const char *source) {
    char want[200], shown[200], label[200];
    const char *name = lab_format_setting(key, value, label, sizeof label);
    snprintf(want, sizeof want, "  %-24s %s", key, value);
    value_in(one()->limits_lines, name, shown, sizeof shown);
    snprintf(label + strlen(label), sizeof label - strlen(label), " · %s", source);
    cli_in_music("settings", "show", NULL, NULL);
    return same_text(shown, label) && cli_says(want);
}
/* its dialog, with this one chosen: its value shows there */
static void choose_limit(const char *key) {
    char label[200];
    if (!app->form.dialog) lab_setform_open(&one()->limits, one()->limits.title);
    lab_str(app->form.fields[0], "value", lab_format_setting(key, "", label, sizeof label));
    lab_form_check(&app->form);
}
static void set_limit(const char *key, const char *value) {
    choose_limit(key);
    lab_str(app->form.fields[1], "value", value);
    lab_form_check(&app->form);
    lab_focus(app->form.fields[1]);
    press(SDLK_RETURN);
}
static void open_limits(void) { lab_check(nodis_node_set_state(one()->limits_section, NODIS_STATE_OPEN)); }
static int is_limits_form(void) { return is_music() && is_wide_enough(one()->limits.button) && !app->form.dialog; }
static void at_limits(void) {
    CHECK(is_limit("max_epochs", "77", "the server") && in_window(one()->limits.button));
    activate(one()->limits.button, SDLK_RETURN);
}
/* each that the project has, the first chosen, with its value */
static void at_limit_dialog(void) {
    CHECK(has(app->form.dialog, "|Change a limit of music|") && app->form.count == 3);
    CHECK(nodis_node_child_count(app->form.fields[0]) == 9);
    set_limit("max_epochs", "many");
}
static int is_limit_refused(void) {
    return app->form.dialog && !app->form.is_waiting && strstr(texts(app->form.note), "max_epochs") != NULL;
}
static void set_epochs(void) { set_limit("max_epochs", "5"); }
static int is_limit_set(void) { return !app->form.dialog && outcome_is("The limit is changed"); }
static void at_epochs(void) {
    CHECK(is_limit("max_epochs", "5", "this project"));
    CHECK(nodis_node_state(one()->limits_section) & NODIS_STATE_OPEN);
    lab_project_view_open(one(), "");
    lab_projects_open(page(), "music");
    CHECK(!(nodis_node_state(one()->limits_section) & NODIS_STATE_OPEN)); /* (closed for each that is opened) */
    open_limits();
}
static void set_quota(void) { set_limit("quota_mb", "50"); }
static void at_quota(void) {
    CHECK(is_limit("quota_mb", "50", "this project"));
    lab_str(one()->changer.outcome, "text", "");
    choose_limit("quota_mb");
    CHECK(says(app->form.fields[1], "value", "50") && has(app->form.note, "|In MiB: a whole number, or unlimited"));
    set_limit("quota_mb", "unlimited");
}
static void at_unlimited(void) {
    CHECK(is_limit("quota_mb", "0", "this project"));
    lab_str(one()->changer.outcome, "text", "");
    set_limit("model_retention", "downloaded,ttl:72");
}
static void at_retention(void) {
    CHECK(is_limit("model_retention", "downloaded,ttl:72", "this project"));
    lab_str(one()->changer.outcome, "text", "");
    choose_limit("model_retention");
    activate(app->form.fields[2], SDLK_SPACE); /* "Inherit it" */
}
static int is_inherit(void) { return app->form.dialog && lab_form_is_checked(&app->form, 2); }
static void send_inherit(void) {
    activate(app->form.send, SDLK_RETURN);
}
static void at_inherited(void) {
    CHECK(is_limit("model_retention", "keep", "the server"));
    close_window();
}

/* ------------------------------------------------- steps: what one may do */

static void check_reader(void) {
    CHECK(in_window(one()->back) && in_window(one()->use) && !in_window(one()->remove) && !in_window(one()->give));
    CHECK(!in_window(one()->limits.button) && !strstr(texts(one()->members), "Remove"));
}
static void at_ann(void) {
    CHECK(in_window(page()->new_project) && app->form.count == 0);
    open_music();
}
static void at_ann_reads(void) {
    const char *const args[] = {cli_program, "settings", "set", "max_epochs", "5", "--project", "music", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    /* (what is not offered is refused, indeed: round 6a's server says what it needs) */
    CHECK(code != 0 && said && (strstr(said, "forbidden") || strstr(said, "by its owner")));
    if (!said || (!strstr(said, "forbidden") && !strstr(said, "by its owner")))
        fprintf(stderr, "  the program says: %s\n", said ? said : "");
    SDL_free(said);
    check_reader();
    lab_app_switch(app, "rita");
}
static int is_rita(void) { return connected() && !strcmp(app->status->user, "rita") && is_laid_out(page()->list_view); }
static void at_rita(void) {
    CHECK(!in_window(page()->new_project)); /* (her login only reads) */
    open_music();
}
static void at_rita_reads(void) {
    check_reader(); /* (though she owns it) */
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_home(void) { return is_laid_out(app->home.projects.rows.box); }
static void at_rita_home(void) {
    CHECK(!in_window(app->home.new_project));
    close_window();
}

/* ------------------------------------------- steps: what each read asks for */

#define READS_MS 250  /* the backend's check interval here: a read of what is open each time */
#define WATCH_MS 2500 /* how long the reads are counted */

static int describes, model_lists;
static Uint64 noted;

static void note_reads(void) {
    describes = requests_of(&gpu, "projects.describe");
    model_lists = requests_of(&gpu, "models.list");
    noted = SDL_GetTicks();
}
static void show_train(void) { click(app->sidemenu.entries[LAB_PAGE_TRAIN].button); }
static int is_train_known(void) {
    const lab_models *m = app->status ? app->status->models : NULL;
    return app->pages.current == LAB_PAGE_TRAIN && app->train.subject.knows_datasets && m &&
           !strcmp(m->project, app->status->role_project);
}
static int has_watched(void) { return SDL_GetTicks() - noted > WATCH_MS; }
static int has_settled(void) { return SDL_GetTicks() - noted > 500; }
static void at_train_reads(void) {
    int d = requests_of(&gpu, "projects.describe") - describes, m = requests_of(&gpu, "models.list") - model_lists;
    /* the models of the project in use, which the Train page shows, are the project's that it reads: read once (one
     * read may be counted in part at either end) */
    CHECK(d >= 4 && m <= d + 1);
    if (!(d >= 4 && m <= d + 1)) fprintf(stderr, "  %d reads of the project, %d of its models\n", d, m);
    go_to_page();
}
static void go_home(void) {
    click(app->sidemenu.entries[LAB_PAGE_HOME].button);
    noted = SDL_GetTicks();
}
static void at_home_reads(void) {
    int d = requests_of(&gpu, "projects.describe") - describes;
    CHECK(d == 0); /* (the project that was open on the Projects page is not read where it does not show) */
    if (d) fprintf(stderr, "  %d reads of the project from Home\n", d);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

/* ------------------------------------------- (round 6a) steps: its description */

#define ABOUT_MUSIC "Songs, and the models that write them"
static int without_info; /* (an older server: nothing of it is offered, nor said; the steps after this one go by) */
static void click_describe(void) {
    without_info = !server_has(&gpu, "project-info");
    if (without_info) {
        CHECK(!in_window(one()->describe) && !strstr(texts(one()->about), "models "));
        return;
    }
    CHECK(in_window(one()->describe));
    CHECK(has(one()->about, "|models "));
    click(one()->describe);
}
static int is_describing(void) { return without_info || is_dialog(); }
static void type_description(void) {
    if (without_info) return;
    CHECK(has(app->form.dialog, "|Describe music|") && app->form.count == 1);
    type_text(ABOUT_MUSIC);
    press(SDLK_RETURN);
}
static int is_described(void) {
    if (without_info) return 1;
    return !app->form.dialog && outcome_is("The description is changed") && has(one()->about, "|" ABOUT_MUSIC "|");
}
static void at_described(void) {
    size_t i;
    if (without_info) {
        close_window();
        return;
    }
    cli("project", "show", "music", NULL);
    CHECK(cli_says("      " ABOUT_MUSIC "\n"));
    for (i = 0; i < app->status->project_count && strcmp(app->status->projects[i].name, "music"); i++) {
    }
    CHECK(i < app->status->project_count && !strcmp(lab_or_none(app->status->projects[i].description), ABOUT_MUSIC));
    close_window();
}

static const scenario scenarios[] = {
    {"list", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_list}, {is_dialog, type_new}, {is_created, at_created}}},
    {"keyboard", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, start_paging}, {is_searched, at_searched}, {is_down, at_down},
      {is_last_open, at_opened}, {is_list, at_list_again}, {is_added, at_added}, {is_last_open, at_opened_again}}},
    {"pages", with_pages, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {are_pages, at_pages}, {is_last_found, at_last_found}}},
    {"several", with_server, LONG_MS, LONG_MS,
     {{connected, make_two}, {are_two, open_menu_a}, {is_menu, at_menu_a}, {are_selected, delete_both},
      {is_asked, agree_both}, {is_answered, at_answered}, {are_both_gone, at_both_gone}}},
    {"details", with_music, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_list, limit_music}, {is_music, at_music},
     {are_limits_open, at_limits_open}, {are_limits_closed, close_window}}},
    {"use", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, use_it}, {has_outcome, at_used},
      {is_message, at_message}, {is_back, at_back}, {offers_default, use_default}, {has_notice, at_default},
      {is_music, delete_first}, {has_outcome, at_gone}}},
    {"delete", with_music, LONG_MS, LONG_MS,
     {{connected, make_empty}, {has_empty, go_to_page}, {is_list, open_empty}, {is_empty_open, click_delete},
      {is_asked, refuse}, {is_not_asked, at_kept}, {is_asked, agree}, {has_outcome, at_refused}, {is_asked, agree_all},
      {goes_on, look}, {is_deleted_meanwhile, go_and_see}, {is_deleted, at_deleted}, {is_music, close_window}}},
    {"delete-current", with_version, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, click_use}, {has_outcome, at_current},
      {is_asked, agree_music}, {is_deleted, at_none}, {is_default, open_default},
      {is_default_open, at_default_project}}},
    {"members", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, at_members}, {is_dialog, type_nobody},
      {is_unknown, type_long}, {is_long_unknown, at_long_unknown}, {is_trainer, type_bob_now}, {are_changed, at_granted}, {is_reader, click_remove}, {is_asked, agree_revoke},
      {are_changed, at_revoked}}},
    {"describe", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, click_describe}, {is_describing, type_description},
      {is_described, at_described}}},
    {"hero", with_members, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, show_all}, {are_all_members, show_few},
      {are_few, click_use}, {has_outcome, at_in_use}, {has_outcome, at_default_again}}},
    {"home", with_music, LONG_MS, LONG_MS,
     {{connected, click_in_home}, {is_music, at_from_home}, {is_default_open, at_default_open},
      {is_local, at_switched}, {is_list, close_window}}},
    {"owner", with_admin, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_new}, {is_dialog, type_nobodys}, {is_no_user, type_sam},
      {is_made, at_sams}, {is_dialog, type_own}, {is_own_made, open_sams}, {is_sams, at_sams_open}}},
    {"limits", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, open_limits}, {is_limits_form, at_limits},
      {is_dialog, at_limit_dialog}, {is_limit_refused, set_epochs}, {is_limit_set, at_epochs}, {is_limits_form, set_quota},
          {is_limit_set, at_quota}, {is_limit_set, at_unlimited},
      {is_limit_set, at_retention}, {is_inherit, send_inherit}, {is_limit_set, at_inherited}}},
    {"rights", with_ann, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_ann}, {is_music, at_ann_reads}, {is_rita, at_rita},
      {is_music, at_rita_reads}, {is_home, at_rita_home}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_local, at_local}}},
    {"reads", with_music, READS_MS, LONG_MS,
     {{connected, show_train}, {is_train_known, note_reads}, {has_watched, at_train_reads}, {is_list, open_music},
      {is_music, go_home}, {has_settled, note_reads}, {has_watched, at_home_reads}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
