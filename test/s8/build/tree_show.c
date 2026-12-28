/* Prints the tree of an item, or the list of its definitions. Arguments: before,
   after or list, then FILE, NAME and the sizes of NAME.
   One node is on each line, with 2 spaces for each level. A name has the number
   of the line order in which the text binds it, and v0 is a name that the text
   does not bind. A mark ` *` is for `open`, only in the text of `before`. */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "build/tree.h"
#include "load.h"

enum { SIZES = 8, BOUND = 4096 };

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;
static Reached list;
static unsigned names[BOUND], bound;

static unsigned printed(unsigned name)
{
    unsigned i = bound;
    while (i > 0 && names[i - 1] != name)
        i--;
    return i;
}

static unsigned bind(unsigned name)
{
    if (bound == BOUND) {
        fputs("tree_show: too many names\n", stderr);
        exit(2);
    }
    names[bound] = name;
    return ++bound;
}

static void show_sizes(const Scope *s)
{
    if (s != NULL) {
        show_sizes(s->outer);
        printf(" %llu", (unsigned long long)s->size);
    }
}

static void show_text(Text text)
{
    printf("%.*s", (int)text.len, text.data);
}

static void show_node(const Tree *t)
{
    switch (t->kind) {
    case TREE_NAME: printf("v%u", printed(t->name)); break;
    case TREE_USE: printf("use "); show_text(t->item->name); show_sizes(t->sizes); break;
    case TREE_FUN: printf("fun v%u", bind(t->name)); break;
    case TREE_APPLY: printf("apply"); break;
    case TREE_LET: printf("let v%u", bind(t->name)); break;
    case TREE_BUILTIN: show_text(t->text); break;
    case TREE_SELECT: printf("select"); break;
    case TREE_NUMBER: show_text(t->text); break;
    case TREE_CLOSED: printf("closed"); break;
    }
}

static void show(const Tree *t, int depth, int marks)
{
    const Tree *part;
    printf("%*s", 2 * depth, "");
    show_node(t);
    printf("%s\n", marks && t->open ? " *" : "");
    for (part = t->first; part != NULL; part = part->next)
        show(part, depth + 1, marks);
}

/* The sizes of a family as numerals, as `langc eval` reads them. */
static const Expansion *expand(Kernel *k, const Global *g, int count, char **sizes)
{
    static Term terms[SIZES];
    static Arg args[SIZES];
    Arg *rest = count > 0 ? args : NULL;
    Token name = {0};
    int i;
    for (i = 0; i < count; i++) {
        terms[i].form = ATOM;
        terms[i].as.atom = size_numeral(k, k->start, strtoull(sizes[i], NULL, 10));
        args[i].term = &terms[i];
        args[i].next = i + 1 < count ? &args[i + 1] : NULL;
    }
    return family_use(k, NULL, name, g, &rest);
}

static int refused(const Refusal *no)
{
    fprintf(stderr, "%s %.*s %llu %llu\n", no->why != NULL ? no->why->code : "no reason", (int)no->name.len,
        no->name.data != NULL ? no->name.data : "", (unsigned long long)no->got, (unsigned long long)no->cap);
    return 1;
}

static int show_item(Kernel *k, char *mode, const Global *g, const Scope *sizes)
{
    Refusal no = {0};
    Trees *t = trees_new(k, &no);
    int after = strcmp(mode, "after") == 0;
    int good = t != NULL;
    Tree *tree = NULL;
    unsigned i;
    if (good && strcmp(mode, "before") != 0)
        good = reached_items(t, g, &list);
    if (good && strcmp(mode, "list") != 0) {
        tree = tree_of(t, g, sizes);
        if (tree != NULL && after && !unfold(t, &tree, 1, &list, NULL))
            tree = NULL;
        good = tree != NULL;
    }
    if (tree != NULL)
        show(tree, 0, !after);
    for (i = 0; good && tree == NULL && i < list.count; i++) {
        show_text(list.item[i]->name);
        printf("\n");
    }
    if (good && after)
        fprintf(stderr, ", nodes %u of %u", t->count, (unsigned)TREE_NODES);
    trees_free(t);
    return good ? 0 : refused(&no);
}

int main(int argc, char **argv)
{
    const Unit *unit, *root = NULL;
    const Global *g;
    const Scope *sizes = NULL;
    Kernel *k;
    int status;
    if (argc < 4 || argc > 4 + SIZES) {
        fputs("usage: tree_show before|after|list FILE NAME SIZE...\n", stderr);
        return 2;
    }
    file.arena = arena;
    if (load_file(&file, source, argv[2]) != ACCEPTED || !check_begin(&file)) {
        fprintf(stderr, "refused %s %u:%u\n", file.error.fault->code, file.error.at.line, file.error.at.col);
        return 1;
    }
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        root = unit;
    k = (Kernel *)root;
    k->unit = (Unit *)root;
    if (setjmp(k->stop) != 0) {
        const Diagnostic *e = &k->unit->file->error;
        fprintf(stderr, "refused later %s %u:%u\n", e->fault->code, e->at.line, e->at.col);
        check_end();
        return 1;
    }
    refuel(k);
    g = visible_global(k, (Text){argv[3], strlen(argv[3])});
    if (g == NULL) {
        fprintf(stderr, "no item %s\n", argv[3]);
        check_end();
        return 1;
    }
    fprintf(stderr, "expansions after the check %u", k->expanded);
    if (g->family != 0)
        sizes = expand(k, g, argc - 4, argv + 4)->sizes;
    status = show_item(k, argv[1], g, sizes);
    fprintf(stderr, ", after the tree %u\n", k->expanded);
    check_end();
    return status;
}
