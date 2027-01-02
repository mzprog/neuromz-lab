/* run.c — the Run page. What is typed goes into a lab_runform (runform.c), which writes the command; the backend checks
 * that by the rules of the neuromz program, a moment after the last change, and runs it. The command, what the check
 * says and the buttons stay in view under the form. */
#include "run.h"

#include "app.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_timer.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_MS 250      /* after the last change */
#define GIVEN_ROWS 4
#define SPINNER_SIZE 16
#define INPUT 0           /* the group of options that is not in a section */

static const char *const groups[LAB_RUN_GROUPS] = {LAB_RUN_INPUT,   LAB_RUN_WRITES,  LAB_RUN_RESULTS,
                                                   LAB_RUN_COLUMNS, LAB_RUN_WINDOWS, LAB_RUN_PROGRAM};

/* the groups that each section has: from the first one to before the next section's */
static const struct {
    const char *title;
    int first;
} sections[LAB_RUN_SECTIONS + 1] = {
    {"How it writes", 1},
    {"Output", 2},
    {"Columns and windows of a table", 3},
    {"How it runs", 5},
    {NULL, LAB_RUN_GROUPS},
};

static const nodis_theme *theme_of(const lab_run_page *p) { return nodis_window_theme(p->app->win); }

/* The user's role lets files be sent to the server; without that the data can only be there already. */
static int may_upload(const lab_run_page *p) {
    const lab_status *s = p->app->status;
    return s && (s->local || lab_may_add(s->role));
}

static int is_chat(const lab_run_page *p) { return p->subject.knows_model && p->way == LAB_WAY_CHAT; }

/* the option shows for this model and this way */
static int is_there(const lab_run_page *p, size_t i) {
    const lab_status *s = p->app->status;
    if (!p->subject.knows_model || !lab_run_fits(i, p->way, p->subject.is_local, &p->subject.traits)) return 0;
    if (!strcmp(lab_run_field(i)->key, "--confusion-max") && !p->subject.is_local && !(s && s->can.count_options))
        return 0; /* (round 6a: an older server makes it of 20 outputs at most, and takes no number) */
    if (!p->subject.is_local && !(s && s->can.collections) &&
        (!strcmp(lab_run_field(i)->key, "--k") ||
         (p->way == LAB_WAY_CHAT && !strcmp(lab_run_field(i)->key, "--context"))))
        return 0; /* (round 6d: a server without collections has none to give a text before it) */
    return may_upload(p) || strcmp(lab_run_field(i)->key, "--no-compress");
}

/* ------------------------------------------------------------ the command */

/* Copy it into *to, which is freed. */
static void take_text(char **to, const char *text) {
    free(*to);
    *to = malloc(strlen(text) + 1);
    lab_check(*to ? NODIS_OK : NODIS_ERR_NOMEM);
    if (*to) strcpy(*to, text);
}

static void read_form(lab_run_page *p) {
    const char *given = "";
    lab_command data = {0};
    size_t i;
    nodis_node_get_string(p->given, "value", &given);
    take_text(&p->form.given, given);
    lab_sourcelist_read(&p->data, &data);
    take_text(&p->form.data, data.count ? data.args[0] : "");
    lab_command_free(&data);
    for (i = 0; i < LAB_RUN_COUNT; i++) {
        lab_option_value *v = &p->form.options[i];
        lab_option_value_set(v, lab_entry_text(&p->options[i]), lab_entry_more(&p->options[i])); /* (whole) */
    }
}

static void write_command(const lab_run_page *p, lab_command *c) {
    if (p->subject.knows_model)
        lab_runform_command(&p->form, p->way, p->subject.is_local, &p->subject.traits, c);
}

/* the run as the form has it now, to free */
static void read_running(lab_run_page *p, lab_running *r) {
    static const lab_command nothing;
    lab_command said = p->form.said;
    memset(r, 0, sizeof *r);
    r->way = p->way;
    r->may_upload = may_upload(p);
    p->form.said = nothing; /* (a chat gets its lines one by one) */
    write_command(p, &r->base.command);
    p->form.said = said;
    lab_subject_read(&p->subject, &r->base);
}

static int has_relative(const lab_run_page *p) {
    size_t i;
    if (lab_run_takes_data(p->way, &p->subject.traits) && p->form.data &&
        lab_subject_is_relative(&p->subject, p->form.data))
        return 1;
    for (i = 0; i < LAB_RUN_COUNT; i++) {
        lab_field_type type = lab_run_field(i)->type;
        if ((type == LAB_FIELD_FILE || type == LAB_FIELD_SAVE) && is_there(p, i) &&
            lab_subject_is_relative(&p->subject, lab_or_none(p->form.options[i].text)))
            return 1;
    }
    return 0;
}

/* the program's command, to free */
static char *command_line(const lab_run_page *p, char **title) {
    lab_command c = {0};
    char *line;
    write_command(p, &c);
    line = lab_subject_command(&p->subject, lab_way_command(p->way), &c, has_relative(p), title);
    lab_command_free(&c);
    lab_check(line ? NODIS_OK : NODIS_ERR_NOMEM);
    return line;
}

static void show_command(lab_run_page *p) {
    char *title = NULL, *line = command_line(p, &title); /* (whole) */
    lab_command_box_show(&p->command, line && !p->subject.knows_model ? "" : line);
    lab_str(p->command.title, "text", lab_or_none(title));
    free(title);
    free(line);
}

/* ------------------------------------------------------------- the checks */

static void say(lab_run_page *p, const char *text, nodis_color color) {
    lab_str(p->outcome, "text", text);
    lab_color(p->outcome, "color", color);
}

/* the option that a part of the form is; LAB_RUN_COUNT: it is none */
static size_t option_of(const lab_run_page *p, int part) {
    if (part == LAB_PART_MISSING) return lab_run_find(p->checked.missing);
    return part >= LAB_PART_OPTION ? (size_t)(part - LAB_PART_OPTION) : LAB_RUN_COUNT;
}

static int is_data(const lab_run_page *p, int part) {
    if (!lab_run_takes_data(p->way, &p->subject.traits)) return 0;
    return part == LAB_PART_DATA || (part == LAB_PART_GIVEN && p->way == LAB_WAY_TEST) ||
           (part == LAB_PART_MISSING && !strcmp(p->checked.missing, "--data"));
}

static int is_given(const lab_run_page *p, int part) { return part == LAB_PART_GIVEN && !is_data(p, part); }

/* Open the section that has this option. */
static void open_section(lab_run_page *p, size_t option) {
    int s, g;
    for (s = 0; s < LAB_RUN_SECTIONS; s++)
        for (g = sections[s].first; g < sections[s + 1].first; g++)
            if (!strcmp(groups[g], lab_run_field(option)->group))
                lab_check(nodis_node_set_state(p->sections[s], NODIS_STATE_OPEN));
}

/* Put what is wrong beside what it is about. LAB_PART_NONE and "": nothing is wrong. */
static void show_problem(lab_run_page *p, int part, const char *why) {
    size_t i, option = option_of(p, part);
    int on_data = is_data(p, part);
    lab_entry_say(&p->subject.model, part == LAB_PART_MODEL ? why : "");
    lab_entry_say(&p->subject.file, part == LAB_PART_MODEL ? why : "");
    lab_str(p->given_problem, "text", is_given(p, part) ? why : "");
    lab_place(p->given_box, p->given_problem, NULL, is_given(p, part) && *why);
    lab_sourcelist_say(&p->data, p->data.count ? 0 : LAB_SOURCES_NONE, on_data ? why : "");
    for (i = 0; i < LAB_RUN_COUNT; i++) lab_entry_say(&p->options[i], i == option ? why : "");
    if (option < LAB_RUN_COUNT) open_section(p, option);
}

/* what the part is called in the form */
static const char *part_name(const lab_run_page *p, int part) {
    size_t option = option_of(p, part);
    if (option < LAB_RUN_COUNT) return lab_run_field(option)->label;
    if (part == LAB_PART_MODEL) return p->subject.is_local ? "Model file" : "Model";
    if (is_data(p, part)) return "Data";
    if (!is_given(p, part)) return "";
    return p->way == LAB_WAY_NUMBERS || (lab_way_takes_sample(p->way) && !p->subject.traits.is_sequence) ? "Numbers"
                                                                                                         : "Text";
}

static void say_problem(lab_run_page *p) {
    const char *where = part_name(p, p->checked.part), *error = lab_or_none(p->checked.error);
    char *text = NULL;
    lab_say(&text, "%s%s%s", where, *where ? ": " : "", error); /* (whole: round 5c cut it at 200 bytes) */
    say(p, text ? text : "Out of memory", theme_of(p)->danger_text);
    free(text);
}

/* that it can run, and what is sent for it */
static void say_ready(lab_run_page *p) {
    const lab_startable *c = &p->checked;
    char text[200], size[32];
    lab_format_bytes(c->bytes, size, sizeof size);
    if (is_chat(p)) snprintf(text, sizeof text, "Ready: write a line above");
    else if (c->files && !p->subject.is_local)
        snprintf(text, sizeof text, "Ready: %d file%s, %s, %s sent to the server, unless it has %s", c->files,
                 c->files == 1 ? "" : "s", size, c->files == 1 ? "is" : "are", c->files == 1 ? "it" : "them");
    else snprintf(text, sizeof text, "Ready");
    say(p, text, theme_of(p)->text);
}

/* what is known of the run, and what can be done now */
static void show_outcome(lab_run_page *p) {
    nodis_node *row = nodis_node_parent(p->outcome);
    int is_open = p->talk.is_open, waits = !p->is_checked && !is_open;
    int is_ready = p->is_checked && p->checked.is_valid && lab_subject_is_connected(&p->subject) && !p->running;
    lab_place(row, p->busy, p->outcome, p->running || waits);
    lab_place(row, p->stop, NULL, p->running && p->can_stop);
    lab_place(row, p->start, NULL, !is_chat(p) && !(p->running && p->can_stop));
    lab_enable(p->stop, !p->is_stopping);
    lab_enable(p->start, is_ready);
    lab_talkview_allow(&p->talk, is_open || (is_ready && is_chat(p)));
    lab_enable(p->model.panel, !is_open);
    lab_enable(p->sections[0], !is_open);
    lab_enable(p->sections[LAB_RUN_SECTIONS - 1], !is_open);
    if (p->running) say(p, p->is_stopping ? "Stopping…" : "It runs: what comes of it shows under Results",
                        theme_of(p)->text_muted);
    else if (is_open) say(p, "The chat goes on until you end it", theme_of(p)->text_muted);
    else if (p->is_told) return; /* (that says how it went) */
    else if (!p->is_checked) say(p, "Checking…", theme_of(p)->text_muted);
    else if (!p->checked.is_valid) say_problem(p);
    else say_ready(p);
}

static void on_checked(const lab_startable *c, void *user) {
    lab_run_page *p = user;
    if (p->timer) return; /* it is another run again */
    p->is_checked = 1;
    if (lab_startable_copy(&p->checked, c)) {
        lab_startable_free(&p->checked);
        p->checked = *c;
        p->checked.error = NULL;
        lab_say(&p->checked.error, "Out of memory");
    }
    if (!c->is_valid) show_problem(p, c->part, lab_or_none(p->checked.error));
    else if (!p->is_told) show_problem(p, LAB_PART_NONE, "");
    show_outcome(p);
}

static void refuse_model(lab_run_page *p, const char *why) {
    lab_startable refused = {0};
    refused.part = LAB_PART_MODEL;
    refused.error = (char *)why; /* (on_checked copies it) */
    on_checked(&refused, p);
}

static void check(nodis_window *win, uint64_t id, void *user) {
    lab_run_page *p = user;
    lab_running r;
    char *model;
    (void)win, (void)id;
    p->timer = 0;
    model = lab_subject_name(&p->subject);
    if (!model || !*model) {
        refuse_model(p, model ? "Choose the model that runs" : "Out of memory");
        free(model);
        return;
    }
    free(model);
    if (p->subject.refusal) {
        refuse_model(p, p->subject.refusal);
        return;
    }
    if (!p->subject.knows_model) return; /* (it is checked when the model is known) */
    read_running(p, &r);
    lab_backend_check_run(p->app->backend, &r, on_checked, p);
    lab_running_free(&r);
}

/* Check it when the user pauses. */
static void check_soon(lab_run_page *p) {
    p->is_checked = 0;
    if (p->timer) lab_check(nodis_window_cancel_timer(p->app->win, p->timer));
    p->timer = 0;
    if (p->app->pages.current == LAB_PAGE_RUN && p->app->backend) /* (else when it opens) */
        lab_check(nodis_window_set_timer(p->app->win, CHECK_MS, 0, check, p, &p->timer));
}

/* --------------------------------------------- what there is for the model */

static const char *writes_title(lab_way way) {
    if (way == LAB_WAY_CHAT) return "How it answers";
    if (way == LAB_WAY_DRAW || way == LAB_WAY_IMAGE) return "How it draws";
    if (way == LAB_WAY_IMPORTANCE) return "How it ranks them";
    if (lab_way_looks(way)) return "What it shows";
    return way == LAB_WAY_WRITE ? "How it writes" : "The noise";
}

/* A text goes through the model; else it writes one, or reads numbers. */
static int reads_text(const lab_run_page *p) { return lab_way_looks(p->way) && p->subject.traits.is_sequence; }

/* the text field, by what is written into it */
static void show_given(lab_run_page *p) {
    int64_t inputs = p->subject.traits.inputs;
    int is_pass = lab_way_takes_sample(p->way);
    int has_numbers = p->way == LAB_WAY_NUMBERS || (is_pass && !reads_text(p));
    char title[120];
    if (reads_text(p))
        snprintf(title, sizeof title, p->way == LAB_WAY_COMPARE ? "The text that they read"
                                                                 : "The text that goes through it");
    else if (has_numbers)
        snprintf(title, sizeof title, "The %" PRId64 " number%s that it reads, with spaces or commas between them", inputs,
                 inputs == 1 ? "" : "s");
    else if (p->way == LAB_WAY_DRAW) snprintf(title, sizeof title, "What it draws, in words");
    else snprintf(title, sizeof title, "The text that it goes on with");
    lab_str(p->given_title, "text", title);
    lab_str(p->given, "placeholder", has_numbers ? is_pass ? "0.5, -1.2; or a row of data" : "0.5, -1.2" :
                                     is_pass ? "Or a row of data" :
                                     p->way == LAB_WAY_COMPARE ? "Or a part of a file" :
                                     reads_text(p) ? "A part of its training data, or of a file" :
                                     p->way == LAB_WAY_DRAW ? "Any image, without a text" : "It begins by itself");
}

/* The hints that depend on the model and the way. */
static void show_defaults(const lab_model *m, void *user) {
    lab_run_page *p = user;
    size_t i;
    for (i = 0; m && i < LAB_RUN_COUNT; i++) {
        char *text; /* (whole) */
        if (!lab_run_fits(i, p->way, p->subject.is_local, &m->traits)) continue;
        text = lab_run_default(i, p->way, &m->traits, m);
        lab_entry_set_default(&p->options[i], lab_or_none(text));
        free(text);
    }
}

/* Show the ways of this model, and the fields of the one that is chosen. */
static void arrange(lab_run_page *p) {
    const lab_subject *x = &p->subject;
    const lab_traits *t = &x->traits;
    int counts[LAB_RUN_GROUPS] = {0}, way, g, s;
    nodis_node *next[LAB_RUN_GROUPS] = {NULL}, *after = NULL;
    int has_given = p->way == LAB_WAY_WRITE || p->way == LAB_WAY_DRAW || p->way == LAB_WAY_NUMBERS ||
                    lab_way_takes_sample(p->way) || p->way == LAB_WAY_COMPARE || p->way == LAB_WAY_GATES ||
                    p->way == LAB_WAY_ATTENTION;
    int has_data = x->knows_model && lab_run_takes_data(p->way, t);
    size_t i;
    lab_place(p->model.body, p->choice, NULL, x->knows_model);
    for (way = LAB_WAY_COUNT; way-- > 0;) {
        int fits = x->knows_model && lab_way_fits((lab_way)way, t);
        if (way == LAB_WAY_IMPORTANCE - 1) after = NULL; /* (the ones after it are in the other group) */
        lab_place(lab_way_looks((lab_way)way) ? p->looks : p->ways, p->radios[way], after, fits);
        if (fits) after = p->radios[way];
    }
    lab_str(p->ways, "value", lab_way_looks(p->way) ? "" : lab_way_name(p->way));
    lab_str(p->looks, "value", lab_way_looks(p->way) ? lab_way_name(p->way) : "");
    for (i = LAB_RUN_COUNT; i-- > 0;) {
        int fits = is_there(p, i);
        for (g = 0; strcmp(groups[g], lab_run_field(i)->group);) g++;
        lab_place(p->groups[g], p->options[i].view, next[g], fits);
        if (!fits) continue;
        next[g] = p->options[i].view;
        counts[g]++;
    }
    show_given(p);
    lab_place(p->input.body, p->given_box, nodis_node_first_child(p->input.body), x->knows_model && has_given);
    lab_place(p->input.body, p->data_box, p->groups[INPUT], has_data);
    lab_sourcelist_allow_files(&p->data, may_upload(p));
    after = nodis_node_parent(p->command.box) == p->content ? p->command.box : p->results.view;
    lab_str(p->sections[0], "title", writes_title(p->way));
    for (s = LAB_RUN_SECTIONS; s-- > 0;) {
        int count = 0, together = sections[s + 1].first - sections[s].first > 1;
        for (g = sections[s].first; g < sections[s + 1].first; g++) {
            count += counts[g];
            lab_place(p->sections[s], p->groups[g], NULL, counts[g] > 0);
            lab_place(p->sections[s], p->headings[g], p->groups[g], together && counts[g] > 0);
        }
        lab_place(p->content, p->panels[s], after, count > 0);
        if (count) after = p->panels[s];
    }
    lab_place(p->content, p->input.panel, after, x->knows_model && (has_given || has_data || counts[INPUT] > 0));
    lab_place(p->content, p->talk.card.panel, after, is_chat(p)); /* (it has no input besides) */
}

/* Another model is known now: it may run in other ways. */
static void choose_way(lab_run_page *p) {
    int way = 0;
    if (!p->subject.knows_model || lab_way_fits(p->way, &p->subject.traits)) return;
    while (way < LAB_WAY_COUNT - 1 && !lab_way_fits((lab_way)way, &p->subject.traits)) way++;
    p->way = (lab_way)way;
}

static const lab_model *known_model(const lab_run_page *p) {
    const lab_status *s = p->app->status;
    return p->subject.knows_model && s ? s->model : NULL;
}

static void refresh(lab_run_page *p) {
    read_form(p);
    show_command(p);
    check_soon(p);
    show_outcome(p);
}

/* The form has changed: the command is another one. */
static void on_form(void *user) {
    lab_run_page *p = user;
    p->is_changed = 1;
    p->is_told = 0;
    refresh(p);
}

static void on_given(nodis_event *ev, void *user) {
    (void)ev;
    on_form(user);
}

static void on_subject(void *user) {
    lab_run_page *p = user;
    choose_way(p);
    arrange(p);
    show_defaults(known_model(p), p);
    show_problem(p, LAB_PART_NONE, "");
    on_form(p);
}

static void on_way(nodis_event *ev, void *user) {
    lab_run_page *p = user;
    const char *name = "";
    int way = 0;
    nodis_node_get_string(ev->current, "value", &name);
    while (way < LAB_WAY_COUNT - 1 && strcmp(lab_way_name((lab_way)way), name)) way++;
    p->way = (lab_way)way;
    on_subject(p);
}

/* ------------------------------------------------------------------ a run */

/* "story@v1 · Write text" */
static char *write_title(const lab_run_page *p) {
    const char *model, *folder;
    char *out = NULL; /* (whole: round 5d) */
    lab_subject_wants(&p->subject, &model, &folder);
    lab_let_go(folder);
    lab_say(&out, "%s · %s", model, lab_way_name(p->way));
    lab_let_go(model);
    return out;
}

static void on_move(nodis_event *ev, void *user) {
    lab_run_page *p = user;
    (void)ev;
    p->is_elsewhere = 1;
}

/* The page shows the newest result, and goes with it as it grows, until the user goes elsewhere. */
static void show_results(lab_run_page *p) {
    const lab_results *r = &p->results;
    if (p->is_elsewhere || !r->count || p->app->pages.current != LAB_PAGE_RUN) return;
    lab_check(nodis_node_scroll_into_view(r->all[0]->card.panel));
}

static void on_progress(const char *phase, const char *more, void *user) {
    lab_run_page *p = user;
    lab_outcome_go_on(p->running, phase, more);
    show_results(p);
}

/* A result was copied or saved, or could not be. */
static void on_exported(const char *text, int is_wrong, void *user) {
    lab_run_page *p = user;
    if (p->running || p->talk.is_open) return; /* (that is about this) */
    p->is_told = 1;
    show_outcome(p);
    say(p, text, is_wrong ? theme_of(p)->danger_text : theme_of(p)->success_text);
}

static void on_ran(const char *error, int part, lab_result *r, void *user) {
    lab_run_page *p = user;
    const nodis_theme *t = theme_of(p);
    lab_outcome *o = p->running;
    int is_stopped = r->is_stopped;
    p->running = NULL;
    if (o) lab_outcome_end(o, error, r);
    if (!p->is_changed) {
        p->is_told = 1;
        p->checked.missing[0] = '\0';
        if (error) show_problem(p, part == LAB_PART_MISSING ? LAB_PART_NONE : part, error);
        say(p, error ? "It failed: the reason is under Results" : is_stopped ? "Stopped" : "Done",
            error ? t->danger_text : t->success_text);
    }
    show_outcome(p);
    show_results(p);
}

static void on_start(nodis_event *ev, void *user) {
    lab_run_page *p = user;
    lab_running r;
    char *title, *line;
    (void)ev;
    if (p->running || is_chat(p) || (nodis_node_state(p->start) & NODIS_STATE_DISABLED)) return;
    line = command_line(p, NULL);
    title = write_title(p);
    read_running(p, &r);
    p->running = line && title ? lab_results_begin(&p->results, title, line, lab_record_new(&r, line)) : NULL;
    free(line);
    free(title);
    if (!p->running) {
        lab_check(NODIS_ERR_NOMEM);
        lab_running_free(&r);
        return;
    }
    p->can_stop = lab_way_can_stop(p->way, p->subject.is_local, *lab_or_none(p->form.options[lab_run_find("--out")].text) != '\0');
    p->is_stopping = p->is_changed = p->is_told = p->is_elsewhere = 0;
    show_outcome(p);
    show_results(p);
    lab_backend_run(p->app->backend, &r, on_progress, on_ran, p);
    lab_running_free(&r);
}

static void on_stop(nodis_event *ev, void *user) {
    lab_run_page *p = user;
    (void)ev;
    if (!p->running) return;
    p->is_stopping = 1;
    lab_backend_end_run(p->app->backend);
    show_outcome(p);
}

/* ----------------------------------------------------------------- a chat */

static void on_talk(lab_talk what, const char *text, void *user) {
    lab_run_page *p = user;
    lab_talkview_tell(&p->talk, what, text);
}

/* The chat is over: what was said stays in it, and among the results. */
static void finish_chat(lab_run_page *p, const char *error) {
    lab_result r = {0};
    lab_running of;
    lab_record *record;
    char *title, *line;
    const char *seed = lab_or_none(p->form.options[lab_run_find("--seed")].text);
    lab_outcome *o;
    if (!p->talk.is_open) return;
    lab_talkview_finish(&p->talk);
    line = command_line(p, NULL);
    title = write_title(p);
    read_running(p, &of);
    record = line ? lab_record_new(&of, line) : NULL;
    lab_running_free(&of);
    if (record) lab_record_hear(record, lab_text_of(&p->talk.lines.out), lab_text_of(&p->talk.messages.out));
    if (line && title) o = lab_results_begin(&p->results, title, line, record); /* (it takes the record, or frees it) */
    else o = NULL, lab_record_free(record);
    free(line);
    free(title);
    take_text(&r.text, lab_text_of(&p->talk.all));
    r.seed = *seed ? strtoull(seed, NULL, 10) : 1;
    if (o) {
        o->since = p->talk_since;
        lab_outcome_end(o, error, &r);
    }
    lab_result_clear(&r);
    lab_command_free(&p->form.said);
    show_command(p);
}

static void on_talked(const char *error, int part, void *user) {
    lab_run_page *p = user;
    if (error && p->talk.is_open) lab_talkview_tell(&p->talk, LAB_TALK_REFUSED, error);
    finish_chat(p, error);
    p->checked.missing[0] = '\0';
    if (error) show_problem(p, part == LAB_PART_MISSING ? LAB_PART_NONE : part, error);
    show_outcome(p);
}

static void on_spoken(const char *line, void *user) {
    lab_run_page *p = user;
    if (!p->talk.is_open) {
        lab_running r;
        lab_command_free(&p->form.said);
        lab_talkview_begin(&p->talk);
        p->talk_since = SDL_GetTicks();
        read_running(p, &r);
        lab_backend_open_chat(p->app->backend, &r, on_talk, on_talked, p);
        lab_running_free(&r);
        if (!p->talk.is_open) return;
    }
    lab_command_add(&p->form.said, line, LAB_PART_GIVEN);
    lab_talkview_wait(&p->talk);
    lab_backend_say(p->app->backend, line);
    show_command(p);
    show_outcome(p);
}

static void on_end_chat(void *user) {
    lab_run_page *p = user;
    lab_backend_end_chat(p->app->backend);
    finish_chat(p, NULL);
    show_outcome(p);
}

/* --------------------------------------------------------------- building */

/* The cards are one under the other, each as high as it needs. */
static void build_card(lab_card *c, const char *title, const nodis_theme *t) {
    lab_card_build(c, title, t);
    lab_num(c->panel, "grow", 0);
}

static nodis_node *build_ways(lab_run_page *p, const char *title, const nodis_theme *t) {
    nodis_node *n;
    lab_muted(p->choice, title, t);
    n = lab_node(p->choice, "radiogroup");
    lab_str(n, "direction", "row");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_way, p));
    return n;
}

static void build_model(lab_run_page *p, nodis_node *head, const nodis_theme *t) {
    int way;
    build_card(&p->model, "Model", t);
    lab_attach(p->content, p->model.panel);
    p->subject.changed = on_subject;
    p->subject.defaults = show_defaults;
    p->subject.user = p;
    lab_subject_build(&p->subject, p->app, LAB_PAGE_RUN, head, lab_entries(p->model.body, t));
    p->choice = lab_node(p->model.body, "choice");
    lab_num(p->choice, "gap", t->spacing[1]);
    p->ways = build_ways(p, "What it does", t);
    p->looks = build_ways(p, "Look inside", t);
    for (way = 0; way < LAB_WAY_COUNT; way++) {
        nodis_node *n = p->radios[way] = lab_node(lab_way_looks((lab_way)way) ? p->looks : p->ways, "radio");
        lab_str(n, "text", lab_way_name((lab_way)way));
        lab_str(n, "value", lab_way_name((lab_way)way));
    }
}

/* the options of a group, in a row that wraps; not in the tree yet */
static void build_group(lab_run_page *p, int g, const nodis_theme *t) {
    size_t i;
    p->groups[g] = lab_entries(p->content, t);
    p->headings[g] = lab_heading(p->content, groups[g], t->font_normal);
    lab_detach(p->headings[g]);
    lab_detach(p->groups[g]);
    for (i = 0; i < LAB_RUN_COUNT; i++)
        if (!strcmp(lab_run_field(i)->group, groups[g]))
            lab_entry_build(&p->options[i], p->groups[g], lab_run_field(i), p->app->win, on_form, p);
}

static void build_input(lab_run_page *p, const nodis_theme *t) {
    build_card(&p->input, "Input", t);
    p->given_box = lab_node(p->input.body, "given");
    lab_num(p->given_box, "gap", t->spacing[1]);
    p->given_title = lab_muted(p->given_box, "", t);
    p->given = lab_node(p->given_box, "textarea");
    lab_check(nodis_node_set_int(p->given, "rows", GIVEN_ROWS));
    lab_check(nodis_node_add_handler(p->given, NODIS_EVENT_TYPE_CHANGE, on_given, p));
    lab_check(nodis_node_add_handler(p->given, NODIS_EVENT_TYPE_SUBMIT, on_start, p));
    p->given_problem = lab_wrap(lab_muted(p->given_box, "", t));
    lab_color(p->given_problem, "color", t->danger_text);
    lab_detach(p->given_problem);
    p->data_box = lab_node(p->input.body, "data");
    lab_num(p->data_box, "gap", t->spacing[1]);
    lab_muted(p->data_box, "Data", t);
    lab_sourcelist_build(&p->data, p->data_box, p->app->win, "No data yet", "test.csv, a folder, mnist:test", 1,
                         on_form, p);
    lab_attach(p->input.body, p->groups[INPUT]);
}

static void build_section(lab_run_page *p, int s, const nodis_theme *t) {
    nodis_node *n;
    lab_check(nodis_node_create(&p->panels[s], "panel"));
    n = p->sections[s] = lab_node(p->panels[s], "collapsible");
    lab_str(n, "title", sections[s].title);
    lab_num(n, "padding_left", 0);
    lab_num(n, "padding_right", 0);
    lab_num(n, "gap", t->spacing[3]);
    if (s < 2) lab_check(nodis_node_set_state(n, NODIS_STATE_OPEN));
}

static void build_foot(lab_run_page *p, nodis_node *page, const nodis_theme *t) {
    nodis_node *foot = lab_node(page, "foot"), *row;
    lab_num(foot, "padding", t->spacing[5]);
    lab_num(foot, "padding_top", t->spacing[3] + LAB_LINE);
    lab_num(foot, "padding_bottom", t->spacing[3]);
    lab_num(foot, "gap", t->spacing[2]);
    lab_border(foot, "border_top", t);
    lab_command_box_build(&p->command, p->app->win, page, foot, p->content, p->results.view);
    row = lab_row(foot, "row");
    lab_num(row, "gap", t->spacing[2]);
    p->busy = lab_node(row, "spinner");
    lab_num(p->busy, "size", SPINNER_SIZE);
    p->outcome = lab_paragraph(row, "", t->text_muted);
    lab_num(p->outcome, "grow", 1);
    lab_num(p->outcome, "min_width", 0);
    p->stop = lab_quiet_button(row, "Stop");
    lab_on_click(p->stop, on_stop, p);
    p->start = lab_node(row, "button");
    lab_str(p->start, "text", "Run");
    lab_on_click(p->start, on_start, p);
}

void lab_run_build(lab_run_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    static const nodis_event_type moves[] = {NODIS_EVENT_TYPE_SCROLL, NODIS_EVENT_TYPE_MOUSE_DOWN,
                                             NODIS_EVENT_TYPE_KEY_DOWN};
    nodis_node *head;
    int i;
    p->app = app;
    lab_clear(page); /* the title it had before */
    head = lab_page_head(page, t);
    p->scroll = lab_node(page, "scroll");
    lab_num(p->scroll, "grow", 1);
    for (i = 0; i < (int)(sizeof moves / sizeof *moves); i++)
        lab_check(nodis_node_add_handler(p->scroll, moves[i], on_move, p));
    p->content = lab_page_content(p->scroll, t);
    for (i = 0; i < LAB_RUN_GROUPS; i++) build_group(p, i, t);
    build_model(p, head, t);
    build_input(p, t);
    for (i = 0; i < LAB_RUN_SECTIONS; i++) build_section(p, i, t);
    p->talk.spoken = on_spoken;
    p->talk.ended = on_end_chat;
    p->talk.user = p;
    lab_talkview_build(&p->talk, app->win);
    p->results.told = on_exported;
    p->results.user = p;
    lab_results_build(&p->results, app, t);
    lab_attach(p->content, p->results.view);
    build_foot(p, page, t);
    arrange(p);
    on_form(p);
}

static void free_unless_placed(nodis_node *n) {
    if (n && !nodis_node_parent(n)) nodis_node_free(n);
}

void lab_run_free(lab_run_page *p) {
    size_t i;
    if (!p->app) return;
    lab_subject_free(&p->subject);
    lab_startable_free(&p->checked);
    lab_command_box_free(&p->command);
    for (i = 0; i < LAB_RUN_COUNT; i++) {
        lab_entry_free(&p->options[i]);
        free_unless_placed(p->options[i].view);
    }
    lab_sourcelist_free(&p->data);
    lab_talkview_free(&p->talk);
    lab_results_free(&p->results);
    for (i = 0; i < LAB_WAY_COUNT; i++) free_unless_placed(p->radios[i]);
    free_unless_placed(p->choice);
    free_unless_placed(p->given_problem);
    free_unless_placed(p->given_box);
    free_unless_placed(p->data_box);
    for (i = 0; i < LAB_RUN_GROUPS; i++) {
        free_unless_placed(p->headings[i]);
        free_unless_placed(p->groups[i]);
    }
    for (i = 0; i < LAB_RUN_SECTIONS; i++) free_unless_placed(p->panels[i]);
    free_unless_placed(p->input.panel);
    free_unless_placed(p->busy);
    free_unless_placed(p->stop);
    free_unless_placed(p->start);
    lab_runform_free(&p->form);
}

/* ---------------------------------------------------------------- showing */

/* What ran on a profile that is no longer used has ended without a word. */
static void drop_lost(lab_run_page *p) {
    lab_result nothing = {0};
    static const char *const why = "Another profile is used now: this ended before its result came";
    lab_outcome *o = p->running;
    if (o && !lab_backend_is_running(p->app->backend)) {
        p->running = NULL;
        lab_outcome_end(o, why, &nothing);
    }
    if (p->talk.is_open && !lab_backend_is_chatting(p->app->backend)) finish_chat(p, NULL);
}

void lab_run_show(lab_run_page *p, const lab_status *s) {
    int is_new = lab_subject_is_other(&p->subject, s), learned;
    if (is_new) {
        /* (a chat goes on with the model that it was begun with, in the project that was used then) */
        if (p->talk.is_open && lab_backend_is_chatting(p->app->backend)) lab_backend_end_chat(p->app->backend);
        drop_lost(p);
        lab_subject_forget(&p->subject, s);
        p->is_told = 0;
        if (p->app->pages.current == LAB_PAGE_RUN) lab_app_follow(p->app);
    }
    drop_lost(p);
    if (p->app->pages.current != LAB_PAGE_RUN) return; /* (then nothing is read for it) */
    if (p->talk.is_open) { /* (its model stays, also when another one is loaded meanwhile) */
        show_outcome(p);
        return;
    }
    learned = lab_subject_learn(&p->subject, s);
    if (learned & LAB_SUBJECT_DATASETS || is_new) lab_sourcelist_offer(&p->data, &p->subject.datasets);
    if (is_new || learned) {
        choose_way(p);
        arrange(p);
        show_defaults(known_model(p), p);
        refresh(p);
    } else show_outcome(p);
}

void lab_run_open(lab_run_page *p) {
    lab_sourcelist_offer(&p->data, &p->subject.datasets); /* (lab_run_leave freed them) */
    if (p->app->status) lab_run_show(p, p->app->status);
    lab_results_open(&p->results);
    if (!p->is_checked && !p->timer) refresh(p); /* (it is checked only while it shows) */
}

void lab_run_leave(lab_run_page *p) {
    static const lab_command nothing;
    lab_sourcelist_offer(&p->data, &nothing); /* (a project's datasets may be many: their options are made again) */
}

void lab_run_choose(lab_run_page *p, const char *model) {
    if (*model && p->talk.is_open) on_end_chat(p); /* (it is about another model) */
    lab_subject_choose(&p->subject, model);
    if (*model) p->is_told = 0;
}
