/* Regression checks for the test driver. Each refusal runs in its own
   process so an unrelated error or a signal cannot satisfy a check. */
#define main drive_main
#include "drive.c"
#undef main

static const char *folder, *fixture;
static char control[1024], file_name[1030], late[1024];
static unsigned wrong;

static void check(const char *name, void (*test)(void), const char *reason)
{
    FILE *log = tmpfile();
    char got[256] = {0};
    int status;
    pid_t child;

    if (log == NULL || fflush(NULL) != 0 || (child = fork()) < 0)
        stop("starting a driver check");
    if (child == 0) {
        if (dup2(fileno(log), 2) < 0 || freopen("/dev/null", "w", stdout) == NULL)
            _exit(2);
        test();
        exit(0);
    }
    if (waitpid(child, &status, 0) != child || fseek(log, 0, SEEK_SET) != 0)
        stop("reading a driver check");
    if (fread(got, 1, sizeof got - 1, log) == sizeof got - 1 || ferror(log) || fclose(log) != 0)
        stop("the driver check log");
    if (!WIFEXITED(status) || WEXITSTATUS(status) != (reason != NULL) ||
        strcmp(got, reason == NULL ? "" : reason) != 0) {
        fprintf(stderr, "wrong: %s (status %d, output '%s')\n", name, status, got);
        wrong++;
    }
}

/* A peer with one function shifts both scheduler functions by one.
   The 0x10 before i32.add is the value 16. The next 0x10 is a call. */
static void compare(unsigned add, unsigned target)
{
    static const unsigned char empty[] = {2, 0, 0x0b};
    unsigned char expr[] = {10, 0, 0x41, 2, 0x41, 0x10, 0x6a, 0x1a, 0x10, 0, 0x0b};
    unsigned i;

    for (i = 0; i < ARTIFACTS; i++) {
        Artifact *a = &art[i];
        a->functions = i == NEXT ? 2 : 1;
        a->start[10] = 1;
        a->file.len = 1;
        number(&a->file, a->functions);
        put_all(&a->file, empty, sizeof empty);
        if (i == NEXT)
            put_all(&a->file, expr, sizeof expr);
        a->end[10] = a->file.len;
    }
    expr[6] = add;
    expr[9] = target;
    write_types();
    number(&part, 9);
    for (i = 0; i < 9; i++)
        number(&part, 0);
    section(3);
    number(&part, 9);
    for (i = 0; i < 9; i++)
        if (i == 2)
            put_all(&part, expr, sizeof expr);
        else
            put_all(&part, empty, sizeof empty);
    section(10);
    write_file(file_name);
    same(control);
}

static void right_call(void) { compare(0x6a, 1); }
static void unmoved_call(void) { compare(0x6a, 0); }
static void changed_add(void) { compare(0x6b, 1); }

static void short_body(void)
{
    /* A body length may not borrow bytes from the section that follows. */
    static const unsigned char bytes[] = {
        0, 'a', 's', 'm', 1, 0, 0, 0, 3, 2, 1, 0, 10, 3, 1, 2, 0
    };
    put_all(&out, bytes, sizeof bytes);
    write_file(file_name);
    read_artifact(&art[PEER], control);
}

static void short_export(void)
{
    static const unsigned char bytes[] = {0, 1, 1, 'x', 0, 0};
    Artifact *a = &art[PEER];
    put_all(&a->file, bytes, sizeof bytes);
    a->start[7] = 1;
    a->end[7] = 3;
    a->functions = 1;
    entry(PEER, "x");
}

static void read_cell(unsigned width, unsigned elements, unsigned bytes, unsigned index)
{
    const Object sample = {"state", "word", elements, 256, width, 0};
    cell = &sample;
    answer.len = bytes;
    if (value(index) != 0)
        stop("unexpected cell value");
}

static void last_word(void) { read_cell(2, 2, 4, 1); }
static void short_word(void) { read_cell(2, 2, 3, 1); }
static void next_field(void) { read_cell(1, 1, 8, 1); }

static void short_peer(void)
{
    read_scene(folder, "late");
    /* The next bank still has bytes, but the last field is absent. */
    art[PEER].objects = (unsigned)(find(PEER, "state", "seed_b") - art[PEER].object);
    answer.len = PEERS * state_len(PEER);
    peer_term(0);
}

static void short_span(void)
{
    const Object *span;
    read_scene(folder, "late");
    span = find(PEER, "state", "span");
    art[PEER].object[span - art[PEER].object].len = 3;
    write_start();
}

static void short_state(void)
{
    const Scene *scene = read_scene(folder, "late");
    const Object *last = find(NEXT, "state", "was_ready");
    strcpy(art[NEXT].object[last - art[NEXT].object].kind, "work");
    engine("wasmtime", "unused");
    terms("unused", "look", 0, 0, scene);
}

static void bad_sum(char *from, char *to)
{
    char *args[] = {"drive", "sum", "wasmtime", "unused", "unused", from, to, NULL};
    if (drive_main(7, args) != 0)
        stop("unexpected sum failure");
}

static void reversed(void) { bad_sum("5", "4"); }
static void negative(void) { bad_sum("0", "-1"); }
static void too_many(void) { bad_sum("1001", "1001"); }
static void wrap(void) { bad_sum("4294967295", "4294967295"); }
static void overflow(void) { bad_sum("0", "4294967296"); }
static void junk(void) { bad_sum("2x", "3"); }
static void missing(void) { bad_sum("", "0"); }

static void bad_terms(void)
{
    char *args[] = {"drive", "terms", (char *)folder, "late", "interp", "unused", "look", "unused", "1", "0", NULL};
    if (drive_main(10, args) != 0)
        stop("unexpected terms failure");
}

static void word(int other, const char *last, uint32_t want)
{
    char text[512];
    uint32_t words[WORDS];
    unsigned i;
    interp = other;
    strcpy(text, interp ? "look() => i32:" : "");
    for (i = 1; i < WORDS; i++)
        strcat(text, interp ? "0, i32:" : "0\n");
    strcat(text, last);
    read_words(text, words);
    if (words[WORDS - 1] != want)
        stop("unexpected word");
}

static void signed_min(void) { word(0, "-2147483648\n", 2147483648u); }
static void unsigned_max(void) { word(1, "4294967295\n", UINT32_MAX); }
static void signed_max(void) { word(0, "2147483647\n", INT32_MAX); }
static void above_signed(void) { word(0, "2147483648\n", 2147483648u); }
static void negative_unsigned(void) { word(1, "-1\n", UINT32_MAX); }
static void below_min(void) { word(0, "-2147483649\n", 2147483647u); }
static void above_max(void) { word(1, "4294967296\n", 0); }
static void long_number(void) { word(0, "18446744073709551616\n", UINT32_MAX); }
static void extra_word(void) { word(1, "0, i32:0\n", 0); }

/* The same helper edits both programs and traces. A prefix of a
   current cell name must fail even if an old directory still exists. */
static void change_text(const char *old)
{
    execl(fixture, fixture, "change", old, "", control, (char *)NULL);
    _exit(2);
}

static void empty_text(void) { change_text(""); }
static void delete_text(void) { change_text("next_1"); }
static void repeated_text(void) { change_text("|"); }
static void overlap(void) { change_text("aa"); }

static void check_name(const char *trace, int linked_name)
{
    put_all(&out, (const unsigned char *)trace, strlen(trace));
    write_file(file_name);
    if (linked_name)
        execl(fixture, fixture, "linked", file_name, "scene_1", "scene_2", (char *)NULL);
    else
        execl(fixture, fixture, "cells", control, file_name, (char *)NULL);
    _exit(2);
}

static void present(void) { check_name("scene|next_1|code|law\n", 0); }
static void removed(void) { check_name("scene|next|code|law\n", 0); }
static void active_link(void) { check_name("scene_2|a|b|code|law\n", 1); }
static void old_link(void) { check_name("scene|a|b|code|law\n", 1); }

static void check_fixtures(void)
{
    static const unsigned char cells[] = "next_1|aaa|b|file|code|law\n";
    if (snprintf(control, sizeof control, "%s/check-cells", folder) >= (int)sizeof control ||
        snprintf(file_name, sizeof file_name, "%s/check-traces", folder) >= (int)sizeof file_name)
        stop("a long name");
    put_all(&out, cells, sizeof cells - 1);
    write_file(control);
    out.len = 0;
    check("empty old text", empty_text, "wrong: empty old text\n");
    check("empty replacement", delete_text, NULL);
    check("repeated text", repeated_text, "");
    check("overlapping text", overlap, "");
    check("current cell", present, NULL);
    check("removed cell", removed, "wrong: no current cell named next\n");
    check("current linked part", active_link, NULL);
    check("retired linked part", old_link, "wrong: no current linked part named scene\n");
}

static void count_calls(const char *which, const char *path)
{
    static const unsigned calls[] = {0, 37, 38, 39, 40};
    uint32_t words[WORDS];
    unsigned i;

    engine(which, path);
    ask(late, "twice", 40, COUNT, words);
    if (words[0] != 40) {
        fprintf(stderr, "wrong: %s ran %u calls for 40 on restart\n", which, words[0]);
        wrong++;
    }
    for (i = 0; i < sizeof calls / sizeof calls[0]; i++) {
        ask(late, "look", calls[i], COUNT, words);
        if (words[0] != calls[i]) {
            fprintf(stderr, "wrong: %s ran %u calls for %u\n", which, words[0], calls[i]);
            wrong++;
        }
    }
    read_range(late, "look", 1, COUNT, 1);
    if (answer.len != 1 || answer.data[0] != 1) {
        fprintf(stderr, "wrong: %s kept padding in a one-byte read\n", which);
        wrong++;
    }
}

int main(int argc, char **argv)
{
    if (argc != 5)
        stop("check_drive DIR WASMTIME WASM_INTERP FIXTURE");
    folder = argv[1];
    fixture = argv[4];
    check_fixtures();
    if (calls("0") != 0 || calls("1000") != 1000)
        stop("a valid call count");
    if (snprintf(control, sizeof control, "%s/check-body", folder) >= (int)sizeof control ||
        snprintf(late, sizeof late, "%s/run-late.wasm", folder) >= (int)sizeof late)
        stop("a long name");
    snprintf(file_name, sizeof file_name, "%s.wasm", control);
    check("right call", right_call, NULL);
    check("unmoved call", unmoved_call, "drive: a wrong call operand\n");
    check("literal 16", changed_add, "drive: a byte that is not the operand of a call\n");
    check("short body", short_body, "drive: a section of an artifact\n");
    check("short export", short_export, "drive: a section of an artifact\n");
    check("last whole word", last_word, NULL);
    check("short word", short_word, "drive: a cell of the state\n");
    check("next field", next_field, "drive: a cell of the state\n");
    check("short peer", short_peer, "drive: the peer state ports\n");
    check("short span", short_span, "drive: a peer start field\n");
    check("short state", short_state, "drive: the scheduler ports\n");
    check("reversed sum", reversed, "drive: a call range\n");
    check("negative", negative, "drive: a call range\n");
    check("too many calls", too_many, "drive: a call range\n");
    check("wrap", wrap, "drive: a call range\n");
    check("overflow", overflow, "drive: a call range\n");
    check("junk", junk, "drive: a call range\n");
    check("missing", missing, "drive: a call range\n");
    check("reversed terms", bad_terms, "drive: a call range\n");
    check("signed minimum", signed_min, NULL);
    check("unsigned maximum", unsigned_max, NULL);
    check("signed maximum", signed_max, NULL);
    check("above signed maximum", above_signed, "drive: an engine word\n");
    check("negative unsigned", negative_unsigned, "drive: an engine word\n");
    check("below minimum", below_min, "drive: an engine word\n");
    check("above maximum", above_max, "drive: an engine word\n");
    check("conversion overflow", long_number, "drive: an engine word\n");
    check("extra word", extra_word, "drive: an engine word\n");
    count_calls("wasmtime", argv[2]);
    count_calls("interp", argv[3]);
    if (wrong != 0)
        return 1;
    puts("s8 sched: driver checks passed");
    return 0;
}
