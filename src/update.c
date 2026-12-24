/* The command update. A changed item gives a new hash to each definition that
   uses it, directly or not. Each new text is checked before the first row is
   written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel.h"
#include "update.h"

static Swap *swaps[NAME_BUCKETS];

static Swap **bucket_of(const char *hash)
{
    Text key = {hash, HASH_LEN};
    return &swaps[name_bucket(key)];
}

/* The hash can be a part of a text, so it has no end mark. */
static const Swap *swap_of(const char *hash)
{
    const Swap *s = *bucket_of(hash);
    while (s != NULL && memcmp(s->old, hash, HASH_LEN) != 0)
        s = s->older;
    return s;
}

/* The first swap of a hash stays. The changed items come first, so a caller
   gets the item of the checked file. */
static void add_swap(Swap *swap)
{
    Swap **bucket = bucket_of(swap->old);
    if (swap_of(swap->old) != NULL)
        return;
    swap->older = *bucket;
    *bucket = swap;
}

/* All hashes have one length, so the text keeps its length. */
static void replace_hashes(Text text)
{
    char *data = (char *)text.data;
    Lexer lexer = lexer_of(text);
    Token t;
    for (t = lex(&lexer); t.kind != END && t.kind != BAD; t = lex(&lexer)) {
        const Swap *swap = t.kind == HASH ? swap_of(t.text.data + 1) : NULL;
        if (swap != NULL)
            memcpy(data + (t.text.data - text.data) + 1, swap->made, HASH_LEN);
    }
}

/* A new text can use each item of the checked files. */
static const Fault *offer_items(void)
{
    const Unit *unit;
    const Item *item;
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        for (item = unit->file->items; item != NULL; item = item->next) {
            Fresh *fresh = item->start.kind != IMPORT ? calloc(1, sizeof *fresh) : NULL;
            if (item->start.kind == IMPORT)
                continue;
            if (fresh == NULL)
                return &store_io;
            fresh->row = identity_of(unit->known, item->name);
            fresh->unit = unit;
            fresh->item = item;
            offer_text(fresh);
        }
    return NULL;
}

/* Gives the definition its new text and hashes. The old row must be correct,
   because the new text comes from it. The rows of dependencies gave the
   order, so they must be the hashes in the text. */
static const Fault *move_text(Moved *m)
{
    static const char keyword[] = "contract ";
    const size_t len = sizeof keyword - 1;
    const Fault *why;
    Identity was = {0};
    Move *name;
    if (!resolved_hashes(m->text, &was) || strcmp(was.hash, m->swap.old) != 0 || strcmp(was.type_hash, m->type_hash) != 0)
        return &store_invalid;
    why = store_uses(m);
    if (why != NULL)
        return why;
    replace_hashes(m->text);
    if (!resolved_hashes(m->text, &m->made))
        return &store_invalid;
    memcpy(m->swap.made, m->made.hash, sizeof m->swap.made);
    for (name = m->names; name != NULL && strcmp(name->swap.old, m->swap.old) == 0; name = name->next)
        memcpy(name->swap.made, m->made.hash, sizeof name->swap.made);
    add_swap(&m->swap);
    m->fresh.row = &m->made;
    m->fresh.text = m->text;
    offer_text(&m->fresh);
    return m->names != NULL && m->text.len > len && memcmp(m->text.data, keyword, len) == 0 &&
        strcmp(m->made.type_hash, m->type_hash) != 0 ? &contract_changed : NULL;
}

/* The code of the checker is a part of the message. */
static const Fault *check_text(const Moved *m)
{
    static char message[160];
    static const Fault refused = {"UPDATE_REFUSED", message, "correct the changed item, or update a file that also has this definition"};
    int by_checker = 0;
    const Fault *why = check_more(&m->made, &by_checker);
    if (!by_checker)
        return why;
    snprintf(message, sizeof message, "the checker refuses this definition with the new hashes: %s", why->code);
    return &refused;
}

/* The order is level, then old hash. Thus all definitions that a text uses
   have their new hashes, and the first fault is the one in the answer. */
static const Fault *move_all(Update *u, const Moved **at)
{
    const Fault *why = offer_items();
    Move *changed;
    size_t i;
    for (changed = u->changed; changed != NULL; changed = changed->next)
        add_swap(&changed->swap);
    for (i = 0; i < u->count && why == NULL; i++) {
        *at = &u->moved[i];
        why = move_text(&u->moved[i]);
        if (why == NULL)
            why = check_text(&u->moved[i]);
    }
    release_offers();
    /* Each replacement belongs to this transaction alone. */
    memset(swaps, 0, sizeof swaps);
    /* A second connection that reads can stop the commit. */
    store_done();
    return why;
}

static void discard_names(Move *name)
{
    while (name != NULL) {
        Move *next = name->next;
        free((char *)name->module.data);
        free((char *)name->name.data);
        free(name);
        name = next;
    }
}

/* On refusal the caller gets no lists. Some can be only partly filled. */
static void discard_update(Update *u)
{
    size_t i;
    discard_names(u->added);
    discard_names(u->changed);
    discard_names(u->affected);
    for (i = 0; i < u->count; i++)
        free((char *)u->moved[i].text.data);
    free(u->moved);
}

Status update_store(const char *path, File *file, Update *u)
{
    Status status;
    Update pending = {0};
    *u = (Update){0};
    status = store_compare(path, file, &pending);
    if (status == ACCEPTED) {
        const Moved *at = NULL;
        const Fault *why = pending.count != 0 ? move_all(&pending, &at) : NULL;
        Work work = checked_work();
        pending.checked = work.typed;
        pending.reused = work.reused;
        status = why != NULL ? store_refuse(at, why) : store_apply(&pending);
    }
    if (status == ACCEPTED)
        *u = pending;
    else
        discard_update(&pending);
    return status;
}
