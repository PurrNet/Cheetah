#include "asset_usage.h"
#include "asset_files.h"
#include "build_code.h"
#include "codegen.h"
#include "version.h"
#include "types.h"
#include "purr/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct pointer_set {
    const void **items;
    uint32_t *ids;
    uint32_t mask, count;
} pointer_set;

typedef enum usage_kind { USAGE_DECL, USAGE_EXPR, USAGE_STMT, USAGE_LITERAL } usage_kind;
typedef struct usage_node { usage_kind kind; const void *value; } usage_node;
typedef struct side_digest {
    const char *path; // An asset's side file (asset_match.sides), which lasts as long as the assets do
    uint8_t digest[32];
} side_digest;
typedef struct asset_usage {
    pointer_set seen, used, data_fields;
    VEC(usage_node) pending;
    VEC(side_digest) sides; // The side files hashed so far
    bool server;
    bool build; // For one that build code makes: what its code reads
    const program *prog;
    purr_sha256 *hash; // What the walk says, or NULL where it only finds what's used
    purr_sha256 *assets; // Where an asset's content goes (`content` set) instead, for a walk that keeps it apart
    bool content;
    uint8_t *buffer; // GRAPH_BUFFER bytes, with `hash`
    size_t buffered;
} asset_usage;

static uint32_t pointer_place(const void *p, const uint32_t mask)
{
    uint64_t n = (uint64_t)(uintptr_t)p;
    n ^= n >> 33;
    n *= UINT64_C(0xff51afd7ed558ccd);
    n ^= n >> 33;
    return (uint32_t)n & mask;
}

static bool contains(const pointer_set *set, const void *p)
{
    if (!p || !set->items) return false;
    uint32_t at = pointer_place(p, set->mask);
    while (set->items[at] && set->items[at] != p) at = (at + 1u) & set->mask;
    return set->items[at] != NULL;
}

// Whether `p` is new to the set. *id: its place in the order they came in, from 1, and 0 for NULL
static bool insert_id(pointer_set *set, const void *p, uint32_t *id)
{
    *id = 0;
    if (!p) return false;
    if (!set->items || (uint64_t)(set->count + 1u) * 2u > set->mask) {
        const uint32_t mask = set->items ? set->mask * 2u + 1u : 63u;
        const void **items = arena_alloc(((size_t)mask + 1u) * sizeof *items);
        uint32_t *ids = arena_alloc(((size_t)mask + 1u) * sizeof *ids);
        for (uint32_t i = 0; set->items && i <= set->mask; i++) {
            const void *had = set->items[i];
            if (!had) continue;
            uint32_t at = pointer_place(had, mask);
            while (items[at]) at = (at + 1u) & mask;
            items[at] = had;
            ids[at] = set->ids[i];
        }
        set->items = items;
        set->ids = ids;
        set->mask = mask;
    }
    uint32_t at = pointer_place(p, set->mask);
    while (set->items[at] && set->items[at] != p) at = (at + 1u) & set->mask;
    *id = set->ids[at];
    if (set->items[at]) return false;
    set->items[at] = p;
    set->count++;
    *id = set->ids[at] = set->count;
    return true;
}

static bool insert(pointer_set *set, const void *p)
{
    uint32_t id;
    return insert_id(set, p, &id);
}

// Batch the many tiny graph entries (mostly numbers of a byte)
enum { GRAPH_BUFFER = 4096 };

static void graph_flush(asset_usage *w)
{
    if (w->buffered) purr_sha256_add(w->hash, w->buffer, w->buffered);
    w->buffered = 0;
}

static void add(asset_usage *w, const void *bytes, const size_t n)
{
    if (w->content && w->assets) {
        purr_sha256_add(w->assets, bytes, n);
        return;
    }
    if (n > GRAPH_BUFFER - w->buffered) graph_flush(w);
    if (n > GRAPH_BUFFER) {
        purr_sha256_add(w->hash, bytes, n);
        return;
    }
    memcpy(w->buffer + w->buffered, bytes, n);
    w->buffered += n;
}

// Seven bits a byte, low ones first, the last without the high bit: where a number ends is in its bytes, so two walks
// that differ still say different things. An expression says some forty, nearly all of them zero.
static void number(asset_usage *w, uint64_t n)
{
    if (!w->hash) return;
    uint8_t bytes[10];
    size_t count = 0;
    for (; n >= 0x80u; n >>= 7) bytes[count++] = (uint8_t)(n | 0x80u);
    bytes[count++] = (uint8_t)n;
    add(w, bytes, count);
}

static void components(asset_usage *w, const comp_mask set)
{
    number(w, (uint64_t)set.words);
    for (int i = 0; i < set.words; i++) number(w, mask_words(&set)[i]);
}

static void text(asset_usage *w, const str s)
{
    if (!w->hash) return;
    number(w, (uint64_t)s.len);
    if (s.len) add(w, s.ptr, (size_t)s.len);
}

static void ctext(asset_usage *w, const char *s) { text(w, str_from(s ? s : "")); }

static void queue(asset_usage *w, usage_kind kind, const void *value);

static void value_type(asset_usage *w, const type t)
{
    number(w, t.kind);
    queue(w, USAGE_DECL, t.decl);
}

// A number or a bool as written. Baked prefabs are nearly all these: said where they stand, with what their kind
// means and nothing else, they need no place in `seen` and none of an expression's forty other fields
static bool literal(asset_usage *w, const expr *e)
{
    if (!e || (e->kind != E_INT && e->kind != E_FLOAT && e->kind != E_BOOL) || e->task_source) return false;
    number(w, USAGE_LITERAL);
    number(w, e->kind);
    value_type(w, e->type);
    if (e->kind == E_BOOL) {
        number(w, e->bool_value);
        return true;
    }
    text(w, e->text);
    number(w, (uint64_t)e->int_value);
    uint32_t bits;
    memcpy(&bits, &e->float_value, sizeof bits);
    number(w, bits);
    number(w, e->is_long);
    return true;
}

static void queue(asset_usage *w, const usage_kind kind, const void *value)
{
    if (kind == USAGE_EXPR && literal(w, value)) return;
    uint32_t id;
    const bool fresh = insert_id(&w->seen, value, &id);
    number(w, kind);
    number(w, id);
    if (fresh) vec_push(w->pending, ((usage_node){kind, value}));
}

static void use_asset(asset_usage *w, const decl *d)
{
    if (!d || (d->kind != DECL_ASSET && !(d->kind == DECL_CONST && d->asset))) return;
    insert(&w->used, d);
    // Its vertex type can have defaults that read other assets, including
    // defaults inherited through nested types or evaluated by helpers.
    queue(w, USAGE_DECL, d);
}

static void attributes(asset_usage *w, const attribute *items, const int count)
{
    int counted = 0; // What a front end's number stands for says nothing a tick reads (numberings.c)
    for (int i = 0; i < count; i++) counted += !str_eq_c(items[i].name, "Numbered") && !str_eq_c(items[i].name, "Number");
    number(w, counted);
    for (int i = 0; i < count; i++) {
        if (str_eq_c(items[i].name, "Numbered") || str_eq_c(items[i].name, "Number")) continue;
        text(w, items[i].name);
        number(w, items[i].args.count);
        for (int k = 0; k < items[i].args.count; k++) {
            text(w, items[i].args.items[k].text);
            queue(w, USAGE_DECL, items[i].args.items[k].decl);
        }
        number(w, items[i].values.count);
        for (int k = 0; k < items[i].values.count; k++) {
            if (k && str_eq_c(items[i].name, "SceneNumber")) break;
            queue(w, USAGE_EXPR, items[i].values.items[k]);
        }
        // Retarget profiles are build inputs; their baked result and transitive
        // dependencies already contribute through the animation's asset bytes.
        // Keep option constants in the semantic digest without retaining rigs
        // in a stripped runtime pack merely because a bake used them.
        if (items[i].call) {
            for (int k = 2; k < items[i].call->args.count; k++) {
                if (k < items[i].call->arg_names.count) text(w, items[i].call->arg_names.items[k]);
                queue(w, USAGE_EXPR, items[i].call->args.items[k]);
            }
        }
    }
}

static void parameters(asset_usage *w, const param *items, const int count)
{
    number(w, count);
    for (int i = 0; i < count; i++) {
        text(w, items[i].name);
        number(w, items[i].mode);
        number(w, items[i].is_out);
        number(w, items[i].ownership);
        value_type(w, items[i].type);
        queue(w, USAGE_EXPR, items[i].default_value);
        parameters(w, items[i].query.items, items[i].query.count);
    }
}

typedef struct recipient_schema { VEC(type) types; } recipient_schema;

static void recipient_schema_type(asset_usage *w, recipient_schema *schema, const type t)
{
    int id = 0;
    for (; id < schema->types.count; id++) {
        const type had = schema->types.items[id];
        if (had.kind == t.kind && had.decl == t.decl) break;
    }
    if (id == schema->types.count) vec_push(schema->types, t);
    number(w, t.kind);
    number(w, (uint64_t)id + 1u);
}

// Match client_singleton, arch_scene_column, arch_stores and the logical type
// traversal in client_state_codegen.inc. These are wire records, not a dump of
// declarations reachable from executed game code: an unused helper can still
// change physical sparse storage, and synthetic match singletons are not all
// in program.decls. Recursive values use stable numbered type records.
static void recipient_state_schema(asset_usage *w)
{
    const program *prog = w->prog;
    recipient_schema schema = {0};
    // 3: [Native] fields 0 in projections, a client's hidden spawns left out
    ctext(w, "Purr recipient logical state schema 4");
    // Projection hashes of singletons as trees, a container's hash kept while its pages are
    // 3: a container too big for one chunk of its list is a tree of its chunks
    if (prog->visibility_state) ctext(w, "singleton and entity tree hashes 3");
    if (prog->visibility_state && prog->hierarchy[0]) ctext(w, "recipient hierarchy section 1");
    if (prog->visibility_state) ctext(w, "recipient waits section 1");
    for (int i = 0; i < prog->singletons.count; i++) {
        decl *d = prog->singletons.items[i];
        if (d->is_local || d == prog->visibility_state || d == prog->hierarchy[0] || d == prog->task_slots[0]) continue;
        recipient_schema_type(w, &schema, (type){TY_SINGLETON, d});
    }
    number(w, UINT64_MAX);
    number(w, prog->input != NULL);
    if (prog->input) recipient_schema_type(w, &schema, (type){TY_INPUT, prog->input});
    number(w, prog->hierarchy[0] != NULL); // Filtered links and optional affine anchors.
    bool scene_column = false;
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (d->is_scene && !d->is_local) scene_column = true;
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (prog->archetype_local.items[a]) continue;
        number(w, a);
        number(w, scene_column);
        for (int c = 0; c < prog->components.count; c++) {
            const bool sparse = mask_has(prog->sparse_mask, c);
            if (!mask_has(prog->archetypes.items[a], c)
                && !(sparse && mask_has(prog->possible.items[a], c))) continue;
            number(w, c);
            number(w, sparse); // A presence byte precedes this component value.
            recipient_schema_type(w, &schema, (type){TY_COMPONENT, prog->components.items[c]});
        }
        number(w, UINT64_MAX);
    }
    number(w, UINT64_MAX);
    for (int id = 0; id < schema.types.count; id++) {
        const type t = schema.types.items[id];
        number(w, id + 1);
        number(w, t.kind);
        if (t.kind == TY_RECORD && t.decl->array_of) {
            number(w, t.decl->array_length);
            recipient_schema_type(w, &schema, (type){TY_RECORD, t.decl->array_of});
        } else if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT
            || t.kind == TY_EVENT || t.kind == TY_RECORD) {
            for (int k = 0; k < t.decl->fields.count; k++) {
                const field *f = &t.decl->fields.items[k];
                if (f->typed || (f->hidden && t.decl == prog->visibility)) continue;
                text(w, f->name);
                recipient_schema_type(w, &schema, f->type);
            }
            number(w, UINT64_MAX);
        } else if (t.kind == TY_ARRAY) {
            number(w, t.decl->array_length);
            recipient_schema_type(w, &schema, t.decl->fields.items[0].type);
        } else if (t.kind == TY_LIST || t.kind == TY_GRID || t.kind == TY_MAP || t.kind == TY_SET) {
            if (t.kind == TY_GRID) number(w, t.decl->dims);
            for (int k = 0; k < t.decl->fields.count; k++) recipient_schema_type(w, &schema, t.decl->fields.items[k].type);
            number(w, UINT64_MAX);
        } else if (t.kind != TY_STRING && t.kind != TY_RESIDENT) {
            // Only POD leaves are copied at their raw width. Logical records
            // recurse fields and must not fingerprint host pointer padding.
            number(w, type_layout(t).size);
        }
    }
    number(w, UINT64_MAX);
}

// Only visibility games put the server's listener journals on the wire. The
// wire contract depends on filters, payload/query layout and listener bit order,
// not on local handler bodies, local state or presentation-only helpers. Keep
// this surface aligned with listener_runs_for, heard_data, collect_heard_rows
// and gen_hear in codegen.c. A query's binding/filter order also fixes its row
// layout; the global listener order fixes shared query-record IDs.
static bool listener_wire_parameter(const param *p)
{
    if (p->type.kind == TY_QUERY) return p->query_rows && !p->query_local;
    return !p->placement_local && p->type.decl && !p->type.decl->is_local
        && (p->type.kind == TY_EVENT || p->type.kind == TY_COMPONENT || p->type.kind == TY_SINGLETON);
}

// Which scenes' entities a listener or its query takes: nothing where it names none
static void listener_wire_scenes(asset_usage *w, const scene_filters *scenes)
{
    if (!scenes->in.count && !scenes->out.count) return;
    ctext(w, "scenes");
    number(w, scenes->in.count);
    for (int i = 0; i < scenes->in.count; i++) number(w, scenes->in.items[i]->index);
    number(w, scenes->out.count);
    for (int i = 0; i < scenes->out.count; i++) number(w, scenes->out.items[i]->index);
}

static void listener_wire_parameters(asset_usage *w, const param *items, const int count, const bool query)
{
    int kept = 0;
    for (int i = 0; i < count; i++) if (query || listener_wire_parameter(&items[i])) kept++;
    number(w, kept);
    for (int i = 0; i < count; i++) {
        const param *p = &items[i];
        if (!query && !listener_wire_parameter(p)) continue;
        // Read and mut both carry the same match payload; mut only permits local writes.
        number(w, p->mode == PARAM_MUT ? PARAM_READ : p->mode);
        number(w, p->ownership);
        number(w, p->verified);
        if (p->type.kind == TY_QUERY) {
            number(w, p->query_rows);
            number(w, p->query_local);
            components(w, p->query_need_mask);
            components(w, p->query_without_mask);
            listener_wire_scenes(w, &p->query_scenes);
            listener_wire_parameters(w, p->query.items, p->query.count, true);
        } else value_type(w, p->type);
    }
}

// Both `--embed` and `--embedded-clients` (`--embed-players`) synthesize the same embed taps
// (add_embed_taps in compile.c), so both journal and hash the exact same listener wire layout.
static void listener_wire(asset_usage *w)
{
    ctext(w, "Purr recipient listener journals 1");
    int count = 0;
    for (int i = 0; i < w->prog->handlers.count; i++) {
        const decl *h = w->prog->handlers.items[i];
        if (h->listens) count++;
    }
    number(w, count);
    for (int i = 0; i < w->prog->handlers.count; i++) {
        const decl *h = w->prog->handlers.items[i];
        if (!h->listens) continue;
        text(w, h->qualified); // gen_hear includes names in PURR_HEARD_BUILD.
        queue(w, USAGE_DECL, h->event);
        number(w, h->listens_verified);
        number(w, h->per_entity);
        components(w, h->need_mask);
        components(w, h->without_mask);
        listener_wire_scenes(w, &h->scenes);
        listener_wire_parameters(w, h->params.items, h->params.count, false);
    }
}

static void declaration(asset_usage *w, const decl *d)
{
    number(w, d->kind);
    text(w, d->qualified);
    number(w, d->is_scene);
    if (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON || d->kind == DECL_EVENT)
        number(w, d->kind == DECL_SINGLETON && !d->is_local ? d->match_singleton_index : d->index);
    number(w, d->is_sparse);
    number(w, d->visibility_optional);
    number(w, d->is_extern);
    number(w, d->extern_system);
    number(w, d->by_chunk);
    number(w, d->rests);
    if (d->is_extern || d->extern_system) ctext(w, d->c_name);
    number(w, d->array_length);
    number(w, d->dims);
    number(w, d->is_set);
    number(w, d->is_command);
    number(w, d->asset_animation_index);
    number(w, d->width);
    number(w, d->is_mut_method);
    number(w, d->is_operator);
    number(w, d->op);
    number(w, d->is_async);
    number(w, d->per_entity);
    number(w, d->channel);
    number(w, d->unordered);
    queue(w, USAGE_DECL, d->order_enum);
    number(w, d->order_offset);
    if (d->order_member) text(w, d->order_member->name);
    else text(w, (str){0});
    number(w, d->after.count);
    for (int i = 0; i < d->after.count; i++) queue(w, USAGE_DECL, d->after.items[i]);
    value_type(w, d->fails);
    value_type(w, d->result);
    queue(w, USAGE_DECL, d->array_of);
    queue(w, USAGE_DECL, d->optional_of);
    queue(w, USAGE_DECL, d->asset_ref_of);
    queue(w, USAGE_DECL, d->event);
    // Which declarations have content is the code's part, so that the two parts together say all of it
    number(w, (d->asset != NULL) | (d->built != NULL) << 1);
    if (w->hash && d->asset) {
        w->content = true; // What the asset is, its files' bytes: the assets' part (program_simulation_digests)
        const asset_value *a = d->asset;
        number(w, a->kind);
        number(w, a->many);
        number(w, a->is_map);
        number(w, a->count);
        for (int i = 0; i < a->count; i++) {
            const asset_match *m = &a->items[i];
            ctext(w, m->key);
            add(w, m->hash, 32);
            // Imported side buffers and decoded canonical models participate too.
            // (the model's digest, worked out once however many declarations and passes ask: megabytes each)
            if (m->skinned) {
                uint8_t model[32];
                asset_bytes_hash(m->skinned, m->skinned_size, model);
                add(w, model, sizeof model);
            }
            for (int k = 0; k < m->side_count; k++) {
                // A rig's files are beside every animation made for it: each is asked for once for the walk. Its
                // SHA-256 is what reading it as an asset's file gives, so one the game's record has isn't read
                const side_digest *had = NULL;
                for (int n = 0; n < w->sides.count && !had; n++) {
                    if (strcmp(w->sides.items[n].path, m->sides[k]) == 0) had = &w->sides.items[n];
                }
                if (had) {
                    add(w, had->digest, sizeof had->digest);
                    continue;
                }
                side_digest made = {m->sides[k], {0}};
                const bool read = asset_file_hash(m->sides[k], made.digest);
                if (!read) {
                    diag_error_rule(d->at, "can't read '%s', which this asset needs", m->sides[k]);
                    purr_sha256_of("", 0, made.digest); // As a file that couldn't be opened hashed: nothing
                }
                add(w, made.digest, sizeof made.digest);
                if (read) vec_push(w->sides, made); // One that couldn't be read says so for each asset it's beside
            }
        }
        w->content = false;
    }
    // A match can receive an opaque asset reference through an input/command.
    // Its value can select any matching declaration, including one named only
    // by a client's UI; retain the complete resolver domain for that type.
    if (w->server && d->asset_ref_of) {
        for (int i = 0; i < w->prog->assets.count; i++) {
            const decl *asset = w->prog->assets.items[i];
            type value = asset->return_type;
            if (value.kind == TY_LIST || value.kind == TY_MAP)
                value = value.decl->fields.items[value.kind == TY_MAP ? 1 : 0].type;
            if (type_asset_reference_accepts(d, value)) use_asset(w, asset);
        }
    }
    // What build code made is the value, and the code that made it is what made it so; a game's pack has what it made,
    // not what that code read, which only the build program has (strip_assets)
    if (w->hash) queue(w, USAGE_DECL, d->build_fn);
    if (w->hash && d->built) {
        w->content = true;
        add(w, d->built->hash, sizeof d->built->hash);
        w->content = false;
    }
    value_type(w, d->return_type);
    value_type(w, d->skin_vertex);
    if (!w->server) queue(w, USAGE_DECL, d->local_part);
    if (!w->server) queue(w, USAGE_DECL, d->interpolate);
    // (Not build code's, which build_fn has, nor a long list constant's numbers, which are its asset's: hashed as that)
    const bool packed = d->kind == DECL_CONST && d->asset && !d->build_fn;
    if (!packed && (!d->build_fn || w->hash)) queue(w, USAGE_EXPR, d->value);
    if (!w->server || d->kind != DECL_INPUT) queue(w, USAGE_STMT, d->body);
    queue(w, USAGE_STMT, d->sanitize);
    if (!w->server || w->hash) queue(w, USAGE_STMT, d->extrapolate);
    parameters(w, d->params.items, d->params.count);
    attributes(w, d->attributes.items, d->attributes.count);
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (w->server && f->is_local) continue;
        text(w, f->name);
        value_type(w, f->type);
        queue(w, USAGE_EXPR, f->default_value);
        attributes(w, f->attributes.items, f->attributes.count);
    }
    number(w, UINT64_MAX);
    if (!w->server) for (int i = 0; i < d->methods.count; i++) queue(w, USAGE_DECL, d->methods.items[i]);
    number(w, d->members.count);
    for (int i = 0; i < d->members.count; i++) {
        text(w, d->members.items[i].name);
        queue(w, USAGE_EXPR, d->members.items[i].value);
    }
    number(w, d->handlers.count);
    for (int i = 0; i < d->handlers.count; i++) queue(w, USAGE_DECL, d->handlers.items[i]);
}

static void expression(asset_usage *w, const expr *e)
{
    if (e->task_source) { queue(w, USAGE_EXPR, e->task_source); return; }
    number(w, e->kind);
    if (w->build && e->kind == E_MEMBER && e->field && w->prog->object_constants && e->object->type.decl == w->prog->object_constants) {
        queue(w, USAGE_EXPR, e->field->default_value); // A constant the match has an object of: that one, and none of the others
        return;
    }
    value_type(w, e->type);
    text(w, e->text);
    text(w, e->local && e->local->discard ? (str){0} : e->name);
    text(w, e->member);
    number(w, (uint64_t)e->int_value);
    uint32_t bits;
    memcpy(&bits, &e->float_value, sizeof bits);
    number(w, bits);
    number(w, e->bool_value);
    number(w, e->is_long);
    number(w, e->bind);
    number(w, e->edge);
    number(w, e->swizzle_len);
    for (int i = 0; i < e->swizzle_len; i++) number(w, e->swizzle[i]);
    ctext(w, e->c_constant);
    ctext(w, e->c_callee);
    ctext(w, e->c_pack);
    number(w, e->call);
    number(w, e->ctor);
    number(w, e->op);
    number(w, e->postfix);
    number(w, e->skin_operation);
    number(w, e->visibility_operation);
    number(w, e->asset_reference);
    number(w, e->asset_ref_value);
    number(w, e->is_out);
    number(w, e->looks_for);
    text(w, e->pattern);
    text(w, e->type_arg);
    number(w, e->arg_order.count);
    for (int i = 0; i < e->arg_order.count; i++) number(w, e->arg_order.items[i]);
    number(w, e->parts.count);
    for (int i = 0; i < e->parts.count; i++) text(w, e->parts.items[i]);
    number(w, e->formats.count);
    for (int i = 0; i < e->formats.count; i++) text(w, e->formats.items[i]);
    // Bindings and field positions are edges, never source addresses.
    if (e->param) { text(w, e->param->name); value_type(w, e->param->type); }
    else text(w, (str){0});
    queue(w, USAGE_STMT, e->local);
    if (e->field) { text(w, e->field->name); value_type(w, e->field->type); }
    else text(w, (str){0});
    if (e->enum_member) text(w, e->enum_member->name);
    else text(w, (str){0});
    if (e->prefab) {
        number(w, e->prefab->load);
        number(w, e->prefab->entities.count);
        for (int i = 0; i < e->prefab->entities.count; i++) {
            number(w, e->prefab->entities.items[i].parent);
            queue(w, USAGE_EXPR, e->prefab->entities.items[i].spawn);
        }
    }
    // A Spawn through a value: each prefab it can make (check_prefab_choice)
    for (int i = 0; i < e->prefab_choices.count; i++) queue(w, USAGE_EXPR, e->prefab_choices.items[i]);
    // A data field is a switch over its rows. Walk just that column,
    // including assets reached indirectly (e.g. Animator.Clip.samples).
    if (e->data_field && e->object && e->object->type.decl) {
        const decl *rows = e->object->type.decl;
        const field *f = e->data_field;
        text(w, f->name);
        if (insert(&w->data_fields, f)) {
            number(w, rows->data_rows.count);
            for (int r = 0; r < rows->data_rows.count; ++r) {
                const expr *row = rows->data_rows.items[r]->value;
                const expr *value = f->default_value;
                for (int j = 0; j < row->inits.count; ++j)
                    if (row->inits.items[j].field == f) value = row->inits.items[j].value;
                queue(w, USAGE_EXPR, value);
            }
        }
    }
    if (e->bind == BIND_ASSET) use_asset(w, e->constant);
    else if (e->bind == BIND_CONST) {
        // A list build code made is the pack's, as an asset is (build_code.c)
        if (e->constant && e->constant->build_fn && e->constant->asset) insert(&w->used, e->constant);
        queue(w, USAGE_DECL, e->constant);
    }
    queue(w, USAGE_DECL, e->type.decl);
    queue(w, USAGE_DECL, e->type_decl);
    queue(w, USAGE_DECL, e->method);
    queue(w, USAGE_EXPR, e->object);
    queue(w, USAGE_EXPR, e->lhs);
    queue(w, USAGE_EXPR, e->rhs);
    queue(w, USAGE_EXPR, e->cond);
    if (e->priority_arg) queue(w, USAGE_EXPR, e->priority_arg); // A worker call's `priority:`: a call without one adds nothing
    number(w, e->args.count);
    for (int i = 0; i < e->args.count; i++) queue(w, USAGE_EXPR, e->args.items[i]);
    number(w, e->written.count);
    for (int i = 0; i < e->written.count; i++) queue(w, USAGE_EXPR, e->written.items[i]);
    number(w, e->inits.count);
    for (int i = 0; i < e->inits.count; i++) {
        text(w, e->inits.items[i].name);
        queue(w, USAGE_EXPR, e->inits.items[i].value);
    }
    queue(w, USAGE_STMT, e->compare[0]);
    queue(w, USAGE_STMT, e->compare[1]);
    queue(w, USAGE_STMT, e->binding);
    queue(w, USAGE_STMT, e->out_local);
    queue(w, USAGE_STMT, e->step);
    queue(w, USAGE_STMT, e->block);
}

static void statement(asset_usage *w, const stmt *s)
{
    number(w, s->kind);
    // Discard storage has compiler-generated names containing source positions.
    // Its graph edges/order carry identity; moving it does not change simulation.
    text(w, s->discard ? (str){0} : s->name);
    number(w, s->is_mut);
    number(w, s->out_decl);
    number(w, s->delayed);
    number(w, s->discard);
    number(w, s->op);
    number(w, s->parallel);
    number(w, s->windowed);
    for (int i = 0; i < 3; i++) {
        number(w, s->block[i]); number(w, s->window_lo[i]); number(w, s->window_hi[i]);
    }
    value_type(w, s->type);
    queue(w, USAGE_DECL, s->operator_decl);
    queue(w, USAGE_EXPR, s->cond);
    queue(w, USAGE_EXPR, s->value);
    queue(w, USAGE_EXPR, s->target);
    queue(w, USAGE_EXPR, s->by);
    queue(w, USAGE_EXPR, s->offset);
    queue(w, USAGE_STMT, s->then_stmt);
    queue(w, USAGE_STMT, s->else_stmt);
    queue(w, USAGE_STMT, s->init);
    queue(w, USAGE_STMT, s->step);
    number(w, s->stmts.count);
    for (int i = 0; i < s->stmts.count; i++) queue(w, USAGE_STMT, s->stmts.items[i]);
    number(w, s->cases.count);
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *c = &s->cases.items[i];
        number(w, c->labels.count);
        for (int k = 0; k < c->labels.count; k++) queue(w, USAGE_EXPR, c->labels.items[k]);
        number(w, c->body.count);
        for (int k = 0; k < c->body.count; k++) queue(w, USAGE_STMT, c->body.items[k]);
    }
}

static void strip_assets(program *prog, const bool server)
{
    if (!prog->assets.count) return;
    asset_usage w = {.server = server, .prog = prog};
    if (prog->startup_create) queue(&w, USAGE_DECL, prog->startup_create);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (server) {
            if (!d->is_local && !d->is_view && !d->is_filter && (d->kind == DECL_SYSTEM || (d->kind == DECL_COMPONENT && d->is_scene)
                || d->kind == DECL_SINGLETON || d->kind == DECL_INPUT
                || d->kind == DECL_EVENT)) queue(&w, USAGE_DECL, d);
        } else if (d->kind != DECL_ASSET && !d->is_build) queue(&w, USAGE_DECL, d); // Build code isn't the game's
    }
    if (!server) {
        for (int i = 0; i < prog->local_parts.count; i++) queue(&w, USAGE_DECL, prog->local_parts.items[i]);
        // Generated type helpers may evaluate defaults without an explicit
        // expression at the call site (TryGet, out results and runtime Decode).
        for (int i = 0; i < prog->structs.count; i++) queue(&w, USAGE_DECL, prog->structs.items[i]);
        for (int i = 0; i < prog->lists.count; i++) queue(&w, USAGE_DECL, prog->lists.items[i]);
        for (int i = 0; i < prog->maps.count; i++) queue(&w, USAGE_DECL, prog->maps.items[i]);
        for (int i = 0; i < prog->arrays.count; i++) queue(&w, USAGE_DECL, prog->arrays.items[i]);
        for (int i = 0; i < prog->skinned_types.count; i++) queue(&w, USAGE_DECL, prog->skinned_types.items[i]);
    }
    while (w.pending.count) {
        const usage_node n = w.pending.items[--w.pending.count];
        if (n.kind == USAGE_DECL) declaration(&w, n.value);
        else if (n.kind == USAGE_EXPR) expression(&w, n.value);
        else statement(&w, n.value);
    }
    int count = 0;
    for (int i = 0; i < prog->assets.count; i++) {
        decl *d = prog->assets.items[i];
        const bool used = contains(&w.used, d);
        if (server) d->server_asset = used;
        if (used) prog->assets.items[count++] = d;
    }
    prog->assets.count = count;
}

void program_strip_unused_assets(program *prog) { strip_assets(prog, false); }
void program_strip_server_assets(program *prog) { strip_assets(prog, true); }

void program_strip_build_assets(program *prog)
{
    if (!prog->assets.count) return;
    // What build code's program runs: each root's code, and what that reaches. Marked as a server's are
    // (decl.server_asset), so codegen declares the others without loading them
    asset_usage w = {.prog = prog};
    for (int i = 0; i < prog->build_roots.count; i++) queue(&w, USAGE_DECL, prog->build_roots.items[i]->build_fn);
    while (w.pending.count) {
        const usage_node n = w.pending.items[--w.pending.count];
        if (n.kind == USAGE_DECL) declaration(&w, n.value);
        else if (n.kind == USAGE_EXPR) expression(&w, n.value);
        else statement(&w, n.value);
    }
    int count = 0;
    for (int i = 0; i < prog->assets.count; i++) {
        decl *d = prog->assets.items[i];
        d->server_asset = contains(&w.used, d);
        if (d->server_asset) prog->assets.items[count++] = d;
    }
    prog->assets.count = count;
}

bool program_simulation_id(const program *prog, uint8_t out[32], const bool conservative_assets)
{
    uint8_t code[32], assets[32];
    return program_simulation_digests(prog, out, conservative_assets, code, assets);
}

bool program_simulation_digests(const program *prog, uint8_t out[32], const bool conservative_assets, uint8_t code[32],
                                 uint8_t assets[32])
{
    purr_sha256 hash, content;
    purr_sha256_init(&hash);
    purr_sha256_init(&content);
    uint8_t buffer[GRAPH_BUFFER];
    asset_usage w = {.server = true, .prog = prog, .hash = &hash, .assets = &content, .buffer = buffer};
    // purr's version and sources are the identity's other part (codegen.c, simulation_identity)
    ctext(&w, "Purr simulation graph 4");
    number(&w, prog->tick_rate);
    number(&w, prog->max_players);
    uint32_t rewind;
    memcpy(&rewind, &prog->max_rewind, sizeof rewind);
    number(&w, rewind);
    // Which way the world's axes go and how long a meter is: with another, one match would be shown two ways
    uint32_t meter;
    memcpy(&meter, &prog->meter, sizeof meter);
    number(&w, meter);
    number(&w, (uint32_t)prog->z_up | (uint32_t)prog->right_handed << 1 | (uint32_t)prog->y_down << 2);
    number(&w, prog->host_migration);
    number(&w, prog->owners_alone);
    number(&w, prog->delay_prediction);
    number(&w, prog->late_inputs); // A room's players all hear the others early, or none does
    number(&w, prog->visibility_state != NULL);
    if (prog->visibility_state) { recipient_state_schema(&w); listener_wire(&w); }
    if (prog->shards) { // What the shards tell each other is of the match's state, and part of it is there for local handlers
        for (int i = 0; i < prog->events.count; i++) number(&w, shard_heard_by_all(prog, prog->events.items[i]));
    }
    number(&w, prog->start_scenes.count);
    for (int i = 0; i < prog->start_scenes.count; i++) queue(&w, USAGE_DECL, prog->start_scenes.items[i]);
    if (prog->startup) queue(&w, USAGE_DECL, prog->startup_create ? prog->startup_create : prog->startup);
    for (int i = 0; i < DEVICE_WORDS; i++) number(&w, prog->device_uses[i]);
    for (int i = 0; i < prog->archetypes.count; i++) {
        if (prog->archetype_local.items[i]) continue;
        number(&w, i);
        components(&w, prog->archetypes.items[i]);
        components(&w, prog->possible.items[i]);
        // This is arch_stores in codegen.c: sparse columns remain physical
        // storage even though they are absent from the solid archetype mask.
        // Match the canonical codec's component order and presence-byte shape,
        // including targets named only by an otherwise unreachable helper.
        for (int c = 0; c < prog->components.count; c++) {
            const bool sparse = mask_has(prog->sparse_mask, c);
            if (!mask_has(prog->archetypes.items[i], c)
                && !(sparse && mask_has(prog->possible.items[i], c))) continue;
            number(&w, c);
            number(&w, sparse);
            queue(&w, USAGE_DECL, prog->components.items[c]);
        }
        number(&w, UINT64_MAX);
    }
    number(&w, UINT64_MAX);
    // All match schemas participate, even if currently uninstantiated. Native
    // extern code can use them; component and command declaration order is wire ABI.
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!d->is_local && !d->is_view && !d->is_filter && (d->kind == DECL_COMPONENT || d->kind == DECL_SYSTEM
            || d->kind == DECL_SINGLETON || d->kind == DECL_INPUT || d->kind == DECL_EVENT))
            queue(&w, USAGE_DECL, d);
    }
    number(&w, UINT64_MAX);
    // Custom C can read packed assets without a Purr reference. Until it can
    // declare a narrower capability, every asset is a compatibility input.
    if (conservative_assets) {
        for (int i = 0; i < prog->assets.count; i++) use_asset(&w, prog->assets.items[i]);
    }
    for (int at = 0; at < w.pending.count; at++) {
        const usage_node n = w.pending.items[at];
        number(&w, at + 1);
        number(&w, n.kind);
        if (n.kind == USAGE_DECL) declaration(&w, n.value);
        else if (n.kind == USAGE_EXPR) expression(&w, n.value);
        else statement(&w, n.value);
    }
    graph_flush(&w);
    purr_sha256_end(&hash, code);
    purr_sha256_end(&content, assets);
    // Every byte was hashed once, into one part or the other: the whole is the two
    purr_sha256_init(&hash);
    purr_sha256_add(&hash, code, 32);
    purr_sha256_add(&hash, assets, 32);
    purr_sha256_end(&hash, out);
    return w.used.count != 0;
}

// A constant's value: what's in it, through the constants and the rows of data it names. Of a type it says no more than its
// name, as what's added to one changes no value that has none of it.
static void said(asset_usage *w, const expr *e);

static void said_fields(asset_usage *w, const decl *d, const field_init *inits, const int count)
{
    text(w, d->qualified);
    if (count == 1 && !inits[0].field && !inits[0].name.len) { // An object of a value, or a value of an object
        said(w, inits[0].value);
        return;
    }
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const expr *value = d->optional_of ? NULL : f->default_value;
        for (int k = 0; k < count; k++) if (inits[k].field == f) value = inits[k].value;
        const decl *in = !value && !d->optional_of && f->type.kind == TY_STRUCT && (always_object(f->type.decl) || !f->type.decl->is_shared) ? f->type.decl : NULL;
        if (!value && !in) continue;
        text(w, f->name);
        if (value) said(w, value);
        else said_fields(w, in, NULL, 0);
    }
    text(w, (str){0});
}

static void said_type(asset_usage *w, const type t)
{
    number(w, t.kind);
    text(w, t.decl ? t.decl->qualified : (str){0});
}

static const expr *behind(const expr *e)
{
    while (e && e->bind == BIND_CONST && e->constant && e->constant->value && !e->constant->asset && !e->constant->build_fn) e = e->constant->value;
    return e;
}

// What a row of data has in `f`: `row` names it. NULL: its type's default
static const expr *row_value(const expr *row, const field *f)
{
    row = behind(row);
    if (!row || !row->enum_member) return NULL;
    const decl *d = row->type.decl;
    const int at = (int)(row->enum_member - d->members.items) - 1; // (The first is no row)
    if (at < 0 || at >= d->data_rows.count) return NULL;
    const expr *of = d->data_rows.items[at]->value, *value = f->default_value;
    for (int i = 0; i < of->inits.count; i++) if (of->inits.items[i].field == f) value = of->inits.items[i].value;
    return value;
}

static void said(asset_usage *w, const expr *e)
{
    if (!e) {
        number(w, 0);
        return;
    }
    if (e->method && !e->method->is_operator) { // A value made one of objects, by the compiler's own code (objects_values.inc)
        for (int i = 0; i < e->args.count; i++) said(w, e->args.items[i]);
        return;
    }
    number(w, (uint64_t)e->kind + 1u);
    said_type(w, e->type);
    if (e->bind == BIND_ASSET || (e->bind == BIND_CONST && e->constant)) {
        const decl *k = e->constant;
        text(w, k->kept_as || k->kind == DECL_ASSET ? k->qualified : (str){0}); // (The object itself, or the file, whatever is in it)
        if (k->kind == DECL_ASSET) return;
        if (k->built) add(w, k->built->hash, sizeof k->built->hash);
        else if (k->asset) for (int i = 0; i < k->asset->count; i++) add(w, k->asset->items[i].hash, 32);
        else said(w, k->value);
        return;
    }
    if (e->kind == E_MEMBER && e->data_field && e->object) {
        number(w, e->data_field->kept_as != 0);
        if (e->data_field->kept_as) said(w, behind(e->object)); // Which row's object
        const expr *value = row_value(e->object, e->data_field);
        if (value) said(w, value);
        else if (e->type.kind == TY_STRUCT) said_fields(w, e->type.decl, NULL, 0);
        return;
    }
    if (e->kind == E_LITERAL && e->type_decl) {
        said_fields(w, e->type_decl, e->inits.items, e->inits.count);
        return;
    }
    if (e->kind == E_DEFAULT) {
        if (e->type.kind == TY_STRUCT) said_fields(w, e->type.decl, NULL, 0);
        return;
    }
    text(w, e->text);
    text(w, e->name);
    text(w, e->member);
    number(w, (uint64_t)e->int_value);
    uint32_t bits;
    memcpy(&bits, &e->float_value, sizeof bits);
    number(w, bits);
    number(w, e->bool_value | e->is_long << 1 | e->is_char << 2 | e->is_double << 3 | e->is_degrees << 4);
    ctext(w, e->c_constant);
    ctext(w, e->c_callee);
    number(w, e->call);
    number(w, e->ctor);
    number(w, e->op);
    number(w, e->swizzle_len);
    for (int i = 0; i < e->swizzle_len; i++) number(w, e->swizzle[i]);
    if (e->enum_member) {
        text(w, e->enum_member->name);
        number(w, (uint64_t)e->enum_member->number); // (One made a number, `(int)Color.Red`)
    }
    if (e->type_decl) text(w, e->type_decl->qualified);
    queue(w, USAGE_DECL, e->method); // An operator of a type's: its code (program_value_said)
    number(w, e->parts.count);
    for (int i = 0; i < e->parts.count; i++) text(w, e->parts.items[i]);
    if (e->object && !(e->object->bind == BIND_TYPE)) said(w, e->object);
    if (e->lhs) said(w, e->lhs);
    if (e->rhs) said(w, e->rhs);
    if (e->cond) said(w, e->cond);
    number(w, e->args.count);
    for (int i = 0; i < e->args.count; i++) said(w, e->args.items[i]);
}

uint64_t program_value_said(const program *prog, const expr *e, const decl *made)
{
    purr_sha256 hash;
    purr_sha256_init(&hash);
    uint8_t buffer[GRAPH_BUFFER], out[32];
    asset_usage w = {.server = true, .prog = prog, .hash = &hash, .buffer = buffer, .build = true};
    said(&w, e);
    queue(&w, USAGE_DECL, made);
    for (int at = 0; at < w.pending.count; at++) {
        const usage_node n = w.pending.items[at];
        number(&w, n.kind);
        if (n.kind == USAGE_DECL) declaration(&w, n.value);
        else if (n.kind == USAGE_EXPR) expression(&w, n.value);
        else statement(&w, n.value);
    }
    graph_flush(&w);
    purr_sha256_end(&hash, out);
    uint64_t number = 0;
    for (int i = 0; i < 8; i++) number = number << 8 | out[i];
    return number;
}

void program_build_key(const program *prog, const decl *root, uint8_t out[32], const decl ***reads, int *read_count)
{
    purr_sha256 hash;
    purr_sha256_init(&hash);
    uint8_t buffer[GRAPH_BUFFER];
    asset_usage w = {.prog = prog, .hash = &hash, .buffer = buffer, .build = true};
    ctext(&w, "Purr build code 4");
    ctext(&w, purr_version_text());
    ctext(&w, purr_simulation_runtime());
    queue(&w, USAGE_DECL, root);
    VEC(const decl *) found = {0};
    for (int at = 0; at < w.pending.count; at++) {
        const usage_node n = w.pending.items[at];
        number(&w, at + 1);
        number(&w, n.kind);
        if (n.kind == USAGE_DECL) {
            const decl *d = n.value;
            if (d && d != root && d->build_fn && (d->kind == DECL_ASSET || d->kind == DECL_CONST)) vec_push(found, d);
            declaration(&w, d);
        } else if (n.kind == USAGE_EXPR) expression(&w, n.value);
        else statement(&w, n.value);
    }
    graph_flush(&w);
    purr_sha256_end(&hash, out);
    *reads = found.items;
    *read_count = found.count;
}
