/* The tokens of docs/SYNTAX.md. Each call gives one token or one fault. */
#include <string.h>
#include "syntax.h"

static const Fault bad_byte = {"LEX_CHAR", "unexpected byte", "use the ASCII tokens in docs/SYNTAX.md"};
static const Fault bad_number = {"LEX_CHAR", "a number runs into a name", "put a space after the number"};
static const Fault open_string = {"LEX_STRING", "the string does not end on its line", "close the string with a double quote"};
static const Fault bad_escape = {"LEX_STRING", "unknown escape", "use \\\" \\\\ \\n \\r or \\t"};
static const Fault bad_text = {"LEX_STRING", "a string holds only printable ASCII", "use an escape or remove the byte"};
static const Fault bad_hash = {"LEX_HASH", "a hash has exactly 64 hex digits", "write # and the full SHA3-256 hash"};
static const Fault long_name = {"LIMIT_SIZE", "the name has more than 255 bytes", "use a shorter name"};

static const struct { const char *word; Kind kind; } keywords[] = {
    {"import", IMPORT}, {"as", AS}, {"def", DEF}, {"law", LAW},
    {"contract", CONTRACT}, {"topology", TOPOLOGY}, {"peer", PEER},
    {"prove", PROVE}, {"fun", FUN}, {"Type", TYPE}, {"Fin", FIN},
    {"Path", PATH}, {"PathP", PATHP}, {"I", INTERVAL}, {"meet", MEET},
    {"join", JOIN}, {"refl", REFL}, {"quot", QUOT}, {"cell", CELL},
    {"cocell", COCELL}, {"by", BY}, {"let", LET}, {"in", IN},
    {"line", LINE}, {"at", AT}, {"transport", TRANSPORT}, {"hcomp", HCOMP},
    {"monoid", MONOID}, {"present", PRESENT}, {"push", PUSH},
    {"observe", OBSERVE}, {"select", SELECT}, {"trunc", TRUNC}
};

static int is_digit(int c)
{
    return c >= '0' && c <= '9';
}

static int is_start(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int is_word(int c)
{
    return is_start(c) || is_digit(c) || c == '\'';
}

static int is_hex(int c)
{
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int is_printable(int c)
{
    return c >= ' ' && c <= '~';
}

Lexer lexer_of(Text source)
{
    Lexer lexer = {source, 0, {1, 1}};
    return lexer;
}

/* The byte at an offset from the position, or -1 after the end. */
static int peek(const Lexer *lexer, size_t offset)
{
    size_t left = lexer->source.len - lexer->pos;
    return offset < left ? (unsigned char)lexer->source.data[lexer->pos + offset] : -1;
}

static void step(Lexer *lexer)
{
    int line_break = peek(lexer, 0) == '\n';
    lexer->at.col = line_break ? 1 : lexer->at.col + 1;
    lexer->at.line += line_break;
    lexer->pos++;
}

static Token bad(Position at, const Fault *fault)
{
    Token token = {BAD, {0, 0}, {"", 0}, NULL};
    token.at = at;
    token.fault = fault;
    return token;
}

/* The token from start up to the position of the lexer. */
static Token token_from(const Lexer *start, const Lexer *end, Kind kind)
{
    Token token = {BAD, {0, 0}, {"", 0}, NULL};
    token.kind = kind;
    token.at = start->at;
    token.text.data = start->source.data + start->pos;
    token.text.len = end->pos - start->pos;
    return token;
}

static Token lex_comment(Lexer *lexer)
{
    Lexer start = *lexer;
    Token token;
    int c = peek(lexer, 0);
    while (is_printable(c) || c == '\t') {
        step(lexer);
        c = peek(lexer, 0);
    }
    token = token_from(&start, lexer, COMMENT);
    if (c == '\r' && (peek(lexer, 1) == '\n' || peek(lexer, 1) == -1)) {
        step(lexer);
        c = peek(lexer, 0);
    }
    if (c != '\n' && c != -1)
        return bad(lexer->at, &bad_byte);
    while (token.text.data[token.text.len - 1] == ' ' || token.text.data[token.text.len - 1] == '\t')
        token.text.len--;
    return token;
}

static Token lex_name(Lexer *lexer)
{
    Lexer start = *lexer;
    Token token;
    Kind kind = NAME;
    size_t i;
    while (is_word(peek(lexer, 0)) || (peek(lexer, 0) == '.' && is_start(peek(lexer, 1)))) {
        kind = peek(lexer, 0) == '.' ? QUALIFIED : kind;
        step(lexer);
    }
    token = token_from(&start, lexer, kind);
    if (token.text.len > MAX_NAME)
        return bad(start.at, &long_name);
    for (i = 0; i < sizeof keywords / sizeof keywords[0]; i++)
        if (strlen(keywords[i].word) == token.text.len && memcmp(keywords[i].word, token.text.data, token.text.len) == 0)
            token.kind = keywords[i].kind;
    return token;
}

/* The text of a number has no leading zeros. */
static Token lex_number(Lexer *lexer)
{
    Lexer start = *lexer;
    Token token;
    while (is_digit(peek(lexer, 0)))
        step(lexer);
    if (is_word(peek(lexer, 0)))
        return bad(lexer->at, &bad_number);
    token = token_from(&start, lexer, NUMBER);
    while (token.text.len > 1 && token.text.data[0] == '0') {
        token.text.data++;
        token.text.len--;
    }
    return token;
}

static Token lex_string(Lexer *lexer)
{
    Lexer start = *lexer;
    int c;
    step(lexer);
    for (c = peek(lexer, 0); c != '"'; c = peek(lexer, 0)) {
        if (c == -1 || c == '\n' || c == '\r')
            return bad(start.at, &open_string);
        if (!is_printable(c))
            return bad(lexer->at, &bad_text);
        if (c == '\\') {
            int next = peek(lexer, 1);
            if (next != '"' && next != '\\' && next != 'n' && next != 'r' && next != 't')
                return bad(lexer->at, &bad_escape);
            step(lexer);
        }
        step(lexer);
    }
    step(lexer);
    return token_from(&start, lexer, STRING);
}

static Token lex_hash(Lexer *lexer)
{
    Lexer start = *lexer;
    step(lexer);
    while (is_hex(peek(lexer, 0)))
        step(lexer);
    return (lexer->pos - start.pos != 65 || is_word(peek(lexer, 0)))
        ? bad(start.at, &bad_hash)
        : token_from(&start, lexer, HASH);
}

static Token lex_symbol(Lexer *lexer, Kind kind, int bytes)
{
    Lexer start = *lexer;
    step(lexer);
    if (bytes == 2)
        step(lexer);
    return token_from(&start, lexer, kind);
}

Token lex(Lexer *lexer)
{
    int c = peek(lexer, 0);
    int next;
    while (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        step(lexer);
        c = peek(lexer, 0);
    }
    next = peek(lexer, 1);
    if (c == -1)
        return token_from(lexer, lexer, END);
    if (is_start(c))
        return lex_name(lexer);
    if (is_digit(c))
        return lex_number(lexer);
    switch (c) {
    case '"': return lex_string(lexer);
    case '#': return lex_hash(lexer);
    case '(': return lex_symbol(lexer, LPAREN, 1);
    case ')': return lex_symbol(lexer, RPAREN, 1);
    case '{': return lex_symbol(lexer, LBRACE, 1);
    case '}': return lex_symbol(lexer, RBRACE, 1);
    case ',': return lex_symbol(lexer, COMMA, 1);
    case ':': return next == '=' ? lex_symbol(lexer, ASSIGN, 2) : lex_symbol(lexer, COLON, 1);
    case '-':
        if (next == '-')
            return lex_comment(lexer);
        if (is_digit(next))
            return lex_symbol(lexer, MINUS, 1);
        return next == '>' ? lex_symbol(lexer, ARROW, 2) : bad(lexer->at, &bad_byte);
    case '=': return next == '>' ? lex_symbol(lexer, FAT_ARROW, 2) : lex_symbol(lexer, EQUAL, 1);
    default: return bad(lexer->at, &bad_byte);
    }
}
