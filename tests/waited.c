/* waited.c — a plan that runs, as Lab shows it and as the neuromz program's `jobs wait` does at the same time. */
#include "waited.h"

#include "shown.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LAG_S 0.5
#define ROUNDED_S 0.5 /* ("17s") */

/* a state of the job: what Lab and `jobs wait` say of it */
typedef struct job_line {
    char text[160]; /* "stage 1/3  50%  epoch 1/2  evaluating 89%" */
    char loss[24], val[24];
    double left, plan;           /* s; -1: not said */
    double most_left, most_plan; /* (Lab: the longest seen in this state; above, the shortest) */
} job_line;

static job_line seen_lines[4000];
static size_t seen_count;
static char last_val[24]; /* the last stage's, in Lab */
static SDL_Process *waiting; /* `jobs wait` */
static char wait_file[1024];

/* "2.8s", "42s", "1m 40s" */
static double seconds_of(const char *text) {
    int m, sec;
    if (!text[0]) return -1;
    return sscanf(text, "%dm %ds", &m, &sec) == 2 ? m * 60 + sec : atof(text);
}

/* A plan of three stages. Its mini-batches are few and long, so the states last: `jobs wait` draws one a second.
 * (A server cuts a longer table into more stages.) */
void start_plan(void) {
    char a[1024], b[1024], c[1024], val[1024];
    const char *const create[] = {cli_program, "new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    const char *const train[] = {cli_program, "-m", "slow", "train", a, b, c, "--inputs", "0-1", "--targets", "2",
                                 "--epochs", "2", "--batch", "4000", "--lr", "0.001", "--target-loss", "0",
                                 "--val-file", val, "--device", "cpu", "--stages", "--detach", NULL};
    int code = -1;
    write_table("a.csv", 8000, 0);
    write_table("b.csv", 8000, 1);
    write_table("c.csv", 8000, 2);
    write_table("val.csv", 200, 0);
    in_dir(a, sizeof a, "a.csv");
    in_dir(b, sizeof b, "b.csv");
    in_dir(c, sizeof c, "c.csv");
    in_dir(val, sizeof val, "val.csv");
    SDL_free(run_program(create, NULL, &code));
    CHECK(code == 0);
    cli_run(train);
    CHECK(cli_says("3 stages"));
}

/* `jobs wait` on a terminal of its own (it draws its line on one only), into a file */
void start_waiting(void) {
    char command[2200];
    const char *const args[] = {"script", "-qfec", command, wait_file, NULL};
    in_dir(wait_file, sizeof wait_file, "jobs-wait.txt");
    snprintf(command, sizeof command, "stty cols 200; '%s' jobs wait slow", cli_program);
    waiting = start_program(args, NULL, 0);
}

/* the shorter of two times, or the one that is known */
static double shorter(double a, double b) { return a < 0 || (b >= 0 && b < a) ? b : a; }

void note_live(const nodis_node *body) {
    char percent[16] = "", epoch[32] = "", phase[64] = "", left[32], plan[32], val[24];
    const char *all, *detail, *at;
    long long stages = 0, stage = 0, of = 0;
    job_line now, *known;
    size_t i;
    memset(&now, 0, sizeof now);
    value_in(body, "Loss", now.loss, sizeof now.loss);
    value_in(body, "Validation loss", now.val, sizeof now.val);
    value_in(body, "Last val", val, sizeof val);
    value_in(body, "Stage left", left, sizeof left);
    value_in(body, "Plan left", plan, sizeof plan);
    if (val[0]) snprintf(last_val, sizeof last_val, "%s", val);
    all = texts(body);
    detail = strstr(all, "|plan of ");
    CHECK(detail != NULL);
    if (!detail) return;
    CHECK(sscanf(detail, "|plan of %lld stages · stage %lld/%lld", &stages, &stage, &of) == 3 && stages == of);
    at = strstr(detail, "/3 · ");
    if (at) snprintf(phase, sizeof phase, "%.*s", (int)strcspn(at + strlen("/3 · "), "|"), at + strlen("/3 · "));
    at = strchr(detail + 1, '|');
    if (at) CHECK(sscanf(at, "|%15[0-9%%]|epoch %31[0-9/]", percent, epoch) >= 1);
    snprintf(now.text, sizeof now.text, "stage %lld/%lld  %s  epoch %s  %s", stage, of, percent, epoch, phase);
    now.left = now.most_left = seconds_of(left);
    now.plan = now.most_plan = seconds_of(plan);
    for (i = 0; i < seen_count; i++) {
        known = &seen_lines[i];
        if (strcmp(known->text, now.text) || strcmp(known->loss, now.loss) || strcmp(known->val, now.val)) continue;
        known->left = shorter(known->left, now.left);
        known->plan = shorter(known->plan, now.plan);
        known->most_left = SDL_max(known->most_left, now.left);
        known->most_plan = SDL_max(known->most_plan, now.plan);
        return;
    }
    if (seen_count < COUNT(seen_lines)) seen_lines[seen_count++] = now;
}

/* a live line of `jobs wait`: 1 = read */
static int read_line(const char *line, job_line *j) {
    const char *phase, *end, *at;
    memset(j, 0, sizeof *j);
    j->left = j->plan = -1;
    if (strncmp(line, "  stage ", 8) || !(phase = strstr(line, "  epoch "))) return 0;
    if (!(phase = strstr(phase + 2, "  "))) return 0; /* (between two phases) */
    end = strstr(phase + 2, "  ");
    snprintf(j->text, sizeof j->text, "%.*s", (int)((end ? end : line + strlen(line)) - line - 2), line + 2);
    if ((at = strstr(line, "  loss ")) != NULL) sscanf(at, "  loss %23s", j->loss);
    if ((at = strstr(line, "  val ")) != NULL) sscanf(at, "  val %23s", j->val);
    if (end && strstr(end, " left")) j->left = seconds_of(end + 2);
    if ((at = strstr(line, " left, plan ")) != NULL) j->plan = seconds_of(at + strlen(" left, plan "));
    return 1;
}

static int within(double value, double least, double most, double off) {
    if (value >= least - off && value <= most + off) return 1;
    fprintf(stderr, "  the program says %.1f s, Lab %.1f to %.1f s\n", value, least, most);
    return 0;
}

/* The program's times, against those that Lab said in the same epoch at the same percent of the stage: they are about
 * that point, whatever the phase. They count when both know them. At one percent such a time grows as the seconds go
 * by, the faster the less is done, and the two do not look at the same moment: LAG_S apart is right. */
static void compare_times(const job_line *j, int *timed, int *planned) {
    size_t i, point = (size_t)(strstr(j->text, "  epoch ") - j->text) + strlen("  epoch 1/2");
    job_line lab = {.left = -1, .plan = -1, .most_left = -1, .most_plan = -1};
    int stage = 0, stages = 0, percent = 0;
    double off;
    CHECK(sscanf(j->text, "stage %d/%d  %d%%", &stage, &stages, &percent) == 3);
    for (i = 0; i < seen_count; i++) {
        const job_line *k = &seen_lines[i];
        if (strncmp(k->text, j->text, point)) continue;
        lab.left = shorter(lab.left, k->left);
        lab.plan = shorter(lab.plan, k->plan);
        lab.most_left = SDL_max(lab.most_left, k->most_left);
        lab.most_plan = SDL_max(lab.most_plan, k->most_plan);
    }
    off = ROUNDED_S + LAG_S * (100 - percent) / percent;
    if (j->left >= 0 && lab.left >= 0) {
        CHECK(within(j->left, lab.left, lab.most_left, off));
        ++*timed;
    }
    if (j->plan >= 0 && lab.plan >= 0) {
        off += LAG_S * (stages - stage) * 100 / percent;
        CHECK(within(j->plan, lab.plan, lab.most_plan, off));
        ++*planned;
    }
}

/* Lab showed this loss and this validation loss in that stage, not in the same state */
static int figures_seen(const job_line *j) {
    int loss = !j->loss[0], val = !j->val[0];
    size_t i;
    for (i = 0; i < seen_count; i++) {
        if (strncmp(seen_lines[i].text, j->text, strlen("stage 1/3"))) continue;
        loss |= !strcmp(seen_lines[i].loss, j->loss);
        val |= !strcmp(seen_lines[i].val, j->val);
    }
    return loss && val;
}

int has_waited(void) { /* (a step asks once more) */
    static int has_ended;
    if (!waiting || !SDL_WaitProcess(waiting, false, NULL)) return has_ended;
    SDL_DestroyProcess(waiting);
    waiting = NULL;
    has_ended = 1;
    return 1;
}

const char *waited_text(void) {
    static char text[20000];
    char *all = SDL_LoadFile(wait_file, NULL);
    snprintf(text, sizeof text, "%s", all ? all : "");
    SDL_free(all);
    return text;
}

/* Each state that `jobs wait` drew is one that Lab showed, with the same figures. In the first
 * stage the program takes the plan's pace from the percent of its look before: its time for the plan is compared when
 * that percent was the same. */
void compare_with_wait(void) {
    char *text = SDL_LoadFile(wait_file, NULL), *line, *rest = text, val[24] = "", before[24] = "", percent[24];
    int same = 0, other = 0, timed = 0, planned = 0;
    CHECK(text != NULL);
    while (text && (line = SDL_strtok_r(rest, "\r\n", &rest)) != NULL) {
        job_line j;
        size_t i, n = strlen(line);
        const char *at;
        while (n && line[n - 1] == ' ') line[--n] = '\0';
        if (strstr(line, "@stage2") && (at = strstr(line, "  val ")) != NULL) sscanf(at, "  val %23s", val);
        if (!read_line(line, &j)) continue;
        snprintf(percent, sizeof percent, "%.*s", (int)strcspn(j.text, "%"), j.text);
        if (!strncmp(percent, "stage 1/", 8) && strcmp(percent, before)) j.plan = -1;
        snprintf(before, sizeof before, "%s", percent);
        compare_times(&j, &timed, &planned);
        for (i = 0; i < seen_count && strcmp(seen_lines[i].text, j.text); i++) {
        }
        if (i == seen_count) { /* a state shorter than Lab's interval */
            other++;
            continue;
        }
        while (i < seen_count && !(!strcmp(seen_lines[i].text, j.text) && !strcmp(seen_lines[i].loss, j.loss) &&
                                   !strcmp(seen_lines[i].val, j.val)))
            i++;
        if (i == seen_count) { /* the figures changed within the state */
            other++;
            CHECK(figures_seen(&j));
            if (!figures_seen(&j)) fprintf(stderr, "  only the program says: %s\n", line);
            continue;
        }
        same++;
    }
    SDL_free(text);
    printf("figures: %d states of `jobs wait` the same in Lab, %d too short for Lab; the stage's time left compared "
           "%d times, the plan's %d times\n",
           same, other, timed, planned);
    CHECK(same >= 3 && timed >= 3 && planned >= 1);
    CHECK(val[0] && same_text(last_val, val));
}
