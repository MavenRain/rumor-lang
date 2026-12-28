/* The command `build`. The checker never calls a file of this folder. */
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "command.h"
#include "../gossip.h"
#include "cells.h"
#include "wasm.h"

enum { PEERS = 4096, FOLDER_BYTES = 4096, NAME_BYTES = 16, TOPOLOGY_BYTES = 1048576, ROW_BYTES = 256 };

static const uint64_t memory_most = (uint64_t)1 << 32;
static const Fault not_net = {"IR_ENTRY", "this is not the graph of the peers", "write net : Topology N E, with the number of edges of the entries"};
static const Fault not_empty = {"BUILD_FOLDER", "the target is not an empty folder, or its path is too long", "give a new folder or an empty one, with a path of at most 4096 bytes"};
static const Fault cannot_save = {"IO", "cannot write the files of the build", "check the folder, the permissions and the disk"};
static const Fault not_clean = {"IO", "cannot write the files of the build, and the target is not clean", "check the target and its .rumor.* folders for files to keep before trying again"};
static const Fault no_memory = {"IO", "no memory for the build", "stop other programs"};

/* Each call of build_program writes all of them again, and `topology` is read only
   up to the length of its Json. */
static char source[SOURCE_BYTES], refused_name[SOURCE_BYTES], topology[TOPOLOGY_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

/* The length of the text in `topology`, and the first refusal. */
typedef struct {
    size_t len;
    Refusal no;
} Json;

/* The sizes in the types of `net` and of the entries, and the bytes of all queues. */
typedef struct {
    uint64_t peers, edges, generations, messages, queues;
    Json json;
} Graph;

typedef struct {
    const char *name;
    const void *data;
    size_t len;
} NewFile;

static int refuse_entry(Refusal *no, const char *name)
{
    Text t = {name, strlen(name)};
    no->why = &ir_entry;
    no->name = t;
    return 0;
}

/* The definition with the name `wanted`, if its written type is a use of the family
   with this hash. `sizes` gets the sizes in this type. */
static const Global *use_of(Kernel *k, const char *wanted, const char *hash, const Scope **sizes)
{
    const Item *item = file.items;
    const Term *type;
    const Global *head;
    Token name;
    Arg *args;
    while (item != NULL && !(item->start.kind == DEF && item->name.len == strlen(wanted) &&
                             memcmp(item->name.data, wanted, item->name.len) == 0))
        item = item->next;
    /* The build file writes the sizes in the type, so the item has no size parameter. */
    if (item == NULL || item->as.decl.sizes != NULL)
        return NULL;
    type = item->as.decl.type;
    if (type->form != APPLY || type->as.app.head->form != ATOM)
        return NULL;
    name = type->as.app.head->as.atom;
    if (name.kind != NAME && name.kind != QUALIFIED)
        return NULL;
    refuel(k);
    /* A built-in name, for example Option, has no global. */
    head = visible_global(k, name.text);
    if (head == NULL || strcmp(head->identity->hash, hash) != 0)
        return NULL;
    args = type->as.app.first;
    refuel(k);
    *sizes = family_use(k, NULL, name, head, &args)->sizes;
    return visible_global(k, item->name);
}

/* The entries of `want`. The first one that is missing, that has a different type
   or that has other sizes than the one before it is refused. `all` gets the sizes. */
static int find_entries(Kernel *k, unsigned want, Entries *entries, const Scope **all, Refusal *no)
{
    /* `begin` has no term, so the type of the state comes from an entry. */
    unsigned find = (want & ~(unsigned)WANT_BEGIN) != 0 ? want : WANT_READY, i;
    const Scope *before = NULL;
    for (i = 0; i < ENTRY_SHAPES; i++) {
        const EntryShape *shape = &entry_shape[i];
        const Scope *sizes = NULL;
        if ((find & shape->want) == 0)
            continue;
        entries->entry[i] = use_of(k, shape->name, entry_hash(shape->want), &sizes);
        if (entries->entry[i] == NULL || (before != NULL && !equal_sizes(before, sizes)))
            return refuse_entry(no, shape->name);
        before = sizes;
    }
    entries->want = want;
    *all = before;
    return 1;
}

static void refuse_json(Json *j, const char *name, uint64_t got, uint64_t cap)
{
    if (j->no.why == NULL)
        j->no = (Refusal){&ir_limit, {name, strlen(name)}, got, cap};
}

/* Each part has less than ROW_BYTES bytes: at most 6 numbers and one name. */
static void put(Json *j, const char *format, ...)
{
    char row[ROW_BYTES];
    va_list args;
    int len;
    va_start(args, format);
    len = vsnprintf(row, sizeof row, format, args);
    va_end(args);
    if (len < 0 || (size_t)len >= sizeof row || (size_t)len > TOPOLOGY_BYTES - j->len) {
        refuse_json(j, "bytes of topology.json", (uint64_t)TOPOLOGY_BYTES + 1, TOPOLOGY_BYTES);
        return;
    }
    memcpy(topology + j->len, row, (size_t)len);
    j->len += (size_t)len;
}

static const char *before_row(uint64_t row)
{
    return row == 0 ? "" : ",\n";
}

static Value *part_of(Kernel *k, Value *v, int second)
{
    if (!is_operation(v, F_PAIR))
        fault(k, k->start, &not_net);
    return second ? v->b : v->a;
}

static uint64_t number_of(Kernel *k, Value *v)
{
    if (!is_literal(v, L_NUMBER) || v->literal.number->form != DECIMAL)
        fault(k, k->start, &not_net);
    return digits_of(v->literal.number->digits);
}

/* The cases of Link in std/graph.rumor. The last one has no F_LEFT. */
static const char *link_of(Kernel *k, Value *v)
{
    static const char *const links[] = {"memory", "tcp", "webrtc", "ethernet", "radio"};
    size_t i, last = sizeof links / sizeof links[0] - 1;
    for (i = 0; i < last && is_operation(v, F_RIGHT); i++)
        v = v->a;
    if (i < last && !is_operation(v, F_LEFT))
        fault(k, k->start, &not_net);
    return links[i];
}

/* The bytes of the two queues of an edge are added. A sum that does not fit is
   UINT64_MAX. */
static uint64_t with_queues(uint64_t sum, uint64_t frame, uint64_t queue)
{
    if (queue != 0 && frame > UINT64_MAX / 2 / queue)
        return UINT64_MAX;
    return sum > UINT64_MAX - 2 * frame * queue ? UINT64_MAX : sum + 2 * frame * queue;
}

/* A Joint has the two ends and the wire: the link, the frame cap and the queue cap. */
static void put_joint(Kernel *k, Graph *g, uint64_t edge, Value *v)
{
    Value *ends = part_of(k, v, 0), *wire = part_of(k, v, 1), *caps = part_of(k, wire, 1);
    uint64_t from = number_of(k, part_of(k, ends, 0)), to = number_of(k, part_of(k, ends, 1));
    uint64_t frame = number_of(k, part_of(k, caps, 0)), queue = number_of(k, part_of(k, caps, 1));
    put(&g->json, "%s{\"edge\":%" PRIu64 ",\"from\":%" PRIu64 ",\"to\":%" PRIu64 ",\"link\":\"%s\",\"frame\":%" PRIu64 ",\"queue\":%" PRIu64 "}",
        before_row(edge), edge, from, to, link_of(k, part_of(k, wire, 0)), frame, queue);
    g->queues = with_queues(g->queues, frame, queue);
}

/* The text up to the last edge. Each edge has more than one byte in it, so the
   first test stops a number that `unsigned` would cut. */
static void put_edges(Kernel *k, Graph *g, Value *net)
{
    Schema *edge;
    uint64_t i;
    put(&g->json, "{\"version\":1,\n\"target\":\"T1\",\n\"mode\":\"decode\",\n");
    put(&g->json, "\"sizes\":{\"peers\":%" PRIu64 ",\"edges\":%" PRIu64 ",\"generations\":%" PRIu64 ",\"messages\":%" PRIu64 "},\n\"edges\":[\n",
        g->peers, g->edges, g->generations, g->messages);
    if (g->edges > TOPOLOGY_BYTES) {
        refuse_json(&g->json, "bytes of topology.json", (uint64_t)TOPOLOGY_BYTES + 1, TOPOLOGY_BYTES);
        return;
    }
    edge = index_schema(k, natural(k, (unsigned)g->edges));
    for (i = 0; i < g->edges && g->json.no.why == NULL; i++) {
        refuel(k);
        put_joint(k, g, i, apply(k, net, element(k, edge, (unsigned)i)));
    }
    if (g->queues == UINT64_MAX)
        refuse_json(&g->json, "queues", UINT64_MAX, UINT64_MAX - 1);
}

/* The sizes of an entry are e, g and k, and those of `net` are n and e. A Scope
   has the last size first. The name is set before the values are read, because
   the checker can stop there. */
static int read_graph(Kernel *k, const Scope *entry, Graph *g, Refusal *no)
{
    static const Text net_name = {"net", 3}, peers = {"peers", 5};
    const Scope *sizes = NULL;
    const Global *net = use_of(k, "net", TOPOLOGY_HASH, &sizes);
    no->name = net_name;
    if (net == NULL || sizes->size != entry->outer->outer->size) {
        no->why = &not_net;
        return 0;
    }
    g->peers = sizes->outer->size;
    g->edges = sizes->size;
    g->generations = entry->outer->size;
    g->messages = entry->size;
    if (g->peers > PEERS) {
        *no = (Refusal){&ir_limit, peers, g->peers, PEERS};
        return 0;
    }
    put_edges(k, g, net->value);
    *no = g->json.no;
    return no->why == NULL;
}

/* The checker can stop here with its own fault. It has no place in the refusal,
   because the item and the start in the kernel are those of the last item.
   Without a graph the file needs no `net`. */
static int lower_file(Kernel *k, unsigned want, Graph *graph, Lowering *l, Refusal *no)
{
    Entries entries = {0};
    const Scope *sizes = NULL;
    if (setjmp(k->stop) != 0) {
        no->why = k->unit->file->error.fault;
        return 0;
    }
    return find_entries(k, want, &entries, &sizes, no) && (graph == NULL || read_graph(k, sizes, graph, no)) &&
           lower(l, &entries);
}

/* The name of a refusal can stand in the text of a file, which check_end frees.
   A name is not longer than its file. */
static void keep_name(Refusal *no)
{
    size_t len = no->name.len < sizeof refused_name ? no->name.len : sizeof refused_name;
    if (len > 0)
        memcpy(refused_name, no->name.data, len);
    no->name.data = refused_name;
    no->name.len = len;
}

/* A store that cannot be read is not a fault of the program. */
static Status status_of(const Refusal *no)
{
    return no->why == &store_io || no->why == &store_hot ? IO_FAULT : REFUSED;
}

/* The units stay until the next check, so the name and the path are good. */
static Status fault_of(Refusal *no)
{
    const Diagnostic *e = &file.error;
    *no = (Refusal){e->fault, e->def, 0, 0, e->at, e->path};
    return status_of(no);
}

static Status build_with(const char *store, const char *path, unsigned want, uint64_t cap, Graph *graph, Ir *out,
                         IrMemory *memory, Refusal *no)
{
    const Unit *unit, *root = NULL;
    Lowering *l;
    Kernel *k;
    Status status;
    int good;
    *no = (Refusal){0};
    memset(&file, 0, sizeof file);
    file.arena = arena;
    status = load_file(&file, source, path);
    file.store = store;
    if (status != ACCEPTED || !check_begin(&file)) {
        Status fault = fault_of(no);
        return status != ACCEPTED ? status : fault;
    }
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        root = unit;
    k = (Kernel *)root;
    k->unit = (Unit *)root;
    l = lowering_new(k, out, no);
    good = l != NULL && lower_file(k, want, graph, l, no);
    keep_name(no);
    status = l != NULL ? status_of(no) : IO_FAULT;
    lowering_free(l);
    check_end();
    return good && ir_check(out, cap, memory, no) ? ACCEPTED : status;
}

Status build_program(const char *store, const char *path, unsigned want, uint64_t cap, Ir *out, IrMemory *memory,
                     Refusal *no)
{
    return build_with(store, path, want, cap, NULL, out, memory, no);
}

static const char *const kinds[] = {"const", "state", "work", "in", "out"};

/* The order of the addresses: the kinds of section 6 of docs/IR.md, and in each
   kind the order of the program. */
static void put_objects(Json *j, const Ir *p)
{
    const IrObject *o;
    uint64_t row = 0;
    int kind;
    Ref r;
    for (kind = IR_CONST; kind <= IR_OUT; kind++)
        for (r = 1; (o = ir_get_object(p, r)) != NULL; r++) {
            if ((int)o->kind != kind)
                continue;
            put(j, "%s{\"name\":\"%s\",\"kind\":\"%s\",\"address\":%" PRIu64, before_row(row++), o->name, kinds[kind], o->address);
            put(j, ",\"len\":%" PRIu64 ",\"max\":%" PRIu64 ",\"bytes\":%" PRIu64 "}", o->len, o->max, o->len * ir_cell_bytes(o->max));
        }
}

/* The text after the last edge. All peers have one type, so they have one artifact. */
static void put_rest(Graph *g, const Ir *p, const IrMemory *m, uint64_t cap, const char *hash)
{
    Json *j = &g->json;
    uint64_t i;
    put(j, "],\n\"peers\":[\n");
    for (i = 0; i < g->peers; i++)
        put(j, "%s{\"peer\":%" PRIu64 ",\"artifact\":\"peer.wasm\",\"sha3\":\"%s\"}", before_row(i), i, hash);
    put(j, "],\n\"entries\":[\"begin\",\"ready\",\"send\",\"receive\"],\n\"memory\":{");
    for (i = 0; i < 5; i++)
        put(j, "\"%s\":%" PRIu64 ",", kinds[i], m->group[i]);
    put(j, "\"total\":%" PRIu64 ",\"cap\":%" PRIu64 "},\n\"queues\":%" PRIu64 ",\n\"objects\":[\n", m->end, cap, g->queues);
    put_objects(j, p);
    put(j, "]}\n");
}

/* Only digits. A number above 2^32 is not read to its end, so it cannot wrap. */
static int read_memory(const char *digits, uint64_t *n)
{
    *n = 0;
    if (*digits == '\0')
        return 0;
    for (; *digits >= '0' && *digits <= '9' && *n <= memory_most; digits++)
        *n = *n * 10 + (uint64_t)(*digits - '0');
    return *digits == '\0' && *n <= memory_most;
}

static int stop_save(Refusal *no, const Fault *why)
{
    no->why = why;
    return 0;
}

/* At the end of the folder readdir does not change errno. */
static int is_empty(const char *folder, Refusal *no)
{
    DIR *open = opendir(folder);
    const struct dirent *entry;
    int empty, unread;
    if (open == NULL)
        return stop_save(no, errno == ENOTDIR ? &not_empty : &cannot_save);
    do {
        errno = 0;
        entry = readdir(open);
    } while (entry != NULL && (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0));
    empty = entry == NULL;
    unread = empty && errno != 0;
    if (closedir(open) != 0 || unread)
        return stop_save(no, &cannot_save);
    return empty || stop_save(no, &not_empty);
}

/* A different writer can replace a file during the next write. */
static int still_here(const char *path, const struct stat *made)
{
    struct stat now;
    return lstat(path, &now) == 0 && now.st_dev == made->st_dev && now.st_ino == made->st_ino;
}

typedef struct {
    char path[FOLDER_BYTES + NAME_BYTES + 2];
    struct stat id;
    FILE *out;
    int held;
} Saved;

/* Move the name into a private folder before deciding what to remove.
   If a different file moved, restore it only if its name is still free.
   Otherwise leave it in the private folder and report incomplete cleanup. */
static int take_back(const char *folder, const Saved *file)
{
    char dir[FOLDER_BYTES + sizeof "/.rumor.XXXXXX"], moved[sizeof dir + NAME_BYTES];
    int clean = 0;
    snprintf(dir, sizeof dir, "%s/.rumor.XXXXXX", folder);
    if (!still_here(file->path, &file->id) || mkdtemp(dir) == NULL)
        return 0;
    snprintf(moved, sizeof moved, "%s%s", dir, strrchr(file->path, '/'));
    if (rename(file->path, moved) == 0) {
        if (still_here(moved, &file->id))
            clean = unlink(moved) == 0;
        else if (link(moved, file->path) == 0)
            unlink(moved);
    }
    return rmdir(dir) == 0 && clean;
}

/* Keep a descriptor for each file through cleanup, even after fclose,
   so the file number cannot be reused. */
static int save(const char *folder, const NewFile *files, size_t count, Refusal *no)
{
    struct stat directory;
    Saved saved[count];
    size_t done = 0, i;
    int made, good = 1, clean = 1;
    if (strlen(folder) > FOLDER_BYTES)
        return stop_save(no, &not_empty);
    made = mkdir(folder, 0777) == 0;
    if (!made && errno != EEXIST)
        return stop_save(no, &cannot_save);
    if (!made && !is_empty(folder, no))
        return 0;
    if (made && (lstat(folder, &directory) != 0 || !S_ISDIR(directory.st_mode)))
        return stop_save(no, &not_clean);
    while (good && done < count) {
        const NewFile *file = &files[done];
        Saved *s = &saved[done];
        snprintf(s->path, sizeof s->path, "%s/%s", folder, file->name);
        s->out = fopen(s->path, "wx");
        if (s->out == NULL)
            break;
        if (fstat(fileno(s->out), &s->id) != 0) {
            fclose(s->out);
            clean = 0;
            break;
        }
        done++;
        s->held = dup(fileno(s->out));
        good = s->held >= 0 && fwrite(file->data, 1, file->len, s->out) == file->len;
        if (s->held >= 0)
            good = fclose(s->out) == 0 && good;
    }
    good = good && done == count;
    for (i = 0; good && i < done; i++)
        good = still_here(saved[i].path, &saved[i].id);
    for (i = done; i > 0; i--) {
        Saved *s = &saved[i - 1];
        if (!good)
            clean = take_back(folder, s) && clean;
        if (s->held < 0)
            fclose(s->out);
        else if (close(s->held) != 0)
            clean = 0;
    }
    if (good)
        return clean || stop_save(no, &not_clean);
    if (made && clean)
        clean = still_here(folder, &directory) && rmdir(folder) == 0;
    return stop_save(no, clean ? &cannot_save : &not_clean);
}

/* A control byte of a path cannot make a second line. */
static void complain(const Refusal *no)
{
    const char *path;
    fprintf(stderr, "langc: %s: ", no->why->code);
    for (path = no->path; path != NULL && *path != '\0'; path++)
        fprintf(stderr, (unsigned char)*path < 32 || *path == 127 ? "\\u%04x" : "%c", (unsigned char)*path);
    if (no->path != NULL)
        fputs(": ", stderr);
    if (no->at.line != 0)
        fprintf(stderr, "%u:%u: ", no->at.line, no->at.col);
    if (no->name.len > 0)
        fprintf(stderr, "%.*s: ", (int)no->name.len, no->name.data);
    if (no->got != 0 || no->cap != 0)
        fprintf(stderr, "got %" PRIu64 ", limit %" PRIu64 ": ", no->got, no->cap);
    fprintf(stderr, "%s (%s)\n", no->why->message, no->why->hint);
}

/* All bytes are made before the first file. topology.json is the last file. */
static Status write_files(const Ir *p, const IrMemory *m, uint64_t cap, Graph *g, const char *folder, Refusal *no)
{
    Bytes wasm = {NULL, 0};
    char hash[HASH_LEN + 1];
    Sha3 s = {0};
    int saved = 0;
    if (!wasm_write(p, m, &wasm, no))
        return REFUSED;
    sha3_feed(&s, wasm.data, wasm.len);
    sha3_finish(&s, hash);
    put_rest(g, p, m, cap, hash);
    *no = g->json.no;
    if (no->why == NULL) {
        const NewFile files[] ={{"peer.wasm", wasm.data, wasm.len}, {"topology.json", topology, g->json.len}};
        saved = save(folder, files, sizeof files / sizeof files[0], no);
    }
    free(wasm.data);
    if (saved)
        return ACCEPTED;
    return no->why == &cannot_save || no->why == &not_clean ? IO_FAULT : REFUSED;
}

static Status build_files(const char *store, const char *path, uint64_t cap, const char *folder)
{
    Graph g = {0};
    Refusal no = {0};
    IrMemory m = {0};
    Ir *p = ir_new();
    Status status = IO_FAULT;
    if (p == NULL)
        no.why = &no_memory;
    else
        status = build_with(store, path, WANT_ALL, cap, &g, p, &m, &no);
    if (status == ACCEPTED)
        status = write_files(p, &m, cap, &g, folder, &no);
    if (status == ACCEPTED)
        printf("memory: const %" PRIu64 ", state %" PRIu64 ", work %" PRIu64 ", in %" PRIu64 ", out %" PRIu64 ", total %" PRIu64 ", cap %" PRIu64 "\nqueues of the host: %" PRIu64 "\n",
               m.group[IR_CONST], m.group[IR_STATE], m.group[IR_WORK], m.group[IR_IN], m.group[IR_OUT], m.end, cap, g.queues);
    else
        complain(&no);
    ir_free(p);
    return status;
}

Status build_command(int argc, char **argv, const char *store)
{
    uint64_t cap;
    if (argc == 6 && strcmp(argv[2], "--memory") == 0 && read_memory(argv[3], &cap))
        return build_files(store, argv[4], cap, argv[5]);
    fputs("usage: langc [--db DB] build --memory BYTES FILE FOLDER\n", stderr);
    return IO_FAULT;
}
