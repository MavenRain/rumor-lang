/* Test code: the text of an IR program to its data. A number above 64 bits
   becomes the highest 64-bit number, so no number is cut. */
#include <string.h>
#include "ir_read.h"

enum { NAMED = 70000, NAME_BYTES = 64 };

typedef struct {
    Text name;
    Ref local;
} Local;

typedef struct {
    Text text, word;
    size_t pos;
    int bad;
    Ir *p;
    unsigned count;
    int refused; /* an object or a cell has a refusal: the rest is not read */
} Reader;

static Local locals[NAMED];
static Ref listed[NAMED];

static int is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

/* The next word is a name, a number, := or ==, or one other byte. At the end
   of the text it is empty. */
static void advance(Reader *r)
{
    const char *s = r->text.data;
    size_t from, to;
    while (r->pos < r->text.len && (s[r->pos] == ' ' || s[r->pos] == '\n'))
        r->pos++;
    from = to = r->pos;
    while (to < r->text.len && (is_letter(s[to]) || is_digit(s[to])))
        to++;
    if (to == from && to < r->text.len)
        to += to + 1 < r->text.len && s[to + 1] == '=' && (s[to] == ':' || s[to] == '=') ? 2 : 1;
    r->word = (Text){s + from, to - from};
    r->pos = to;
}

static int same(Text word, const char *text)
{
    return word.len == strlen(text) && memcmp(word.data, text, word.len) == 0;
}

static int take(Reader *r, const char *text)
{
    if (!same(r->word, text))
        return 0;
    advance(r);
    return 1;
}

static void need(Reader *r, const char *text)
{
    if (!take(r, text))
        r->bad = 1;
}

static Text name(Reader *r)
{
    Text word = r->word;
    if (word.len == 0 || !is_letter(word.data[0]))
        r->bad = 1;
    advance(r);
    return word;
}

static uint64_t number(Reader *r)
{
    uint64_t n = 0;
    size_t i;
    if (r->word.len == 0)
        r->bad = 1;
    for (i = 0; i < r->word.len; i++) {
        unsigned digit = (unsigned)(r->word.data[i] - '0');
        if (!is_digit(r->word.data[i])) {
            r->bad = 1;
            return 0;
        }
        n = n > (UINT64_MAX - digit) / 10 ? UINT64_MAX : n * 10 + digit;
    }
    advance(r);
    return n;
}

static const char *copied(Reader *r, Text word, char *out)
{
    size_t len = word.len < NAME_BYTES ? word.len : 0;
    if (len == 0)
        r->bad = 1;
    memcpy(out, word.data, len);
    out[len] = '\0';
    return out;
}

/* Two objects with one name: this is the first one. ir_check refuses them. */
static Ref object_named(Reader *r, Text word)
{
    const IrObject *o;
    Ref i;
    for (i = 1; (o = ir_get_object(r->p, i)) != NULL; i++)
        if (same(word, o->name))
            return i;
    r->bad = 1;
    return 0;
}

/* The place of a function or an entry in the text, also below this place. */
static Ref body_named(Reader *r, Text word)
{
    Reader ahead = *r;
    Ref i = 0;
    ahead.pos = 0;
    for (advance(&ahead); ahead.word.len != 0; advance(&ahead))
        if (same(ahead.word, "fun") || same(ahead.word, "entry")) {
            i++;
            advance(&ahead);
            if (ahead.word.len == word.len && memcmp(ahead.word.data, word.data, word.len) == 0)
                return i;
        }
    r->bad = 1;
    return 0;
}

/* One name in one body is one local, also if the text defines it two times or
   not at all. */
static Ref local_named(Reader *r, Text word)
{
    unsigned i;
    for (i = 0; i < r->count; i++)
        if (locals[i].name.len == word.len && memcmp(locals[i].name.data, word.data, word.len) == 0)
            return locals[i].local;
    if (r->count == NAMED) {
        r->bad = 1;
        return 0;
    }
    locals[r->count] = (Local){word, ir_local(r->p)};
    return locals[r->count++].local;
}

static Ref expression(Reader *r);

static Ref atom(Reader *r)
{
    Text word;
    Ref e;
    if (take(r, "(")) {
        e = expression(r);
        need(r, ")");
        return e;
    }
    if (r->word.len != 0 && is_digit(r->word.data[0]))
        return ir_expression(r->p, IR_NUMBER, number(r), 0, 0, 0);
    word = name(r);
    if (r->bad)
        return 0;
    if (!take(r, "["))
        return ir_expression(r->p, IR_LOCAL, 0, local_named(r, word), 0, 0);
    e = expression(r);
    need(r, "]");
    return ir_expression(r->p, IR_LOAD, 0, object_named(r, word), e, 0);
}

static Ref product(Reader *r)
{
    Ref e = atom(r);
    while (!r->bad && (same(r->word, "*") || same(r->word, "%")))
        if (take(r, "*")) {
            Ref right = atom(r);
            e = ir_expression(r->p, IR_MUL, 0, 0, e, right);
        } else {
            advance(r);
            e = ir_expression(r->p, IR_REM, number(r), 0, e, 0);
        }
    return e;
}

/* The left side of a minus is one constant. After a refusal there is no left
   side to look at. */
static Ref sum(Reader *r)
{
    Ref e = product(r), right;
    while (!r->bad && (same(r->word, "+") || same(r->word, "-"))) {
        const IrExpression *left = ir_get_expression(r->p, e);
        int plus = take(r, "+");
        if (!plus) {
            advance(r);
            r->bad = left != NULL && left->op != IR_NUMBER;
        }
        right = product(r);
        e = plus ? ir_expression(r->p, IR_ADD, 0, 0, e, right) : ir_expression(r->p, IR_FROM, left != NULL ? left->number : 0, 0, right, 0);
    }
    return e;
}

static Ref expression(Reader *r)
{
    Ref e = sum(r);
    while (!r->bad && take(r, "==")) {
        Ref right = sum(r);
        e = ir_expression(r->p, IR_SAME, 0, 0, e, right);
    }
    return e;
}

static Ref block(Reader *r);

static Ref statement(Reader *r)
{
    IrStatement s = {IR_STORE, 0, 0, 0, 0, 0, 0, 0};
    Text word;
    if (take(r, "let")) {
        s.step = IR_LET;
        word = name(r);
        need(r, "=");
        s.value = expression(r);
        s.name = local_named(r, word);
    } else if (take(r, "if")) {
        s.step = IR_IF;
        s.value = expression(r);
        s.first = block(r);
        need(r, "else");
        s.second = block(r);
    } else if (take(r, "for")) {
        s.step = IR_FOR;
        s.name = local_named(r, name(r));
        need(r, "<");
        s.turns = number(r);
        s.first = block(r);
    } else if (take(r, "call")) {
        s.step = IR_CALL;
        s.name = body_named(r, name(r));
    } else {
        s.name = object_named(r, name(r));
        need(r, "[");
        s.index = expression(r);
        need(r, "]");
        need(r, ":=");
        s.value = expression(r);
    }
    return r->bad ? 0 : ir_statement(r->p, s);
}

static Ref block(Reader *r)
{
    Ref first = 0, last = 0;
    need(r, "{");
    while (!r->bad && !same(r->word, "}")) {
        Ref s = statement(r);
        if (last == 0)
            first = s;
        else
            ir_after(r->p, last, s);
        last = s;
    }
    need(r, "}");
    return first;
}

static IrList names(Reader *r)
{
    uint32_t count = 0;
    need(r, "(");
    while (!r->bad && !same(r->word, ")") && count < NAMED)
        listed[count++] = object_named(r, name(r));
    need(r, ")");
    return ir_names(r->p, listed, count);
}

static void body(Reader *r, int entry)
{
    char text[NAME_BYTES];
    const char *called = copied(r, name(r), text);
    IrBody b;
    memset(&b, 0, sizeof b);
    b.entry = entry;
    r->count = 0;
    if (strlen(called) > IR_NAME) {
        r->bad = 1;
        return;
    }
    strcpy(b.name, called);
    if (entry) {
        need(r, "tests");
        b.tests = names(r);
    } else {
        b.arguments = names(r);
        b.results = names(r);
    }
    b.first = block(r);
    ir_body(r->p, b);
}

static void object(Reader *r, IrKind kind)
{
    char text[NAME_BYTES];
    const char *called = copied(r, name(r), text);
    uint64_t len = number(r), max = number(r);
    Ref o = ir_object(r->p, kind, called, len, max);
    r->refused = o == 0;
    if (kind != IR_CONST)
        return;
    need(r, "{");
    while (!r->bad && !same(r->word, "}"))
        r->refused |= ir_cell(r->p, o, number(r)) == 0;
    need(r, "}");
}

int ir_read(Text text, Ir *p)
{
    static const char *const kinds[] = {"const", "state", "work", "in", "out"};
    Reader r = {text, {"", 0}, 0, 0, p, 0, 0};
    advance(&r);
    while (!r.bad && !r.refused && r.word.len != 0) {
        unsigned kind = 0;
        while (kind < 5 && !same(r.word, kinds[kind]))
            kind++;
        if (kind < 5) {
            advance(&r);
            object(&r, (IrKind)kind);
        } else if (take(&r, "fun")) {
            body(&r, 0);
        } else {
            need(&r, "entry");
            body(&r, 1);
        }
    }
    return !r.bad;
}
