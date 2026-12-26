/* made.c — what the tests of the Train and the Run page have in common: files to work with, models, and the command
 * that a page shows, in a shell. */
#include "made.h"

#include <stdio.h>
#include <string.h>

const char *with(const char *text, const char *from, const char *to) {
    static char out[8192];
    size_t n = 0;
    while (*text && n + 200 < sizeof out) {
        if (!strncmp(text, from, strlen(from))) {
            n += (size_t)snprintf(out + n, sizeof out - n, "%s", to);
            text += strlen(from);
        } else out[n++] = *text++;
    }
    out[n] = '\0';
    return out;
}

const char *in_shell(const char *command, int *code) {
    static char *said;
    char line[9000];
    const char *const args[] = {"sh", "-c", line, NULL};
    CHECK(!strncmp(command, "neuromz ", 8));
    snprintf(line, sizeof line, "'%s' %s", cli_program, command + 8);
    SDL_free(said);
    said = run_program(args, "", code);
    return said ? said : "";
}

void write_file(const char *name, const char *text) {
    char path[1024];
    in_dir(path, sizeof path, name);
    CHECK(write_private(path, text) == 0);
}

void write_images(void) {
    char path[1024], name[40], text[600] = "image,text\n";
    int i;
    for (i = 0; i < 12; i++) {
        SDL_Surface *s = SDL_CreateSurface(6, 5, SDL_PIXELFORMAT_RGB24);
        CHECK(s && SDL_FillSurfaceRect(s, NULL, SDL_MapSurfaceRGB(s, (Uint8)(20 * i), 90, (Uint8)(230 - 20 * i))));
        snprintf(name, sizeof name, "picture-%d.png", i);
        in_dir(path, sizeof path, name);
        CHECK(SDL_SavePNG(s, path));
        SDL_DestroySurface(s);
        snprintf(text + strlen(text), sizeof text - strlen(text), "%s,%s\n", name, i & 1 ? "odd" : "even");
    }
    write_file("images.csv", text);
}

void write_digits(void) {
    static const unsigned char images[16] = {0, 0, 8, 3, 0, 0, 0, 10, 0, 0, 0, 4, 0, 0, 0, 4};
    static const unsigned char labels[8] = {0, 0, 8, 1, 0, 0, 0, 10};
    unsigned char a[16 + 160], b[8 + 10];
    char path[1024];
    int i;
    memcpy(a, images, sizeof images);
    memcpy(b, labels, sizeof labels);
    for (i = 0; i < 160; i++) a[16 + i] = (unsigned char)(i * 37);
    for (i = 0; i < 10; i++) b[8 + i] = (unsigned char)i;
    in_dir(path, sizeof path, "train-images-idx3-ubyte");
    CHECK(SDL_SaveFile(path, a, sizeof a));
    in_dir(path, sizeof path, "train-labels-idx1-ubyte");
    CHECK(SDL_SaveFile(path, b, sizeof b));
}

void write_letters(void) {
    char text[200];
    int i;
    for (i = 0; i < 95; i++) text[i] = (char)(' ' + i);
    snprintf(text + i, sizeof text - 95, "\n\xc3\xa9\xe6\x97\xa5\xf0\x9f\x98\x80");
    write_file("letters.txt", text);
}

#define LARGE_ROWS 500000
void write_large_table(const char *name) {
    char *text = SDL_malloc(LARGE_ROWS * 40), *to = text;
    unsigned x = 1;
    int i;
    to += sprintf(to, "a,b,y\n");
    for (i = 0; i < LARGE_ROWS; i++) {
        x = x * 1103515245u + 12345u;
        to += sprintf(to, "0.%u,0.%u,%d\n", x >> 1, x * 7919u >> 1, i & 1);
    }
    write_file(name, text);
    SDL_free(text);
}

/* ------------------------------------------------- a model made elsewhere */

#define WIDTH 8
#define CONTEXT 16
#define TOKENS 257

static int is_plain(int byte) {
    return (byte >= '!' && byte <= '~') || (byte >= 0xa1 && byte <= 0xac) || byte >= 0xae;
}
/* a byte as GPT-2's vocabulary writes it: a letter, in UTF-8 */
static void write_byte(int byte, char *out) {
    static const char *const escaped[] = {"\\\"", "\\\\"};
    int letter = byte, i;
    if (!is_plain(byte))
        for (letter = 256, i = 0; i < byte; i++) letter += !is_plain(i);
    if (byte == '"' || byte == '\\') SDL_strlcpy(out, escaped[byte == '\\'], 3);
    else if (letter < 128) out[0] = (char)letter, out[1] = '\0';
    else out[0] = (char)(0xc0 | letter >> 6), out[1] = (char)(0x80 | (letter & 63)), out[2] = '\0';
}

static float next_weight(void) {
    static unsigned long long seed = 12345;
    seed = (seed * 1103515245 + 12345) % 2147483648u;
    return (float)((double)seed / 2147483648.0 - 0.5);
}

void write_checkpoint(void) {
    static const struct {
        const char *name;
        int rows, columns; /* (0: it has none) */
    } all[] = {{"wte.weight", TOKENS, WIDTH}, {"wpe.weight", CONTEXT, WIDTH}, {"h.0.ln_1.weight", WIDTH, 0},
               {"h.0.ln_1.bias", WIDTH, 0}, {"h.0.attn.c_attn.weight", WIDTH, 3 * WIDTH},
               {"h.0.attn.c_attn.bias", 3 * WIDTH, 0}, {"h.0.attn.c_proj.weight", WIDTH, WIDTH},
               {"h.0.attn.c_proj.bias", WIDTH, 0}, {"h.0.ln_2.weight", WIDTH, 0}, {"h.0.ln_2.bias", WIDTH, 0},
               {"h.0.mlp.c_fc.weight", WIDTH, 32}, {"h.0.mlp.c_fc.bias", 32, 0}, {"h.0.mlp.c_proj.weight", 32, WIDTH},
               {"h.0.mlp.c_proj.bias", WIDTH, 0}, {"ln_f.weight", WIDTH, 0}, {"ln_f.bias", WIDTH, 0}};
    static char header[4096], vocabulary[4096];
    static float weights[8192];
    unsigned char file[8 + sizeof header + sizeof weights];
    char path[1024], letter[8];
    size_t used = 0, count = 0, i, n;
    in_dir(path, sizeof path, "tiny-gpt2");
    CHECK(SDL_CreateDirectory(path));
    write_file("tiny-gpt2/merges.txt", "#version: 0.2\n");
    write_file("tiny-gpt2/config.json",
               "{\"architectures\": [\"GPT2LMHeadModel\"], \"model_type\": \"gpt2\", \"activation_function\": "
               "\"gelu_new\", \"layer_norm_epsilon\": 1e-05, \"n_ctx\": 16, \"n_embd\": 8, \"n_head\": 2, "
               "\"n_layer\": 1, \"n_positions\": 16, \"vocab_size\": 257}\n");
    for (i = 0; i < 256; i++) {
        write_byte((int)i, letter);
        used += (size_t)snprintf(vocabulary + used, sizeof vocabulary - used, "%s\"%s\": %d", i ? ", " : "{", letter,
                                 (int)i);
    }
    snprintf(vocabulary + used, sizeof vocabulary - used, ", \"<|endoftext|>\": 256}");
    write_file("tiny-gpt2/vocab.json", vocabulary);
    used = (size_t)snprintf(header, sizeof header, "{\"__metadata__\":{\"format\":\"pt\"}");
    for (i = 0; i < COUNT(all); i++) {
        size_t from = count, size = (size_t)all[i].rows * (size_t)(all[i].columns ? all[i].columns : 1);
        while (count < from + size) weights[count++] = next_weight();
        used += (size_t)snprintf(header + used, sizeof header - used, ",\"%s\":{\"dtype\":\"F32\",\"shape\":[%d",
                                 all[i].name, all[i].rows);
        if (all[i].columns)
            used += (size_t)snprintf(header + used, sizeof header - used, ",%d", all[i].columns);
        used += (size_t)snprintf(header + used, sizeof header - used, "],\"data_offsets\":[%d,%d]}", (int)(4 * from),
                                 (int)(4 * count));
    }
    header[used++] = '}';
    while (used % 8) header[used++] = ' ';
    for (i = 0, n = used; i < 8; i++, n >>= 8) file[i] = (unsigned char)n;
    memcpy(file + 8, header, used);
    memcpy(file + 8 + used, weights, count * sizeof *weights);
    in_dir(path, sizeof path, "tiny-gpt2/model.safetensors");
    CHECK(SDL_SaveFile(path, file, 8 + used + count * sizeof *weights));
}

const char *in_test_folder(const char *arg) {
    static char path[1024];
    if (strcmp(arg, "letters.txt")) return arg;
    in_dir(path, sizeof path, arg);
    return path;
}

void make_model(const char *name, const char *const *model) {
    const char *args[20] = {"new"};
    size_t i = 1;
    while (*model) args[i++] = in_test_folder(*model++);
    args[i++] = "--name";
    args[i++] = name;
    args[i] = NULL;
    run_in_music(args);
}
