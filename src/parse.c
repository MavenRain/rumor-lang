/* The grammar of docs/SYNTAX.md by recursive descent with a depth limit. */
#include "syntax.h"

const Fault limit_size = {"LIMIT_SIZE", "the file has more than 1048576 bytes", "split the file and import the parts"};
const Fault limit_print = {"LIMIT_SIZE", "the canonical text has more than 1048576 bytes", "split the file and import the parts"};
const Fault limit_parts = {"LIMIT_SIZE", "the file has more than 65536 syntax parts", "split the file and import the parts"};

const Fault limit_depth = {"PARSE_DEPTH", "the term nests more than 128 levels", "move an inner term to its own def"};
static const Fault late_import = {"IMPORT_ORDER", "an import comes after another item", "move each import above the first def, law or contract"};
static const Fault topology_later = {"NOT_YET", "topology is a reserved word", "a topology is a value of type Topology; see std/graph.rumor"};
static const Fault peer_later = {"NOT_YET", "peer is a reserved word", "a peer is a value of type Peer; see std/peers.rumor"};
static const Fault prove_later = {"NOT_YET", "prove is a reserved word", "prove arrives in S13; see docs/PLAN.md"};

static const Fault want_item = {"PARSE_EXPECT", "expected an item", "start with import, def, law or contract"};
static const Fault want_source = {"PARSE_EXPECT", "expected an import source", "give a path string, a module name or a hash"};
static const Fault want_path = {"PARSE_EXPECT", "the import path is empty", "give the path of a .rumor file"};
static const Fault want_as = {"PARSE_EXPECT", "expected as", "write import #HASH as name"};
static const Fault want_name = {"PARSE_EXPECT", "expected a name", "give a name that is not a keyword and has no dot"};
static const Fault dotted_alias = {"DOTTED_ALIAS", "a dotted name starts with the name after an as", "choose a different name after as"};
static const Fault want_type = {"PARSE_EXPECT", "expected :", "give a type after the name"};
static const Fault want_family = {"PARSE_EXPECT", "expected Size", "write each size of a family as (NAME : Size)"};
static const Fault want_body = {"PARSE_EXPECT", "expected :=", "give a body after the type"};
static const Fault want_term = {"PARSE_EXPECT", "expected a term", "give a name, a literal or a term in parentheses"};
static const Fault want_number = {"PARSE_EXPECT", "expected a number", "write a decimal literal after Fin"};
static const Fault want_open = {"PARSE_EXPECT", "expected (", "open the parentheses"};
static const Fault want_close = {"PARSE_EXPECT", "expected )", "close the parentheses"};
static const Fault want_arrow = {"PARSE_EXPECT", "expected ->", "give the codomain after the binder"};
static const Fault want_fat = {"PARSE_EXPECT", "expected =>", "give the body after the binder"};
static const Fault want_cell = {"PARSE_EXPECT", "expected cell or cocell", "write quot (cell {name : type}) by monoid"};
static const Fault want_brace = {"PARSE_EXPECT", "expected {", "open the list of fields"};
static const Fault want_unbrace = {"PARSE_EXPECT", "expected , or }", "separate the fields with commas and close the list"};
static const Fault want_by = {"PARSE_EXPECT", "expected by", "give a monoid after the signature"};
static const Fault want_cofield = {"PARSE_EXPECT", "a cocell field needs an arrow type", "write name : A -> B"};
static const Fault want_in = {"PARSE_EXPECT", "expected in", "give the body of the let after its value"};
static const Fault want_faces = {"PARSE_EXPECT", "expected {", "open the list of faces; {} is the empty list"};
static const Fault want_unfaces = {"PARSE_EXPECT", "expected , or }", "separate the faces with commas and close the list"};
static const Fault want_dimension = {"PARSE_EXPECT", "expected a face dimension", "write a face as i = 0 => term"};
static const Fault want_equal = {"PARSE_EXPECT", "expected =", "give the end of the face after its dimension"};
static const Fault want_end = {"PARSE_EXPECT", "expected a face end", "write 0 or 1 after the ="};
static const Fault want_tube = {"PARSE_EXPECT", "expected =>", "give the tube after the end of the face"};
static const Fault want_size = {"PARSE_EXPECT", "expected a number", "write monoid SIZE UNIT {entries}"};
static const Fault want_entries = {"PARSE_EXPECT", "expected {", "open the list of entries; {} is the empty list"};
static const Fault want_entry = {"PARSE_EXPECT", "expected a number", "give the index of an element as a decimal literal"};
static const Fault want_answer = {"PARSE_EXPECT", "expected ->", "write an answer row as answer -> next"};
static const Fault want_unentries = {"PARSE_EXPECT", "expected , or }", "separate the entries with commas and close the list"};
static const Fault want_level = {"PARSE_EXPECT", "expected a level", "write a level before the type, as in trunc -1 A"};

typedef struct {
    Lexer lexer;
    Token token;
    unsigned end_line, depth;
    File *file;
    Comment **comment_end;
    Text def;
} Parser;

static Term *term(Parser *p);

/* A bad lookahead takes priority over a missing token at that position. */
static int fail_at(Parser *p, const Fault *fault, Position at)
{
    if (p->file->error.fault == NULL) {
        if (p->token.kind == BAD) {
            fault = p->token.fault;
            at = p->token.at;
        }
        p->file->error.fault = fault;
        p->file->error.def = p->def;
        p->file->error.at = at;
    }
    return 0;
}

/* A reserved word gives its own fault in every position. */
static int fail(Parser *p, const Fault *fault)
{
    switch (p->token.kind) {
    case TOPOLOGY: return fail_at(p, &topology_later, p->token.at);
    case PEER: return fail_at(p, &peer_later, p->token.at);
    case PROVE: return fail_at(p, &prove_later, p->token.at);
    default: return fail_at(p, fault, p->token.at);
    }
}

static Slot *slot(Parser *p)
{
    File *file = p->file;
    if (file->used == MAX_SLOTS) {
        fail_at(p, &limit_parts, p->token.at);
        return NULL;
    }
    return &file->arena[file->used++];
}

static Term *new_term(Parser *p, Form form, Position at)
{
    Slot *made = slot(p);
    if (made == NULL)
        return NULL;
    made->term.form = form;
    made->term.at = at;
    return &made->term;
}

/* Moves to the next token and keeps the comments before it. */
static int advance(Parser *p)
{
    p->end_line = p->token.at.line;
    p->token = lex(&p->lexer);
    while (p->token.kind == COMMENT) {
        Slot *made = slot(p);
        if (made == NULL)
            return 0;
        made->comment.token = p->token;
        *p->comment_end = &made->comment;
        p->comment_end = &made->comment.next;
        p->token = lex(&p->lexer);
    }
    /* Leave a bad token for the rule that needs it. The preceding token
       may have completed an item that must count towards parsed. */
    return 1;
}

static int expect(Parser *p, Kind kind, const Fault *fault)
{
    return p->token.kind == kind ? advance(p) : fail(p, fault);
}

static int take(Parser *p, Kind kind, const Fault *fault, Text *text)
{
    *text = p->token.text;
    return expect(p, kind, fault);
}

/* A token keeps its position for the faults of the checker. */
static int take_token(Parser *p, Kind kind, const Fault *fault, Token *token)
{
    *token = p->token;
    return expect(p, kind, fault);
}

/* True at "(", NAME, ":". Only a binder starts in this way. */
static int at_binder(const Parser *p)
{
    Lexer ahead = p->lexer;
    Kind wanted[2] = {NAME, COLON};
    int i;
    if (p->token.kind != LPAREN)
        return 0;
    for (i = 0; i < 2; i++) {
        Token token = lex(&ahead);
        while (token.kind == COMMENT)
            token = lex(&ahead);
        if (token.kind != wanted[i])
            return 0;
    }
    return 1;
}

static int starts_atom(Kind kind)
{
    switch (kind) {
    case NAME: case QUALIFIED: case NUMBER: case STRING: case HASH:
    case TYPE: case INTERVAL: case REFL: case LPAREN:
        return 1;
    default:
        return 0;
    }
}

static Term *atom(Parser *p)
{
    Term *made;
    if (!starts_atom(p->token.kind)) {
        fail(p, &want_term);
        return NULL;
    }
    if (p->token.kind == LPAREN) {
        if (!advance(p))
            return NULL;
        made = term(p);
        return made != NULL && expect(p, RPAREN, &want_close) ? made : NULL;
    }
    made = new_term(p, p->token.kind == TYPE ? UNIVERSE : ATOM, p->token.at);
    if (made == NULL)
        return NULL;
    if (made->form == UNIVERSE) {
        made->as.number.data = "0";
        made->as.number.len = 1;
    } else {
        made->as.atom = p->token;
    }
    return advance(p) ? made : NULL;
}

static Term *universe(Parser *p)
{
    Term *made = atom(p);
    if (made == NULL || p->token.kind != NUMBER)
        return made;
    return take(p, NUMBER, &want_number, &made->as.number) ? made : NULL;
}

/* The size is a numeral, a name, or a term in parentheses. The checker
   refuses a name that is not a size. */
static Term *finite(Parser *p)
{
    Term *made = new_term(p, FINITE, p->token.at);
    if (made == NULL || !advance(p))
        return NULL;
    if (p->token.kind != LPAREN && p->token.kind != NAME)
        return take(p, NUMBER, &want_number, &made->as.number) ? made : NULL;
    made->form = SIZED_FINITE;
    return (made->as.size = atom(p)) != NULL ? made : NULL;
}

static Term *path(Parser *p, Form form)
{
    Term *made = new_term(p, form, p->token.at);
    return made != NULL && advance(p)
        && (made->as.path.family = atom(p)) != NULL
        && (made->as.path.left = atom(p)) != NULL
        && (made->as.path.right = atom(p)) != NULL ? made : NULL;
}

static Term *interval(Parser *p, Form form)
{
    Term *made = new_term(p, form, p->token.at);
    return made != NULL && advance(p)
        && (made->as.pair.left = atom(p)) != NULL
        && (made->as.pair.right = atom(p)) != NULL ? made : NULL;
}

/* The point of a path at an index. */
static Term *use(Parser *p)
{
    Term *made = new_term(p, AT_TERM, p->token.at);
    return made != NULL && advance(p)
        && (made->as.use.path = atom(p)) != NULL
        && (made->as.use.index = atom(p)) != NULL ? made : NULL;
}

static Term *move(Parser *p)
{
    Term *made = new_term(p, TRANSPORT_TERM, p->token.at);
    return made != NULL && advance(p)
        && (made->as.move.family = atom(p)) != NULL
        && (made->as.move.from = atom(p)) != NULL
        && (made->as.move.to = atom(p)) != NULL
        && (made->as.move.value = atom(p)) != NULL ? made : NULL;
}

typedef enum { INDEX_ROW, ANSWER_ROW, QUERY_ROW, CHOICE_ROW } Row;

static TableEntry *entry(Parser *p, Row row)
{
    Slot *made = slot(p);
    int whole = 0;
    if (made == NULL)
        return NULL;
    switch (row) {
    case INDEX_ROW:
        whole = take_token(p, NUMBER, &want_entry, &made->entry.first);
        break;
    case ANSWER_ROW:
        whole = take_token(p, NUMBER, &want_entry, &made->entry.first)
            && expect(p, ARROW, &want_answer)
            && take_token(p, NUMBER, &want_entry, &made->entry.second);
        break;
    case QUERY_ROW:
        whole = take_token(p, NAME, &want_name, &made->entry.first)
            && (made->entry.arg = atom(p)) != NULL;
        break;
    case CHOICE_ROW:
        whole = (made->entry.arg = term(p)) != NULL;
        break;
    }
    return whole ? &made->entry : NULL;
}

static int entries(Parser *p, Row row, TableEntry **end)
{
    if (!expect(p, LBRACE, &want_entries))
        return 0;
    if (p->token.kind == RBRACE)
        return advance(p);
    for (;;) {
        *end = entry(p, row);
        if (*end == NULL)
            return 0;
        end = &(*end)->next;
        if (p->token.kind != COMMA)
            return expect(p, RBRACE, &want_unentries);
        if (!advance(p))
            return 0;
    }
}

static Field *field(Parser *p, Kind kind)
{
    Slot *made = slot(p);
    Position at;
    if (made == NULL || !take_token(p, NAME, &want_name, &made->field.name) || !expect(p, COLON, &want_type))
        return NULL;
    at = p->token.at;
    made->field.type = term(p);
    if (made->field.type == NULL)
        return NULL;
    if (kind == COCELL && made->field.type->form != FUNCTION && made->field.type->form != PI) {
        fail_at(p, &want_cofield, at);
        return NULL;
    }
    if (p->token.kind != ASSIGN)
        return &made->field;
    made->field.mapped = 1;
    if (!advance(p))
        return NULL;
    /* No term starts with "{". */
    if (kind == CELL && p->token.kind != LBRACE)
        return (made->field.image = term(p)) != NULL ? &made->field : NULL;
    return entries(p, kind == CELL ? INDEX_ROW : ANSWER_ROW, &made->field.rows) ? &made->field : NULL;
}

static int fields(Parser *p, Kind kind, Field **end)
{
    if (!expect(p, LBRACE, &want_brace))
        return 0;
    if (p->token.kind == RBRACE)
        return advance(p);
    for (;;) {
        *end = field(p, kind);
        if (*end == NULL)
            return 0;
        end = &(*end)->next;
        if (p->token.kind != COMMA)
            return expect(p, RBRACE, &want_unbrace);
        if (!advance(p))
            return 0;
    }
}

/* True at "(", "cell" or "(", "cocell". No term starts in this way. */
static int at_signature(const Parser *p)
{
    Lexer ahead = p->lexer;
    Token token;
    if (p->token.kind != LPAREN)
        return 0;
    token = lex(&ahead);
    while (token.kind == COMMENT)
        token = lex(&ahead);
    return token.kind == CELL || token.kind == COCELL;
}

/* A presentation, its quotient, or the quotient of a presentation term. */
static Term *quotient(Parser *p, Form form)
{
    Term *made = new_term(p, form, p->token.at);
    if (made == NULL || !advance(p))
        return NULL;
    if (form == QUOTIENT && starts_atom(p->token.kind) && !at_signature(p)) {
        made->as.quotient.presentation = atom(p);
        return made->as.quotient.presentation != NULL ? made : NULL;
    }
    if (!expect(p, LPAREN, &want_open))
        return NULL;
    made->as.quotient.kind = p->token.kind;
    if (p->token.kind != CELL && p->token.kind != COCELL) {
        fail(p, &want_cell);
        return NULL;
    }
    return advance(p) && fields(p, made->as.quotient.kind, &made->as.quotient.fields)
        && expect(p, RPAREN, &want_close) && expect(p, BY, &want_by)
        && (made->as.quotient.monoid = atom(p)) != NULL ? made : NULL;
}

static int is_dimension(Kind kind)
{
    return kind == NAME || kind == QUALIFIED || kind == NUMBER || kind == HASH;
}

static Face *face(Parser *p)
{
    Slot *made = slot(p);
    if (made == NULL)
        return NULL;
    if (!is_dimension(p->token.kind)) {
        fail(p, &want_dimension);
        return NULL;
    }
    made->face.dimension = p->token;
    if (!advance(p) || !expect(p, EQUAL, &want_equal))
        return NULL;
    made->face.end = p->token;
    return expect(p, NUMBER, &want_end) && expect(p, FAT_ARROW, &want_tube)
        && (made->face.tube = term(p)) != NULL ? &made->face : NULL;
}

static int faces(Parser *p, Face **end)
{
    if (!expect(p, LBRACE, &want_faces))
        return 0;
    if (p->token.kind == RBRACE)
        return advance(p);
    for (;;) {
        *end = face(p);
        if (*end == NULL)
            return 0;
        end = &(*end)->next;
        if (p->token.kind != COMMA)
            return expect(p, RBRACE, &want_unfaces);
        if (!advance(p))
            return 0;
    }
}

static Term *box(Parser *p)
{
    Term *made = new_term(p, HCOMP_TERM, p->token.at);
    return made != NULL && advance(p)
        && (made->as.box.type = atom(p)) != NULL
        && (made->as.box.base = atom(p)) != NULL
        && faces(p, &made->as.box.faces) ? made : NULL;
}

/* The depth bound is optional. */
static Term *monoid(Parser *p)
{
    Term *made = new_term(p, MONOID_TERM, p->token.at);
    return made != NULL && advance(p)
        && take_token(p, NUMBER, &want_size, &made->as.table.size)
        && take_token(p, NUMBER, &want_size, &made->as.table.unit)
        && (p->token.kind != NUMBER || take_token(p, NUMBER, &want_size, &made->as.table.depth))
        && entries(p, INDEX_ROW, &made->as.table.rows) ? made : NULL;
}

static Term *push(Parser *p)
{
    Term *made = new_term(p, PUSH_TERM, p->token.at);
    return made != NULL && advance(p)
        && take_token(p, NAME, &want_name, &made->as.operation.name)
        && (made->as.operation.arg = atom(p)) != NULL
        && (made->as.operation.target = atom(p)) != NULL ? made : NULL;
}

/* A list of queries to a behaviour, or a choice for each index. */
static Term *inspect(Parser *p, Form form, Row row)
{
    Term *made = new_term(p, form, p->token.at);
    return made != NULL && advance(p)
        && (made->as.operation.target = atom(p)) != NULL
        && entries(p, row, &made->as.operation.entries) ? made : NULL;
}

/* The lexer gives MINUS only before a digit. Level -0 is level 0. */
static Term *truncation(Parser *p)
{
    Term *made = new_term(p, TRUNC_TERM, p->token.at);
    int minus;
    if (made == NULL || !advance(p))
        return NULL;
    minus = p->token.kind == MINUS;
    if ((minus && !advance(p)) || !take(p, NUMBER, &want_level, &made->as.trunc.level))
        return NULL;
    made->as.trunc.negative = minus && made->as.trunc.level.data[0] != '0';
    return (made->as.trunc.type = atom(p)) != NULL ? made : NULL;
}

static Term *head(Parser *p)
{
    switch (p->token.kind) {
    case TYPE: return universe(p);
    case FIN: return finite(p);
    case PATH: return path(p, SIMPLE_PATH);
    case PATHP: return path(p, DEPENDENT_PATH);
    case MEET: return interval(p, MEET_TERM);
    case JOIN: return interval(p, JOIN_TERM);
    case QUOT: return quotient(p, QUOTIENT);
    case AT: return use(p);
    case TRANSPORT: return move(p);
    case HCOMP: return box(p);
    case MONOID: return monoid(p);
    case PRESENT: return quotient(p, PRESENT_TERM);
    case PUSH: return push(p);
    case OBSERVE: return inspect(p, OBSERVE_TERM, QUERY_ROW);
    case SELECT: return inspect(p, SELECT_TERM, CHOICE_ROW);
    case TRUNC: return truncation(p);
    default: return atom(p);
    }
}

/* An application in parentheses at the head joins the outer one. */
static Term *application(Parser *p)
{
    Term *first = head(p);
    Term *made = first;
    if (first == NULL || !starts_atom(p->token.kind))
        return first;
    if (first->form != APPLY) {
        made = new_term(p, APPLY, first->at);
        if (made == NULL)
            return NULL;
        made->as.app.head = first;
    }
    while (starts_atom(p->token.kind)) {
        Term *value = atom(p);
        Slot *link = value == NULL ? NULL : slot(p);
        if (link == NULL)
            return NULL;
        link->arg.term = value;
        if (made->as.app.last == NULL)
            made->as.app.first = &link->arg;
        else
            made->as.app.last->next = &link->arg;
        made->as.app.last = &link->arg;
    }
    return made;
}

/* A lambda, a line or a Pi: a binder, a separator and a body. Only a Pi
   has no keyword. */
static Term *binder(Parser *p, Form form)
{
    Term *made = new_term(p, form, p->token.at);
    if (made == NULL || (form != PI && !advance(p)))
        return NULL;
    return expect(p, LPAREN, &want_open)
        && take(p, NAME, &want_name, &made->as.binder.name)
        && expect(p, COLON, &want_type)
        && (made->as.binder.domain = term(p)) != NULL
        && expect(p, RPAREN, &want_close)
        && (form != PI ? expect(p, FAT_ARROW, &want_fat) : expect(p, ARROW, &want_arrow))
        && (made->as.binder.body = term(p)) != NULL ? made : NULL;
}

static Term *local(Parser *p)
{
    Term *made = new_term(p, LET_TERM, p->token.at);
    return made != NULL && advance(p)
        && take(p, NAME, &want_name, &made->as.local.name)
        && expect(p, COLON, &want_type)
        && (made->as.local.type = term(p)) != NULL
        && expect(p, ASSIGN, &want_body)
        && (made->as.local.value = term(p)) != NULL
        && expect(p, IN, &want_in)
        && (made->as.local.body = term(p)) != NULL ? made : NULL;
}

static Term *term_body(Parser *p)
{
    Term *left, *made;
    if (p->token.kind == FUN)
        return binder(p, LAMBDA);
    if (p->token.kind == LINE)
        return binder(p, LINE_TERM);
    if (p->token.kind == LET)
        return local(p);
    if (at_binder(p))
        return binder(p, PI);
    left = application(p);
    if (left == NULL || p->token.kind != ARROW)
        return left;
    made = new_term(p, FUNCTION, left->at);
    if (made == NULL || !advance(p))
        return NULL;
    made->as.pair.left = left;
    made->as.pair.right = term(p);
    return made->as.pair.right != NULL ? made : NULL;
}

static Term *term(Parser *p)
{
    Term *made;
    if (p->depth >= MAX_DEPTH) {
        fail_at(p, &limit_depth, p->token.at);
        return NULL;
    }
    p->depth++;
    made = term_body(p);
    p->depth--;
    return made;
}

/* The first word of the dotted name is the alias. */
static int starts_with(Text dotted, Text alias)
{
    Text first = {dotted.data, alias.len};
    return dotted.len > alias.len && dotted.data[alias.len] == '.' && same_text(first, alias);
}

/* The name of an item can have points. An `as` name is an item too, but a
   later slice can give ALIAS.ITEM a meaning, so one file does not have both.
   The imports come first in the list of items. */
static int item_name(Parser *p, Text *name)
{
    const Item *each = p->file->items;
    for (; each != NULL && each->start.kind == IMPORT; each = each->next)
        if (p->token.kind == QUALIFIED && starts_with(p->token.text, each->name))
            return fail(p, &dotted_alias);
    return take(p, p->token.kind == QUALIFIED ? QUALIFIED : NAME, &want_name, name);
}

static int alias_name(Parser *p, Text *name)
{
    const Item *each = p->file->items;
    const Selection *selected;
    for (; each != NULL && p->token.kind == NAME; each = each->next)
        for (selected = each->as.import.names; selected != NULL; selected = selected->next)
            if (starts_with(selected->name, p->token.text))
                return fail(p, &dotted_alias);
    return take(p, NAME, &want_name, name);
}

static int selection(Parser *p, Selection **end)
{
    do {
        Slot *made;
        if (!advance(p))
            return 0;
        made = slot(p);
        if (made == NULL)
            return 0;
        made->selection.at = p->token.at;
        if (!item_name(p, &made->selection.name))
            return 0;
        *end = &made->selection;
        end = &made->selection.next;
    } while (p->token.kind == COMMA);
    return expect(p, RPAREN, &want_close);
}

static int import(Parser *p, Item *item)
{
    if (!advance(p))
        return 0;
    item->as.import.source = p->token;
    switch (p->token.kind) {
    case NAME: case QUALIFIED:
        return advance(p);
    case HASH:
        return advance(p) && expect(p, AS, &want_as) && alias_name(p, &item->name);
    case STRING:
        if (p->token.text.len == 2)
            return fail(p, &want_path);
        return advance(p) && (p->token.kind != LPAREN || selection(p, &item->as.import.names));
    default:
        return fail(p, &want_source);
    }
}

/* The sizes of a family. The printer goes one level down for each of them. */
static int sizes(Parser *p, Selection **end)
{
    static const Text size = {"Size", 4};
    while (p->token.kind == LPAREN) {
        Slot *made;
        if (p->depth >= MAX_DEPTH)
            return fail(p, &limit_depth);
        p->depth++;
        made = slot(p);
        if (made == NULL || !advance(p))
            return 0;
        made->selection.at = p->token.at;
        if (!take(p, NAME, &want_name, &made->selection.name) || !expect(p, COLON, &want_type))
            return 0;
        if (p->token.kind != NAME || !same_text(p->token.text, size))
            return fail(p, &want_family);
        if (!advance(p) || !expect(p, RPAREN, &want_close))
            return 0;
        *end = &made->selection;
        end = &made->selection.next;
    }
    return 1;
}

static int declaration(Parser *p, Item *item)
{
    unsigned depth = p->depth;
    int ok;
    if (!advance(p))
        return 0;
    if (p->token.kind == NAME || p->token.kind == QUALIFIED)
        p->def = p->token.text;
    ok = item_name(p, &item->name)
        && (item->start.kind == CONTRACT || sizes(p, &item->as.decl.sizes))
        && expect(p, COLON, &want_type)
        && (item->as.decl.type = term(p)) != NULL
        && expect(p, ASSIGN, &want_body)
        && (item->as.decl.body = term(p)) != NULL;
    p->depth = depth;
    return ok;
}

static int item(Parser *p, int *declared, Item **made)
{
    Slot *place;
    Kind kind = p->token.kind;
    p->def.len = 0;
    if (kind == IMPORT && *declared)
        return fail(p, &late_import);
    if (kind != IMPORT && kind != DEF && kind != LAW && kind != CONTRACT)
        return fail(p, &want_item);
    place = slot(p);
    if (place == NULL)
        return 0;
    place->item.start = p->token;
    if (!(kind == IMPORT ? import(p, &place->item) : declaration(p, &place->item)))
        return 0;
    *declared = kind != IMPORT;
    place->item.end_line = p->end_line;
    *made = &place->item;
    return 1;
}

int parse_file(File *file)
{
    Parser p = {{{"", 0}, 0, {1, 1}}, {END, {1, 1}, {"", 0}, NULL}, 0, 0, NULL, NULL, {"", 0}};
    Item **end = &file->items;
    int declared = 0;
    p.lexer = lexer_of(file->source);
    p.file = file;
    p.comment_end = &file->comments;
    if (!advance(&p))
        return 0;
    while (p.token.kind != END) {
        if (!item(&p, &declared, end))
            return 0;
        end = &(*end)->next;
        file->parsed++;
    }
    return 1;
}
