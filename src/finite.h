#ifndef RUMOR_FINITE_H
#define RUMOR_FINITE_H

#include <stdint.h>
#include "kernel.h"

/* The rank of an element is its number, from 0. A table needs a type
   with at most ALPHABET_BOUND elements. A vector has at most LENGTH_BOUND
   elements in a row, LEAF_BOUND numbers in all and NEST_BOUND rows in rows. A
   number has at most PART_BOUND parts, and a part has at most DEGREE_BOUND
   atoms. */
enum {
    ALPHABET_BOUND = 64,
    DIGIT_BOUND = 128,
    TABLE_BOUND = 16,
    QUERY_BOUND = 16,
    CAPACITY_BOUND = 65535,
    FINITE_BYTES = 8388608,
    SCALE_BOUND = 61,
    LENGTH_BOUND = 4096,
    LEAF_BOUND = 16384,
    NEST_BOUND = 4,
    PART_BOUND = 64,
    DEGREE_BOUND = 8
};

/* The largest size, 2^62 - 1. An enum constant is an int, so it cannot have
   this value. */
#define SIZE_BOUND 4611686018427387903u

/* The size of a finite type. Digits have no zero in front, so equal
   numbers have equal text. The other forms have parts and no digits.
   SERIES a b is 1 + a + ... + a^b, the lists of at most b elements.
   CHOICES a b is the sum of C(a, k) * b^k for k from 0 to last, the maps with
   at most last keys. Only CHOICES has a last. OPAQUE is not a number. It has
   no parts, and it is the size of each type that holds a BOX. */
typedef enum { DECIMAL, PLUS, TIMES, CHOICES, SERIES, OPAQUE } CountForm;

struct Count {
    CountForm form;
    unsigned last;
    Text digits;
    Count *a, *b;
};

/* A checked table has 1 to TABLE_BOUND elements. The product of x and y
   is at x * size + y. The depth is the length of the longest query. A
   twisted monoid has a base and no table. Its elements are pairs. The other
   two are monoids by rule: they have no size, no unit, no depth and no table.
   M_GRID has the numbers n / 2^exponent, and its product is the sum. M_POWER
   has length copies of its base, which is a monoid by rule. finite_space
   gives zeros, so M_TABLE must stay the first form. The bits hold a
   MonoidForm, SCALE_BOUND and LENGTH_BOUND. They are in one word, because
   FINITE_BYTES counts each byte of a monoid. M_MOD is also a monoid by rule. It
   has the numbers modulo an odd prime, which is in size, and its product is
   the sum. */
typedef enum { M_TABLE, M_TWIST, M_GRID, M_POWER, M_MOD } MonoidForm;

struct Monoid {
    unsigned form : 3, exponent : 6, length : 13;
    unsigned size, unit, depth;
    unsigned char *table;
    Monoid *base;
};

/* The description of a finite type. Only F_QUOT applied to a
   presentation is a type. An element of an INDEXED or a CARRIER type is
   an L_NUMBER with a rank below the count. Only a CARRIER has a monoid. A
   PRODUCT has the types of the two parts, and its elements are pairs.
   CELLS has a monoid, fields and labels. Its elements are F_WRAP of an
   image, and labels gives the image for each rank. The states of COCELLS
   are the elements of the monoid. Its elements are L_NUMBER with the first
   state of a class. representative gives that state for each state, and
   labels gives it for each rank. SINGLE has the element 0. LOGICAL has
   false, which is 0, and true, which is 1. OPTIONAL has a type, and TAGGED
   has two. Their elements are F_NONE, F_SOME, F_LEFT and F_RIGHT. WORDS has
   the lists of at most bound elements of a type: F_NIL and F_CONS. MAPPING
   has the maps from a to b with at most bound keys: F_BLANK and F_PUT. SUBSET
   has the sets of at most bound elements of a: F_VOID, F_ONLY and F_UNION.
   Each of these two has one more element, F_OVER, for all that is larger.
   SIGMA has the pairs in which the type of the second part depends on the
   first part. family has one F_BRANCH with a presentation for each element of
   a. SQUASH is the propositional truncation of a: it has at most one
   element. BOX has a monoid by rule. Its elements are the numbers n / 2^e with
   abs(n) <= most, or the vectors of such numbers. For M_MOD they are the numbers
   from 0 to p - 1, and most is p - 1. CUT has a monoid by rule, a
   most and fields. It has the histories whose image is in the BOX with this
   monoid and this most. Each of its fields is a CutCell. It has no labels, and
   as for a BOX its elements have no ranks. Only a BOX and a CUT have a most and
   only a SIGMA has a family, so they share their bytes: test the shape
   before the use of one of them. */
typedef enum { INDEXED, CARRIER, PRODUCT, CELLS, COCELLS, SINGLE, LOGICAL, OPTIONAL, TAGGED, WORDS, MAPPING, SUBSET, SIGMA, SQUASH, BOX, CUT } Shape;

struct Schema {
    Shape shape;
    unsigned bound;
    Schema *a, *b;
    Monoid *monoid;
    Count *count;
    Column *fields;
    unsigned char *labels, *representative;
    union {
        Value *family;
        uint64_t most;
    } as;
};

/* A field of a signature. For a cell, output has the rank of the image in
   the monoid for each of the width elements of the domain. For a cocell,
   the row of state x and argument y is at x * width + y. There output has
   the rank of the answer in the range, and next has the next state. A cell
   has no range and no next. length is the number of rows. */
struct Column {
    Text name;
    Schema *domain, *range;
    Monoid *monoid;
    unsigned width, length;
    unsigned char *output, *next;
    Column *rest;
};

/* A cell of a CUT. The column is first, so a Column whose range is a BOX is the
   start of a CutCell. No other column has such a range. The range is the type
   of the image, and its most is the bound of this cell. The image is a closed
   function from the domain to the range. The column has no width, no rows and
   no output. cell_image gives the image, or NULL for a column with rows. */
typedef struct {
    Column column;
    Value *image;
} CutCell;

Value *cell_image(Kernel *k, Column *col);

/* The number n / 2^scale in lowest terms: n is odd or scale is 0. Thus equal
   numbers have equal parts. */
struct Dyadic {
    int64_t n;
    unsigned scale;
};

/* The key of a K_LITERAL value. L_GRID has a Dyadic. */
typedef enum { L_PRESENTATION, L_NUMBER, L_MONOID, L_COLUMN, L_GRID } LiteralKind;

/* The key of K_FINITE code and of a K_FINITE value. F_MONOID and
   F_PRESENTATION are types and have no parts. F_TIMES has a monoid and two
   elements. F_PAIR has two elements. F_FIRST and F_SECOND have a pair.
   F_IMAGE has a column and an argument. F_WRAP makes a history from its
   image, and F_FOLD gives the image of a history. F_STATE has a
   presentation and a state. F_ANSWER and F_NEXT have a column, a state and
   an argument. F_NONE has no part. F_SOME, F_LEFT and F_RIGHT have an
   element. F_NIL has no part. F_CONS has an element and a list.
   F_BLANK has no part. F_PUT has an F_ITEM, a map and a capacity. F_ITEM has
   a key and an item. F_GET has a key, a map and a capacity. F_CHOICE has the
   presentation of the index type, an index and the first F_BRANCH. F_BRANCH
   has an element and the next F_BRANCH. F_VOID has no part. F_ONLY has an
   element. F_UNION has two sets and a capacity. In a value the first set is
   one part and the second set has the other parts. No two parts are known to
   be equal, and no part is F_VOID or F_OVER. F_MEMBER has an element, a set
   and a capacity. F_OVER has no part. Values have no type, so a capacity is
   an L_NUMBER in the last part. Each operation that reads a capacity holds
   its own, and equal compares it. F_SQUASH marks an element of a SQUASH. It
   has that element, or no part when the source is squash x. F_PLUS has two
   numbers of a grid. F_SCALE has an L_GRID factor and a number. F_MUL has two
   numbers of grids. Their code for vectors has a third part: an F_ITEM with the
   length and the F_ITEM of the items, which is NULL when the items are numbers.
   On mod p that last part is the L_MONOID and not NULL, also for one number, and
   each of these three nodes in a value has it as its third part.
   There F_PLUS has two vectors, and F_SCALE and F_MUL have one number and a
   vector. In a value F_PLUS has one part and then the other parts,
   at most PART_BOUND in all. The products of two parts are not known to be
   equal, and the constant is the last part. No factor in a value is 0 or 1,
   and F_SCALE has a product. A product is one atom, or F_MUL with an atom and
   then a product, at most DEGREE_BOUND atoms in all. The order of the atoms
   has no meaning, but the number of times that each one occurs has. F_TABLE has
   a length and a function. Its value has a Row and no part, and the code that
   quote gives has the length and a tree of F_PART with the items. F_NTH has a
   vector and a rank. F_CONCAT has two vectors and an F_ITEM with their lengths.
   F_PICK has a vector and an F_ITEM with the start, the direction (0 is down, 1
   is up) and the length. F_CONCAT, F_PICK and F_PART are not in a value. F_SPLIT
   has an index of a type Fin n, the path type at that index and the first
   F_BRANCH. Each branch is a path. The type of its value is the second part, so
   that it computes at each end. F_SEAL makes a history of a CUT from its image,
   and F_OPEN gives the image of such a history. The value F_OPEN has a neutral
   history, and it is an atom. F_RESIDUE has the L_MONOID of mod p and a number or
   a vector on a grid. The value F_RESIDUE has an atom that is not F_NTH, and it is
   an atom on mod p. F_INDEX has the L_MONOID of mod p and one number on mod p. The
   value F_INDEX has an open number, and it is an element of Fin p, not a number. */
typedef enum {
    F_QUOT, F_MONOID, F_PRESENTATION, F_TIMES, F_PAIR, F_FIRST, F_SECOND, F_IMAGE, F_WRAP, F_FOLD,
    F_STATE, F_ANSWER, F_NEXT, F_NONE, F_SOME, F_LEFT, F_RIGHT, F_NIL, F_CONS,
    F_BLANK, F_PUT, F_ITEM, F_GET, F_CHOICE, F_BRANCH,
    F_VOID, F_ONLY, F_UNION, F_MEMBER, F_OVER,
    F_SQUASH,
    F_PLUS, F_SCALE, F_MUL,
    F_TABLE, F_PART, F_NTH, F_CONCAT, F_PICK,
    F_SPLIT,
    F_SEAL, F_OPEN,
    F_RESIDUE, F_INDEX
} Operation;

/* The built-in names. A local name or an earlier declaration with the
   same name comes first. */
typedef enum {
    B_MONOID, B_CARRIER, B_ONE, B_TIMES, B_TW, B_ACT, B_PAIR, B_FIRST, B_SECOND,
    B_PRESENTATION, B_EMPTY, B_APPEND, B_FOLD, B_UNFOLD,
    B_UNIT_TYPE, B_UNIT, B_BOOL, B_FALSE, B_TRUE, B_OPTION, B_NONE, B_SOME, B_SUM, B_LEFT, B_RIGHT,
    B_LIST, B_BYTES, B_WORD, B_NIL, B_CONS,
    B_MAP, B_BLANK, B_PUT, B_GET,
    B_SET, B_VOID, B_ONLY, B_UNION, B_MEMBER, B_OVER,
    B_PRODUCT, B_SIGMA, B_SQUASH,
    B_CLASSES, B_DIGITS,
    B_GRID, B_POWER, B_BOX, B_MINUS, B_WIDEN, B_REPEAT,
    B_TABLE, B_NTH, B_CONCAT, B_PICK,
    B_CUT, B_MOD, B_RESIDUE, B_INDEX
} Builtin;

enum { BUILTIN_ARGUMENTS = 4 };

extern const Fault select_index;
extern const Fault finite_index;
extern const Fault count_expect;

/* NOT_YET: a presentation with a cut, and a select with a result or a path in
   a CUT, have no checker. */
extern const Fault cut_values;

/* The code of x + y for two elements of a box over m, and the sum of their
   bounds, or a fault at the position when that sum is above SIZE_BOUND. */
Code *sum_code(Kernel *k, Monoid *m, Code *x, Code *y);
uint64_t sum_bound(Kernel *k, Position at, uint64_t a, uint64_t b);

/* The rule for two histories of a CUT when one or both are an F_SEAL. */
int same_seal(Kernel *k, Value *a, Value *b);

/* cut_of gives the CUT p with another bound. cut_most gives the bound of a type
   that is p with any bound, or a fault at the position for another type. */
Value *cut_of(Kernel *k, Schema *p, uint64_t most);
uint64_t cut_most(Kernel *k, Position at, Schema *p, Value *type);

/* classes A is the INDEXED type with the count of A, which can be a
   formula. digits gives that type with a DECIMAL count. */
Judgement classes_type(Kernel *k, Scope *s, Term *t);
Judgement digits_type(Kernel *k, Scope *s, Position at, Term *t);

void *finite_space(Kernel *k, size_t size);
void release_finite(Kernel *k);

/* bounded gives max + 1 for a number above max. */
unsigned bounded(Kernel *k, Text digits, unsigned max);
Count *decimal_count(Kernel *k, Position at, Text digits);
Count *natural(Kernel *k, unsigned n);
int decimal_less(Text a, Text b);

/* Each one applies the unit rules of 0 and 1, then keeps the formula.
   count_equal compares formulas, not their digits. */
Count *sum_count(Kernel *k, Count *a, Count *b);
Count *product_count(Kernel *k, Count *a, Count *b);
Count *choices_count(Kernel *k, Count *keys, Count *items, unsigned last);
Count *series_count(Kernel *k, Count *base, Count *last);
int count_equal(Kernel *k, Count *a, Count *b);
Count *opaque_count(Kernel *k);

/* to_digits gives a DECIMAL count, or a fault above 128 digits. */
Count *to_digits(Kernel *k, Position at, Count *count);

Schema *index_schema(Kernel *k, Count *count);
Schema *make_schema(Kernel *k, Shape shape, Schema *a, Schema *b, unsigned n);
unsigned width(Kernel *k, Schema *p);

/* The same type, or a fault at the position when it holds a BOX. A place that
   needs ranks, a count or a test of different elements uses it. */
Schema *without_box(Kernel *k, Position at, Schema *p);

/* The number of maps with at most room keys, or a number above
   ALPHABET_BOUND. A set is a map with one item. */
unsigned map_count(Kernel *k, unsigned keys, unsigned items, unsigned room);

/* schema_of gives NULL for a type that is not finite. */
Schema *schema_of(Value *type);
int same_schema(Kernel *k, Schema *a, Schema *b);
Value *literal(Kernel *k, LiteralKind kind);
Value *number_value(Kernel *k, Count *rank);
Value *monoid_type(Kernel *k);
Value *quotient(Kernel *k, Schema *p);
int is_literal(Value *v, LiteralKind kind);
int is_operation(Value *v, Operation op);
Judgement known(Kernel *k, Value *closed, Value *type);
Judgement finite_type(Kernel *k, Position at, Text size);
Judgement finite_number(Kernel *k, Token token, Value *expected);

/* The name has no other meaning. Each built-in takes all its arguments.
   expected is NULL when no type is expected. */
Judgement builtin_call(Kernel *k, Scope *s, Position at, Token name, Arg *arg, Value *expected);
Judgement pair_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected);
Judgement coordinate_term(Kernel *k, Scope *s, Position at, Operation op, Term *t);

/* The constructors of OPTIONAL and TAGGED need an expected type. The
   argument is NULL for F_NONE. */
Judgement data_type(Kernel *k, Scope *s, Shape shape, Term **args);
Judgement constructor_term(Kernel *k, Scope *s, Position at, Operation op, Term *t, Value *expected);

/* A family of finite types on a finite type with 1 to ALPHABET_BOUND
   elements. fibre gives the type of the second part for a first part. For an
   open first part it is a neutral choice of types. */
Judgement sigma_type(Kernel *k, Scope *s, Term **args);
Value *fibre(Kernel *k, Schema *p, Value *first);
Value *element(Kernel *k, Schema *p, unsigned rank);

/* irrelevant marks code whose type is a SQUASH, or a choice of them, so that
   all elements of that type are equal. same_squash compares a marked value
   with a value that has no mark. */
Judgement squash_type(Kernel *k, Scope *s, Term *t);
Judgement squash_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected);
Code *irrelevant(Kernel *k, Judgement j);
int same_squash(Kernel *k, Value *a, Value *b);

/* The item is NULL for a list of bytes. A list needs an expected type. The
   tail of a list has a capacity that is one less. */
Judgement list_type(Kernel *k, Scope *s, Term *size, Term *item);
Judgement word_type(Kernel *k);
Judgement list_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected);
Schema *tail_schema(Kernel *k, Schema *p);

/* The list of the bytes of a STRING token. Without an expected type, the
   capacity is the number of bytes. */
Judgement string_term(Kernel *k, Token token, Value *expected);

/* A MAPPING or a SUBSET. The arguments are the capacity and the parts.
   F_OVER needs an expected type of one of the two shapes. */
Judgement store_type(Kernel *k, Scope *s, Shape shape, Term **args);
Judgement over_term(Kernel *k, Position at, Value *expected);
Value *capacity_value(Kernel *k, Schema *p);

/* Without an expected type, the map in F_PUT gives the type. The map in F_GET
   always gives it. */
Judgement map_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected);

/* F_VOID and F_ONLY need an expected type. Without one, the first set in
   F_UNION gives the type. The set in F_MEMBER always gives its type.
   same_set compares two F_UNION values. */
Judgement set_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected);
int same_set(Kernel *k, Value *a, Value *b);
Value *join_sets(Kernel *k, Value *a, Value *b, Value *capacity);
Value *set_member(Kernel *k, Value *key, Value *set, Value *capacity);

/* The monoids of tables. multiply gives NULL when no rule applies. */
Judgement read_monoid(Kernel *k, Term *t);
Judgement monoid_call(Kernel *k, Scope *s, Position at, Builtin fn, Term **args, Value *expected);
int same_monoid(Kernel *k, Monoid *m, Monoid *n);
Value *monoid_unit(Kernel *k, Monoid *m);
unsigned multiply_rank(Kernel *k, Monoid *m, unsigned x, unsigned y);
Value *multiply(Kernel *k, Value *monoid, Value *x, Value *y);
Monoid *concrete_monoid(Kernel *k, Scope *s, Term *t);
Value *carrier(Kernel *k, Monoid *m);
Code *product_code(Kernel *k, Monoid *m, Code *x, Code *y);
Value *monoid_value(Kernel *k, Monoid *m);

/* The monoids by rule and their types. by_rule is true for M_GRID, M_POWER and
   M_MOD. need_grid and grid_monoid refuse each leaf that is not M_GRID.
   A size is a numeral up to SIZE_BOUND. box_number reads a numeral at a BOX
   type. dyadic_value gives n / 2^scale in lowest terms. */
int by_rule(Monoid *m);
/* on_modulus is true for mod p and for a power of it. modular_carrier is the
   type of its elements: a BOX with the bound p - 1. */
int on_modulus(Monoid *m);
Value *modular_carrier(Kernel *k, Monoid *m);
Monoid *need_grid(Kernel *k, Position at, Monoid *m);
Monoid *grid_monoid(Kernel *k, Scope *s, Term *t);
Judgement mod_term(Kernel *k, Scope *s, Term *t);
uint64_t size_term(Kernel *k, Scope *s, Term *t);
/* A size is a numeral, or plus a b, mul a b or pow2 a of sizes. size_digits
   gives its digits. size_call gives 0 for another built-in name, and
   numeral_term gives NULL for a term that is not a size. */
Text size_digits(Kernel *k, Scope *s, Term *t);
int size_call(Kernel *k, Scope *s, Position at, Text name, Arg *first, Token *token);
Term *numeral_term(Kernel *k, Scope *s, Term *t);
Judgement grid_term(Kernel *k, Scope *s, Term *t);
Judgement power_term(Kernel *k, Scope *s, Term **args);
Judgement box_type(Kernel *k, Scope *s, Term **args);
Judgement box_number(Kernel *k, Token token, Value *expected);
Value *dyadic_value(Kernel *k, int64_t n, unsigned scale);

/* The numbers of a grid and of mod p. On a grid the bound of a sum is the sum of
   the bounds. minus_term keeps the bound, and widen_term keeps the number.
   repeat_term multiplies the bounds and adds the exponents. On mod p a result
   has the type modular_carrier, and widen_term refuses these numbers.
   is_number is true for a number with a
   constant, a factor, a product or a sum. A number is a sum of parts, and
   same_number compares the parts in any order. */
Judgement sum_term(Kernel *k, Scope *s, Position at, Monoid *m, Term **args);
Judgement minus_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected);
Judgement widen_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected);
Judgement repeat_term(Kernel *k, Scope *s, Position at, Term **args);
int is_number(Value *v);
/* ring is NULL on a grid. On mod p it is that monoid as an L_MONOID, and each
   result is reduced. */
Value *add_numbers(Kernel *k, Value *x, Value *y, Value *ring);
Value *scale_number(Kernel *k, Value *factor, Value *x, Value *ring);
Value *multiply_numbers(Kernel *k, Value *x, Value *y, Value *ring);
int same_number(Kernel *k, Value *a, Value *b);

/* residue p x is the map from the numbers of a grid to mod p. with_leaf gives the
   lengths of a monoid by rule with another leaf. residue_value takes the L_MONOID
   of mod p and a number or a vector on a grid. It calls residue_atom for an atom
   and residue_number for each other number. */
Monoid *with_leaf(Kernel *k, Monoid *m, Monoid *leaf);
Judgement residue_term(Kernel *k, Scope *s, Term **args);
Value *residue_value(Kernel *k, Value *ring, Value *x);
Value *residue_atom(Kernel *k, Value *ring, Value *x);
Value *residue_number(Kernel *k, Value *ring, Value *x);

/* index x is the element of Fin p with the number of x, which is from 0 to p - 1.
   index_value takes the L_MONOID of mod p and one number on mod p. */
Judgement index_term(Kernel *k, Scope *s, Term *t);
Value *index_value(Kernel *k, Value *ring, Value *x);

/* box_of gives the type of a monoid by rule and a bound. is_atom is true for the
   neutral values that can have a BOX type. */
Value *box_of(Kernel *k, Monoid *m, uint64_t most);
int is_atom(Value *v);

/* The items of a vector. */
struct Row {
    unsigned length;
    Value **items;
};

/* row_item gives item j of a row, or F_NTH with the rank j for an atom. A read
   outside a row stops the check. zero_value is the unit of a monoid by rule.
   The next four functions evaluate F_TABLE, F_NTH, F_CONCAT and F_PICK. */
Value *row_item(Kernel *k, Value *x, unsigned j);
Value *zero_value(Kernel *k, Monoid *m);
Value *table_value(Kernel *k, Value *length, Value *f);
Value *nth_value(Kernel *k, Value *x, Value *i, Value *type);
Value *concat_value(Kernel *k, Value *x, Value *y, Value *lengths);
Value *pick_value(Kernel *k, Value *x, Value *steps);

/* vector_operation evaluates F_PLUS, F_SCALE and F_MUL. With no lengths, or with
   only the L_MONOID of mod p, the parts are numbers. Else the result is a row,
   and each of its numbers is made by the operation on numbers. power_lengths
   gives the lengths of a monoid by rule as code, or NULL for a grid. On mod p
   the lengths end with that monoid. */
Value *vector_operation(Kernel *k, Operation op, Value *x, Value *y, Value *lengths);
Code *power_lengths(Kernel *k, Monoid *m);

/* quote_row and read_row are inverse. same_row needs one row or two, and it
   compares the items. */
int closed_row(Kernel *k, Value *v);
Code *quote_row(Kernel *k, Value *v);
Value *read_row(Kernel *k, Value *length, Code *items, Env *env);
int same_row(Kernel *k, Value *a, Value *b);

/* same_empty is the rule for two neutral values of a type that has exactly one
   element because of a length 0. same_pair compares a pair with a value that is
   not a pair, part by part. */
int same_empty(Kernel *k, Value *a, Value *b);
int same_pair(Kernel *k, Value *a, Value *b);
int same_lengths(Monoid *m, Monoid *n);

/* builtin_parts is true for a built-in name with all its arguments, when the
   name has no other meaning. minus_numeral gives the numeral c of the term
   `minus c`, or NULL for another term. */
int builtin_parts(Kernel *k, Scope *s, Term *t, Builtin *fn, Term **args);
int is_numeral(Term *t);
Term *minus_numeral(Kernel *k, Scope *s, Term *t);

/* row_length and power_of have the limits of a vector. The faults are at the
   first position, and the fault for the nesting is at the second. */
unsigned row_length(Kernel *k, Position at, uint64_t length);
Monoid *power_of(Kernel *k, Position at, Position part, uint64_t length, Monoid *base);

/* The types of the operations on vectors. row_schema gives a box on a power,
   or a fault at the position. vector_type changes only the length of that box.
   vector_length reads the length of a term from its text, or from its type. */
Schema *row_schema(Kernel *k, Position at, Value *type);
Value *vector_type(Kernel *k, Position at, uint64_t length, Schema *p);
uint64_t vector_length(Kernel *k, Scope *s, Term *t);
Judgement table_term(Kernel *k, Scope *s, Position at, Term *f, Value *expected);
Judgement nth_term(Kernel *k, Scope *s, Position at, Term **args);
Judgement concat_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected);
Judgement pick_term(Kernel *k, Scope *s, Position at, Term **args);

/* The rank of an open element is the size of the monoid. */
unsigned element_rank(Kernel *k, Monoid *m, Value *v);
Value *monoid_element(Kernel *k, Monoid *m, unsigned rank);

/* Presentations and the histories of cells. */
Value *presentation_type(Kernel *k);
Value *presentation(Kernel *k, Schema *p);
int same_column(Kernel *k, Column *p, Column *q);
int same_fields(Kernel *k, Column *p, Column *q);

/* True when the code has the variable of the key. */
int mentions(Kernel *k, Code *e, unsigned key);
Judgement quotient_term(Kernel *k, Scope *s, Term *t);
Judgement push_term(Kernel *k, Scope *s, Term *t, Value *expected);
Judgement empty_term(Kernel *k, Position at, Value *expected);
Judgement append_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected);
Judgement fold_term(Kernel *k, Scope *s, Position at, Term *t);
Judgement unfold_term(Kernel *k, Scope *s, Position at, Term **args);
Judgement observe_term(Kernel *k, Scope *s, Term *t);
Judgement select_term(Kernel *k, Scope *s, Term *t, Value *expected);
Code *selected_branch(Kernel *k, Schema *p, Value *index, Code *branches);
Value *choose(Kernel *k, Schema *p, Value *index, Value *branches, Value *type);
Value *state_value(Kernel *k, Schema *p, Value *v);
Value *column_step(Kernel *k, Operation op, Column *col, Value *state, Value *arg);
Value *column_image(Kernel *k, Column *col, Value *v);

/* finite_node makes a value without a reduction. */
int is_closed(Kernel *k, Value *v);
Value *finite_node(Kernel *k, Operation op, Value *a, Value *b, Value *c);

/* The steps of eval, quote and convert. */
Code *operation(Kernel *k, Operation op, Code *a, Code *b, Code *c);
Value *reduce_typed(Kernel *k, Operation op, Value *a, Value *b, Value *c, Value *type);
Value *reduce_finite(Kernel *k, Operation op, Value *a, Value *b, Value *c);
int finite_equal(Kernel *k, Value *a, Value *b);

#endif
