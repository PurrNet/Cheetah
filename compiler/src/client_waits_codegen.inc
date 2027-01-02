// Which waits of the match a player is told, in a game that hides state, and
// what is told of one (purr/client_waits.h has what's alike for every game).
// Included by codegen.c before client_state_codegen.inc.
//
// A wait is told to a player who sees its object, each component of the object
// its code uses that the object has, the scene what it makes joins, all that
// what it still needs was worked out from (wait_values.h), and something that has
// each of the match's objects (shared structs) it still needs. What it still needs is
// where it stopped, until when it waits, its parameters and variables it reads
// again before it gives them another value, and how it numbers and rolls what it
// makes. A place it waits at is never told where it waits for something else than
// ticks or another task, or needs something that no entity's visibility says who
// may have: one player's machine then doesn't have the wait, or has the one its
// own ticks started, and what the wait does arrives in repairs.
//
// The handle of a kept task is the same on every machine (handles_by_start), and
// whoever is sent one is told what became of its task: that it waits, by the wait
// being told, and that it completed, and with what, after the waits. One a player
// is told neither of reads as cancelled there.

typedef VEC(kept_slot) kept_slots;

// Whether a value of type `t` means the same on another machine: no native state
static bool wait_type_tells(const type t, const int depth)
{
    if (t.kind == TY_RESIDENT || t.kind == TY_LOCAL_ENTITY || t.kind == TY_ACTION || t.kind == TY_WORLD || t.kind == TY_QUERY || depth > 16) return false;
    if (!t.decl || t.kind == TY_ENUM || t.kind == TY_ENTITY) return true;
    if (t.decl->is_shared) return true; // By its key, where the player has it: waits_ask_objects
    if (t.decl->task_handle) return !t.decl->task_local;
    if (depth && (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE)) return false;
    if (t.decl->array_of && !wait_type_tells((type){TY_RECORD, t.decl->array_of}, depth + 1)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (f->native || (!f->typed && !wait_type_tells(f->type, depth + 1))) return false;
    }
    return true;
}

// Whether a value of type `t` is entities and nothing else: each can be asked who sees it
static bool wait_only_entities(const type t)
{
    if (t.kind == TY_ENTITY) return true;
    return (t.kind == TY_OPTIONAL || t.kind == TY_ARRAY || t.kind == TY_LIST) && wait_only_entities(t.decl->fields.items[0].type);
}

// The async function a place waits for, whose frame is in the task's own; NULL where it waits for something else
static const task_info *wait_point_calls(gen *g, const wait_point *p)
{
    const expr *call = p->await && !p->a_tick ? p->await->lhs : NULL;
    if (!call || call->call != CALL_FUNCTION || !call->method || !call->method->is_async || call->method->is_worker) return NULL;
    if (call->type.kind == TY_STRUCT && call->type.decl && call->type.decl->task_handle) return NULL;
    return task_of(g, call->method);
}

static bool wait_frame_told(gen *g, const task_info *ti);

// Whether the wait at the task's place `k` can be told, and with what (`needs`), to who sees which of its object's
// components (`own`)
static bool wait_point_told(gen *g, const task_info *ti, const int k, kept_slots *needs, comp_mask *own)
{
    const wait_point *p = &ti->points.items[k];
    const task_info *child = wait_point_calls(g, p);
    *own = mask_none();
    if (!p->await) return false;
    if (child) {
        if (!wait_frame_told(g, child)) return false;
    } else if (!p->a_tick) {
        const expr *call = p->await->lhs;
        if (!p->waits_for && (call->call != CALL_WAIT || call->storage_await || call->storage_flush || call->web_fetch)) return false;
        const value_from until = wait_value_amount(g->wait_values, p->await);
        if (until.other || until.row) return false;
        *own = until.own;
    }
    const decl *fn = ti->fn;
    kept_slots all = {0};
    bool heard = false;
    for (int i = 0; i < fn->params.count; i++) {
        const param *a = &fn->params.items[i];
        if (fn->kind == DECL_SYSTEM) heard |= (a->mode == PARAM_EVENT || a->mode == PARAM_SENDER) && wait_value_read(g->wait_values, p->await, a);
        else if (!a->task_ref && wait_value_read(g->wait_values, p->await, a))
            vec_push(all, ((kept_slot){mangle(a->name), a->type, wait_value_variable(g->wait_values, a)}));
    }
    if (heard) vec_push(all, ((kept_slot){"purr_event", (type){TY_EVENT, fn->event}, wait_value_event(g->wait_values, fn->event)}));
    for (int i = 0; i < p->kept.count; i++) vec_push(all, p->kept.items[i]);
    for (int i = 0; i < all.count; i++) {
        const kept_slot *s = &all.items[i];
        if (p->waits_for && strcmp(s->name, p->waits_for) == 0) all.items[i].from = wait_value_amount(g->wait_values, p->await); // (Judged above)
        if (s->from.other || !wait_type_tells(s->type, 0) || (s->from.row && !wait_only_entities(s->type))) return false;
        *own = mask_or(*own, s->from.own);
    }
    *needs = all;
    return true;
}

// Whether any place an async function or handler waits at can be told
static bool wait_frame_told(gen *g, const task_info *ti)
{
    for (int k = 0; k < ti->points.count; k++) {
        kept_slots needs = {0};
        comp_mask own;
        if (wait_point_told(g, ti, k, &needs, &own)) return true;
    }
    return false;
}

static bool result_told(gen *g, const decl *fn);

// Whether a slot of a frame, which has a T? as two fields, holds objects; the types those are in, added to `kinds`
static bool slot_objects(const type t, type_list *kinds)
{
    if (!slot_holds_object(t)) return false;
    if (t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) {
        if (kinds) vec_push(*kinds, t);
        return true;
    }
    for (int i = 0; kinds && i < t.decl->fields.count; i++) if (type_has_shared(t.decl->fields.items[i].type)) vec_push(*kinds, t.decl->fields.items[i].type);
    return true;
}

// Whether what's told of some wait, or of what a kept task gave, names objects: who may be told it goes by who has those
static bool waits_ask_objects(gen *g, type_list *kinds)
{
    bool any = false;
    for (int i = 0; g->wait_values && g->prog->uses_shared && i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (task_waits(ti->fn) && result_told(g, ti->fn) && ti->fn->result.kind != TY_VOID) any |= slot_objects(ti->fn->result, kinds);
        if (task_is_completion(ti->fn)) continue;
        for (int k = 0; k < ti->points.count; k++) {
            kept_slots needs = {0};
            comp_mask own;
            if (!wait_point_told(g, ti, k, &needs, &own)) continue;
            for (int n = 0; n < needs.count; n++) any |= slot_objects(needs.items[n].type, kinds);
        }
    }
    return any;
}

// The objects a slot holds, gone through (purr_client_had_of)
static void gen_slot_refs(gen *g, const kept_slot *s)
{
    sb *o = &g->c;
    sb place = {0};
    if (s->type.kind != TY_OPTIONAL && s->type.kind != TY_FAILABLE) {
        sb_printf(&place, "&f->%s", s->name);
        gen_refs_call(o, s->type, place.data, "        ");
        return;
    }
    for (int part = 0; part < s->type.decl->fields.count; part++) {
        const type t = s->type.decl->fields.items[part].type;
        if (!type_has_shared(t)) continue;
        sb at = {0};
        sb_printf(o, "        if (%sf->%s_ok)", part ? "!" : "", s->name);
        sb_printf(&at, "&f->%s_%s", s->name, part ? "error" : "value");
        gen_refs_call(o, t, at.data, " ");
    }
}

static bool wait_kind_told(gen *g, const task_info *ti)
{
    return g->wait_values && task_waits(ti->fn) && !ti->fn->server_only && wait_frame_told(g, ti);
}

// Whether some task of the match is kept, so its handle can be in what a player is sent
static bool handles_told(const gen *g)
{
    for (int i = 0; g->wait_values && g->prog->task_slots[0] && i < g->tasks.count; i++) {
        if (task_waits(g->tasks.items[i].fn) && g->tasks.items[i].fn->handles_tasks) return true;
    }
    return false;
}

// Whether a player is ever told anything of the match's tasks
static bool waits_told(gen *g)
{
    if (handles_told(g)) return true;
    for (int i = 0; g->wait_values && i < g->tasks.count; i++) if (wait_kind_told(g, &g->tasks.items[i])) return true;
    return false;
}

// Whether who may be told a wait of this frame goes by who sees the entities it names, or with `objects`, by who has those
static bool wait_frame_names(gen *g, const task_info *ti, const bool objects)
{
    for (int k = 0; k < ti->points.count; k++) {
        kept_slots needs = {0};
        comp_mask own;
        if (!wait_point_told(g, ti, k, &needs, &own)) continue;
        for (int i = 0; i < needs.count; i++) if (objects ? slot_holds_object(needs.items[i].type) : needs.items[i].from.row) return true;
        const task_info *child = wait_point_calls(g, &ti->points.items[k]);
        if (child && wait_frame_names(g, child, objects)) return true;
    }
    return false;
}

// Whether each entity in `place` (C, of type `t`) is one `recipient` sees, or null: false returns from the function
static void gen_wait_sees(gen *g, const type t, const char *place, const int depth)
{
    sb *o = &g->c;
    const type of = t.kind == TY_ENTITY ? t : t.decl->fields.items[0].type;
    char at[32];
    snprintf(at, sizeof at, "i%d", depth);
    sb inner = {0};
    if (t.kind == TY_ENTITY) {
        sb_printf(o, "        if (!purr_entity_is_null(%s) && !purr_visibility_entity(w, %s, recipient)) return false;\n", place, place);
    } else if (t.kind == TY_OPTIONAL) { // (A frame keeps a T? as two fields: add_task)
        sb_printf(o, "        if (%s_ok) {\n", place);
        sb_printf(&inner, "%s_value", place);
        gen_wait_sees(g, of, inner.data, depth + 1);
        sb_put(o, "        }\n");
    } else {
        if (t.kind == TY_ARRAY) sb_printf(o, "        for (int32_t %s = 0; %s < %d; %s++) {\n", at, at, t.decl->array_length, at);
        else sb_printf(o, "        for (int32_t %s = 0; %s < purr_list_count(%s); %s++) {\n", at, at, place, at);
        if (t.kind == TY_ARRAY) sb_printf(&inner, "%s.at[%s]", place, at);
        else sb_printf(&inner, "purr_list%d_get(%s, %s)", t.decl->index, place, at);
        gen_wait_sees(g, of, inner.data, depth + 1);
        sb_put(o, "        }\n");
    }
}

// The value codecs a slot's fields go through (frame_fields_for), registered
static void wait_slot_codecs(client_codec *codec, const type t)
{
    if (t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) {
        client_codec_type(codec, t);
        return;
    }
    for (int i = 0; i < t.decl->fields.count; i++) if (t.decl->fields.items[i].type.kind != TY_VOID) client_codec_type(codec, t.decl->fields.items[i].type);
}

// A slot written, or read
static void gen_wait_slot(gen *g, const kept_slot *s, const bool put)
{
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    const char *value = put ? "        purr_client_put%d(out, &f->%s, 0);\n" : "        if (!purr_client_get%d(in, &f->%s, PURR_IN_MATCH, 0, budget)) return false;\n";
    if (s->type.kind != TY_OPTIONAL && s->type.kind != TY_FAILABLE) {
        sb_printf(o, value, client_codec_id(codec, s->type), s->name);
        return;
    }
    const decl *r = s->type.decl;
    if (put) sb_printf(o, "        purr_write_u8(out, f->%s_ok);\n", s->name);
    else sb_printf(o, "        {\n            const uint8_t ok = purr_read_u8(in);\n            if (ok > 1u) return false;\n            f->%s_ok = ok;\n        }\n", s->name);
    for (int part = 0; part < r->fields.count; part++) {
        if (r->fields.items[part].type.kind == TY_VOID) continue;
        sb name = {0};
        sb_printf(&name, "%s_%s", s->name, part ? "error" : "value");
        sb_printf(o, "        if (%sf->%s_ok) {\n", part ? "!" : "", s->name);
        sb_printf(o, value, client_codec_id(codec, r->fields.items[part].type), name.data);
        sb_put(o, "        }\n");
    }
}

// An async function's or handler's frame: who may be told it, what is told of it, and reading that. After the frames
// of the async functions it awaits
static void gen_wait_frame(gen *g, const task_info *ti)
{
    sb *o = &g->c;
    const decl *fn = ti->fn;
    const char *frame = type_cname(ti->frame);
    sb_printf(o, "// " STR_FMT "'s waits\n", STR_ARG(fn->qualified));
    for (int step = 0; step < 3; step++) {
        const bool put = step == 1;
        if (step == 0) {
            sb_printf(o, "PURR_HELPER bool purr_wait_holds_%s(const purr_world *w, const %s *f, const purr_entity owner, const purr_player_id recipient)\n{\n"
                         "    (void)w;\n    (void)owner;\n    (void)recipient;\n", frame, frame);
        } else if (put) {
            sb_printf(o, "PURR_HELPER void purr_wait_put_%s(purr_writer *out, const %s *f, const int32_t now)\n{\n"
                         "    (void)now;\n    purr_write_varint(out, (uint32_t)f->purr_state);\n", frame, frame);
            if (fn->rolls) sb_printf(o, "    purr_client_put%d(out, &f->purr_dice, 0);\n", client_codec_id(&g->value_codec, (type){TY_STRUCT, g->prog->random}));
        } else {
            sb_printf(o, "PURR_HELPER bool purr_wait_get_%s(purr_reader *in, %s *f, const int32_t now, uint64_t *budget, int32_t *wake)\n{\n"
                         "    (void)now;\n    (void)budget;\n    (void)wake;\n    f->purr_state = (int32_t)purr_read_varint(in);\n", frame, frame);
            if (fn->rolls) sb_printf(o, "    if (!purr_client_get%d(in, &f->purr_dice, PURR_IN_MATCH, 0, budget)) return false;\n",
                                     client_codec_id(&g->value_codec, (type){TY_STRUCT, g->prog->random}));
        }
        sb_put(o, "    switch (f->purr_state) {\n");
        for (int k = 0; k < ti->points.count; k++) {
            kept_slots needs = {0};
            comp_mask own;
            if (!wait_point_told(g, ti, k, &needs, &own)) continue;
            const task_info *child = wait_point_calls(g, &ti->points.items[k]);
            sb inside = {0};
            if (child) sb_printf(&inside, "purr_await_%s", task_id(child->fn));
            const char *child_frame = child ? type_cname(child->frame) : NULL;
            sb_printf(o, "    case %d: {\n", k + 1);
            if (step == 0) {
                for (int c = 0; c < g->prog->components.count; c++) {
                    if (mask_has(own, c)) sb_printf(o, "        if (!purr_visibility_component(w, owner, %du, recipient)) return false; // " STR_FMT "\n",
                                                    c, STR_ARG(g->prog->components.items[c]->qualified));
                }
                for (int i = 0; i < needs.count; i++) {
                    if (!needs.items[i].from.row) continue;
                    sb place = {0};
                    sb_printf(&place, "f->%s", needs.items[i].name);
                    gen_wait_sees(g, needs.items[i].type, place.data, 0);
                }
                bool objects = false;
                for (int i = 0; i < needs.count; i++) {
                    if (!slot_holds_object(needs.items[i].type)) continue;
                    if (!objects) sb_put(o, "        purr_client_objects *const objects = purr_client_had_of(w, recipient);\n");
                    objects = true;
                    gen_slot_refs(g, &needs.items[i]);
                }
                if (objects) sb_put(o, "        if (!purr_client_had_all(objects)) return false;\n");
                if (child) sb_printf(o, "        return purr_wait_holds_%s(w, &f->%s, owner, recipient);\n    }\n", child_frame, inside.data);
                else sb_put(o, "        return true;\n    }\n");
                continue;
            }
            for (int i = 0; i < needs.count; i++) gen_wait_slot(g, &needs.items[i], put);
            if (child) {
                if (put) sb_printf(o, "        purr_write_u64(out, (uint64_t)f->%s.purr_cause_path);\n        purr_wait_put_%s(out, &f->%s, now);\n        break;\n    }\n",
                                   inside.data, child_frame, inside.data);
                else sb_printf(o, "        f->%s.purr_cause_path = (int64_t)purr_read_u64(in);\n        return purr_wait_get_%s(in, &f->%s, now, budget, wake);\n    }\n",
                               inside.data, child_frame, inside.data);
            } else if (ti->points.items[k].waits_for) { // It looks at every tick whether the other has ended
                if (put) sb_put(o, "        break;\n    }\n");
                else sb_printf(o, "        f->purr_waiting_id = f->%s.purr_id;\n        return !in->failed;\n    }\n", ti->points.items[k].waits_for);
            } else if (put) sb_put(o, "        purr_write_varint(out, (uint32_t)f->purr_until - (uint32_t)now);\n        break;\n    }\n");
            else sb_put(o, "        *wake = f->purr_until = (int32_t)(purr_read_varint(in) + (uint32_t)now);\n        return !in->failed;\n    }\n");
        }
        sb_printf(o, "    default: %s;\n    }\n}\n\n", put ? "break" : "return false");
    }
}

// Whether a player can be told that a kept task completed: where it gives a value, one that who may have can be said
static bool result_told(gen *g, const decl *fn)
{
    if (!fn->is_async || !fn->handles_tasks) return false;
    if (fn->result.kind == TY_VOID) return true;
    const value_from from = wait_value_result(g->wait_values, fn);
    return !from.other && wait_type_tells(fn->result, 0) && (!from.row || wait_only_entities(fn->result));
}

// The kept tasks that completed, of the handles in what a player is sent (purr_client_noting): with what they gave
static void gen_client_ended(gen *g)
{
    if (!handles_told(g)) return;
    sb *o = &g->c;
    const char *slot = task_slot_name(g, false);
    bool any = false;
    for (int i = 0; i < g->tasks.count; i++) any |= task_waits(g->tasks.items[i].fn) && result_told(g, g->tasks.items[i].fn);
    sb_printf(o, "// A handle's slot, where its task completed; or NULL\n"
                 "PURR_HELPER const %s *purr_client_completed(const purr_world *w, const int64_t handle)\n{\n"
                 "    const %s *v = purr_task_match_read(w, handle, 0);\n"
                 "    return v && v->state == 2 && purr_task_match_valid(w, v, 0) ? v : NULL;\n}\n\n", slot, slot);
    // Who may be told: whoever sees the handle, and what the value it gave was worked out from. What a player's own
    // machine has, it may have
    sb_printf(o, "PURR_HELPER bool purr_client_completed_told(const purr_world *w, const %s *v, const purr_player_id recipient, uint32_t *kind)\n{\n"
                 "    (void)w;\n    (void)recipient;\n%s    switch (v->code) {\n", slot, any ? "" : "    (void)kind;\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (!task_waits(fn) || !result_told(g, fn)) continue;
        const char *result = task_id(fn->task_result_store);
        sb_printf(o, "    case INT64_C(%llu): {\n        *kind = %du;\n", (unsigned long long)task_code(fn), i);
        const value_from from = fn->result.kind == TY_VOID ? (value_from){0} : wait_value_result(g->wait_values, fn);
        bool asks = from.row;
        const bool objects = fn->result.kind != TY_VOID && slot_holds_object(fn->result);
        for (int c = 0; c < g->prog->components.count; c++) asks |= mask_has(from.own, c);
        if (asks || objects) {
            sb_printf(o, "        const %s *f = &((const purr_task_%s *)purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)v->row, 0))->frame;\n",
                      type_cname(task_of(g, fn->task_result_store)->frame), result, result, result);
            if (objects) { // (Also there: it may have let go of one that the world it's put back to has)
                sb_put(o, "        purr_client_objects *const objects = purr_client_had_of(w, recipient);\n");
                gen_slot_refs(g, &(kept_slot){"purr_result", fn->result, {0}});
                sb_put(o, "        if (!purr_client_had_all(objects)) return false;\n");
            }
            if (asks) sb_put(o, "        if (w->purr_visibility_state.client) return true;\n");
            for (int c = 0; c < g->prog->components.count; c++) {
                if (mask_has(from.own, c)) sb_printf(o, "        if (!purr_visibility_component(w, f->purr_owner, %du, recipient)) return false; // " STR_FMT "\n",
                                                     c, STR_ARG(g->prog->components.items[c]->qualified));
            }
            if (from.row) gen_wait_sees(g, fn->result, "f->purr_result", 0);
        }
        sb_put(o, "        return true;\n    }\n");
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n"
              // (A value it gave can hold handles as well: they're noted as it's written, and gone through after)
              "// Those of `noted` that a recipient may be told, but the ones in `known`, which they have as they are\n"
              "static void purr_client_put_ended(purr_writer *to, const purr_world *w, const purr_player_id recipient, purr_client_handles *noted,\n"
              "                                  const purr_client_handles *known)\n{\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    sb_put(o, ""
              "    purr_writer ended = {.grows = true}, *const out = &ended;\n    uint32_t count = 0;\n"
              "    purr_client_handles *const outer = purr_client_noting;\n    purr_client_noting = noted;\n"
              "    for (uint32_t i = 0; i < noted->count; i++) {\n"
              "        const int64_t handle = noted->items[i];\n"
              "        if (known && purr_client_handles_has(known, handle)) continue;\n");
    sb_printf(o, "        const %s *v = purr_client_completed(w, handle);\n"
                 "        uint32_t kind = 0;\n"
                 "        if (!v || !purr_client_completed_told(w, v, recipient, &kind)) continue;\n"
                 "        count++;\n        purr_write_u64(out, (uint64_t)handle);\n        purr_write_varint(out, kind);\n"
                 "        switch (kind) {\n", slot);
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (!task_waits(fn) || !result_told(g, fn) || fn->result.kind == TY_VOID) continue;
        const char *result = task_id(fn->task_result_store);
        sb_printf(o, "        case %du: {\n        const %s *f = &((const purr_task_%s *)purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)v->row, 0))->frame;\n",
                  i, type_cname(task_of(g, fn->task_result_store)->frame), result, result, result);
        gen_wait_slot(g, &(kept_slot){"purr_result", fn->result, {0}}, true);
        sb_put(o, "        break;\n        }\n");
    }
    sb_put(o, "        default: break;\n        }\n    }\n    purr_client_noting = outer;\n");
    if (objects_keyed(g->prog)) sb_put(o, "    purr_value_by = values_by;\n");
    sb_put(o, ""
              "    if (ended.overflow) purr_out_of_memory();\n"
              "    purr_write_varint(to, count);\n    if (count) purr_write_bytes(to, ended.data, ended.size);\n    free(ended.data);\n}\n\n"
              "// ...and which of those in what they were sent before had completed then: `w` as it was\n"
              "static purr_client_handles purr_client_known_ended(const purr_world *w, const purr_player_id recipient, const purr_client_handles *noted)\n{\n"
              "    purr_client_handles known = {0};\n    uint32_t kind = 0;\n"
              "    for (uint32_t i = 0; i < noted->count; i++) {\n");
    sb_printf(o, "        const %s *v = purr_client_completed(w, noted->items[i]);\n"
                 "        if (v && purr_client_completed_told(w, v, recipient, &kind)) purr_client_handles_add(&known, noted->items[i]);\n"
                 "    }\n    return known;\n}\n\n", slot);
    sb_put(o, "// Read into a player's world, once the waits it came with are there\n"
              "static bool purr_client_take_ended(purr_world *w, purr_reader *in)\n{\n"
              "    uint64_t most = SIZE_MAX, *const budget = &most;\n    (void)budget;\n");
    if (!any) sb_put(o, "    (void)w;\n");
    sb_put(o, "    const uint32_t count = purr_read_varint(in);\n"
              "    if (in->failed || count > (in->size - in->at) / 9u) return false;\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        const int64_t handle = (int64_t)purr_read_u64(in);\n        const uint32_t kind = purr_read_varint(in);\n"
              "        if (in->failed || handle <= 0) return false;\n        switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (!task_waits(fn) || !result_told(g, fn)) continue;
        const char *result = task_id(fn->task_result_store), *frame = type_cname(task_of(g, fn->task_result_store)->frame);
        const unsigned long long code = (unsigned long long)task_code(fn);
        sb_printf(o, "        case %du: {\n        const %s *v = purr_task_match_read(w, handle, 0);\n"
                     "        if (v && v->code != INT64_C(%llu)) return false;\n"
                     "        if (v && v->state == 1 && v->row >= 0 && purr_task_match_valid(w, v, 0)) purr_task_end(w, %du, (uint32_t)v->row);\n"
                     "        v = purr_client_completed(w, handle);\n"
                     "        const bool again = v != NULL;\n"
                     "        const uint32_t row = again ? (uint32_t)v->row : purr_table_add(&w->purr_tasks_%s, &purr_columns_tasks_%s);\n"
                     "        purr_task_%s *cell = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        %s *f = &cell->frame;\n"
                     "        if (again) purr_release_%s(f, PURR_IN_MATCH);\n"
                     "        else purr_task_match_new(w, INT64_C(%llu), 0, handle);\n"
                     "        memset(cell, 0, sizeof *cell);\n        cell->task.wake = PURR_TASK_DONE;\n        f->purr_handle_id = handle;\n"
                     "        purr_task_match_bind(w, handle, 0, (int32_t)row);\n"
                     "        purr_task_match_mut(w, handle, 0)->state = 2;\n",
                  i, slot, code, i, result, result, result, result, result, frame, frame, code);
        if (fn->result.kind != TY_VOID) gen_wait_slot(g, &(kept_slot){"purr_result", fn->result, {0}}, false);
        sb_put(o, "        break;\n        }\n");
    }
    sb_put(o, "        default: return false;\n        }\n    }\n    return !in->failed;\n}\n\n");
}

// The match's waits as purr/client_waits.h asks of them. Before anything that writes or takes what a player may have
static void gen_client_waits(gen *g)
{
    if (!waits_told(g)) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    // The values its frames keep, through codecs of their own where no component has them
    client_codec *codec = &g->value_codec;
    const int first = codec->count;
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (task_waits(ti->fn) && result_told(g, ti->fn) && ti->fn->result.kind != TY_VOID) wait_slot_codecs(codec, ti->fn->result);
        if (task_is_completion(ti->fn) || !wait_frame_told(g, ti)) continue;
        if (ti->fn->rolls) client_codec_type(codec, (type){TY_STRUCT, prog->random});
        for (int k = 0; k < ti->points.count; k++) {
            kept_slots needs = {0};
            comp_mask own;
            if (!wait_point_told(g, ti, k, &needs, &own)) continue;
            for (int n = 0; n < needs.count; n++) wait_slot_codecs(codec, needs.items[n].type);
        }
    }
    sb_put(o, "// ---------------------------------------------------------------------------\n"
              "// The waits a player is told\n\n#include \"purr/client_waits.h\"\n\n");
    gen_client_grid_order(o, codec, first);
    for (int i = first; i < codec->count; i++) {
        const char *ct = elem_ctype(codec->items[i]);
        sb_printf(o, "PURR_HELPER void purr_client_put%d(purr_writer *, const %s *, uint32_t);\n", i, ct);
        sb_printf(o, "PURR_HELPER bool purr_client_get%d(purr_reader *, %s *, uint32_t, uint32_t, uint64_t *);\n", i, ct);
    }
    for (int i = first; i < codec->count; i++) gen_client_codec_value(g, codec, i);
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_is_completion(ti->fn) && wait_frame_told(g, ti)) gen_wait_frame(g, ti);
    }

    // Each of its kinds of task
    sb_put(o, "static const purr_client_wait_kind purr_client_wait_kinds[] = {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        const char *id = task_id(ti->fn);
        sb handle = {0};
        if (ti->fn->handles_tasks) sb_printf(&handle, "offsetof(purr_task_%s, frame.purr_handle_id)", id);
        if (!task_waits(ti->fn)) sb_put(o, "    {0},\n");
        else sb_printf(o, "    {offsetof(purr_task_%s, frame.purr_born), offsetof(purr_task_%s, frame.purr_cause_path), sizeof(purr_task_%s), %s, %s, %s, %s}, // " STR_FMT "\n",
                       id, id, id, handle.data ? handle.data : "0u", wait_kind_told(g, ti) ? "true" : "false", wait_frame_names(g, ti, false) ? "true" : "false",
                       wait_frame_names(g, ti, true) ? "true" : "false", STR_ARG(ti->fn->qualified));
    }
    sb_put(o, "};\n\n"
              "static void purr_client_wait_use(const void *world)\n{\n    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n}\n\n"
              "// Who sees its object, and the scene what it makes joins\n"
              "PURR_HELPER bool purr_client_wait_seen(const purr_world *w, const purr_task *t, const purr_player_id recipient)\n{\n"
              "    const bool owned = !purr_entity_is_null(t->owner);\n"
              "    if (t->wake < 0 || t->owner_local || (owned && !purr_visibility_entity(w, t->owner, recipient))) return false;\n"
              "    return purr_entity_is_null(t->scene) || (owned && purr_entity_equal(t->scene, purr_visibility_scene(w, t->owner)))\n"
              "        || purr_visibility_entity(w, t->scene, recipient);\n}\n\n"
              "static bool purr_client_wait_told(const void *world, const uint32_t kind, const uint32_t row, const purr_player_id recipient)\n{\n"
              "    const purr_world *w = world;\n    (void)w;\n    (void)row;\n    (void)recipient;\n    switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!wait_kind_told(g, ti)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    case %du: {\n        const purr_task_%s *t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        if (!purr_client_wait_seen(w, &t->task, recipient)) return false;\n", i, id, id, id);
        // Each component of its object its code uses: a player who lacks one can't run it. (A player's machine doesn't
        // know what it lacks)
        bool any = false;
        for (int c = 0; c < prog->components.count; c++) any |= mask_has(ti->fn->client_uses, c);
        if (any) sb_put(o, "        if (!w->purr_visibility_state.client) {\n");
        for (int c = 0; c < prog->components.count; c++) {
            if (!mask_has(ti->fn->client_uses, c)) continue;
            sb_printf(o, "            if (purr_client_has_component(w, t->task.owner, %du) && !purr_visibility_component(w, t->task.owner, %du, recipient)) return false; // "
                         STR_FMT "\n", c, c, STR_ARG(prog->components.items[c]->qualified));
        }
        if (any) sb_put(o, "        }\n");
        sb_printf(o, "        return purr_wait_holds_%s(w, &t->frame, t->task.owner, recipient);\n    }\n", type_cname(ti->frame));
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n"
              "static void purr_client_wait_put(const void *world, const uint32_t kind, const uint32_t row, purr_writer *out, const int32_t now)\n{\n"
              "    const purr_world *w = world;\n    (void)w;\n    (void)row;\n    (void)out;\n    (void)now;\n");
    const bool objects = waits_ask_objects(g, NULL);
    if (objects) gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    sb_put(o, "    switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!wait_kind_told(g, ti)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    case %du: {\n        const purr_task_%s *t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        purr_wait_put_%s(out, &t->frame, now);\n        break;\n    }\n", i, id, id, id, type_cname(ti->frame));
    }
    sb_printf(o, "    default: break;\n    }\n%s}\n\n", objects ? "    purr_value_by = values_by;\n" : "");
    sb_put(o, ""
              "static bool purr_client_wait_get(void *world, const uint32_t kind, const uint32_t row, purr_reader *in, const int32_t now, int32_t *wake)\n{\n"
              "    purr_world *w = world;\n    uint64_t budget = SIZE_MAX;\n    (void)w;\n    (void)row;\n    (void)in;\n    (void)now;\n    (void)wake;\n    (void)budget;\n"
              "    switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!wait_kind_told(g, ti)) continue;
        const char *id = task_id(ti->fn), *frame = type_cname(ti->frame);
        sb_printf(o, "    case %du: {\n        %s *f = &((purr_task_%s *)purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0))->frame;\n", i, frame, id, id, id);
        if (holds_match_task(g, (type){TY_STRUCT, ti->frame})) sb_put(o, "        purr_task_touch();\n");
        sb_printf(o, "        purr_release_%s(f, PURR_IN_MATCH);\n        memset(f, 0, sizeof *f);\n", frame);
        sb_printf(o, "        return purr_wait_get_%s(in, f, now, &budget, wake);\n    }\n", frame);
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n"
              "static void purr_client_wait_keep(void *world, const uint32_t kind, const uint32_t row)\n{\n"
              "    purr_world *w = world;\n    (void)w;\n    (void)row;\n    switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!ti->fn->handles_tasks || !wait_kind_told(g, ti)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    case %du: {\n        %s *f = &((purr_task_%s *)purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0))->frame;\n"
                     "        f->purr_handle_id = purr_task_handle_of((uint64_t)f->purr_born, (uint64_t)f->purr_cause_path);\n"
                     "        purr_task_match_new(w, INT64_C(%llu), 0, f->purr_handle_id);\n"
                     "        purr_task_match_bind(w, f->purr_handle_id, 0, (int32_t)row);\n        break;\n    }\n",
                  i, type_cname(ti->frame), id, id, id, (unsigned long long)task_code(ti->fn));
    }
    sb_put(o, "    default: break;\n    }\n}\n\n"
              "static void purr_client_wait_end(void *world, const uint32_t kind, const uint32_t row)\n{\n    purr_task_end(world, kind, row);\n}\n\n"
              "static purr_entity purr_client_wait_scene(const void *world, const purr_entity e)\n{\n    return purr_visibility_scene(world, e);\n}\n\n"
              "PURR_HELPER uint64_t purr_client_name(const purr_entity e);\n"
              "static uint64_t purr_client_wait_name(const purr_entity e)\n{\n    return purr_client_name(e);\n}\n\n"
              "static bool purr_client_wait_find(const void *world, const uint64_t *names, uint32_t count, uint32_t bytes, purr_entity *found);\n\n"
              "static const purr_client_wait_game purr_client_wait_game_of = {\n"
              "    .tables = &purr_match_tasks,\n    .kinds = purr_client_wait_kinds,\n"
              "    .clock = offsetof(purr_world, purr_identity_clock),\n    .order = offsetof(purr_world, purr_task_order),\n"
              "    .use = purr_client_wait_use,\n    .told = purr_client_wait_told,\n    .put = purr_client_wait_put,\n    .get = purr_client_wait_get,\n"
              "    .keep = purr_client_wait_keep,\n"
              "    .end = purr_client_wait_end,\n    .scene = purr_client_wait_scene,\n    .name = purr_client_wait_name,\n    .find = purr_client_wait_find,\n};\n\n");
    gen_client_ended(g);
    const bool handles = handles_told(g);
    sb_put(o, // A whole projection's section: every wait the recipient may be told
              "PURR_HELPER void purr_client_put_every_wait(purr_writer *out, const purr_world *w, const purr_player_id recipient)\n{\n"
              "    purr_client_waits waits;\n"
              "    purr_client_waits_compare(&purr_client_wait_game_of, w, NULL, recipient, NULL, 0u, false, &waits);\n"
              "    purr_client_waits_put(&purr_client_wait_game_of, w, &waits, recipient, out, w->Time.tick, true);\n"
              "    purr_client_waits_free(&waits);\n}\n\n");
    sb_put(o,
              "// A section taken into a player's world, once the rest of what it came with is there. What a repair's waits last did\n"
              "// was no later than the tick before (purr_task.went)\n"
              "PURR_HELPER bool purr_client_take_waits(purr_world *next, purr_reader *in, const bool whole)\n{\n"
              "    const purr_player_id recipient = {(uint32_t)next->purr_visibility_state.client};\n"
              "    const bool taken = purr_client_waits_take(&purr_client_wait_game_of, next, recipient, in, next->Time.tick, whole,\n"
              "                                              purr_task_went(next) - PURR_TASK_DOUBTS)");
    sb_put(o, handles ? "\n        && purr_client_take_ended(next, in);\n" : ";\n");
    if (objects) sb_put(o, "    purr_client_had_end();\n");
    sb_put(o, "    return taken;\n}\n\n");
}

// Which entities go by the names a section gives their waits' owners by. Once purr_client_find_names is there
static void gen_client_waits_find(gen *g)
{
    if (!waits_told(g)) return;
    sb_put(&g->c, "static bool purr_client_wait_find(const void *world, const uint64_t *names, const uint32_t count, const uint32_t bytes, purr_entity *found)\n{\n"
                  "    purr_client_planned *items = calloc(count ? count : 1u, sizeof *items);\n    if (!items) purr_out_of_memory();\n"
                  "    for (uint32_t i = 0; i < count; i++) items[i].had = true;\n"
                  "    const bool ok = purr_client_find_names(world, items, names, count, bytes);\n"
                  "    for (uint32_t i = 0; ok && i < count; i++) found[i] = items[i].e;\n"
                  "    free(items);\n    return ok;\n}\n\n");
}

// The entities two worlds differ in for a recipient, and then the waits: at the end of purr_client_compare
static void gen_client_waits_compared(gen *g)
{
    if (!waits_told(g)) return;
    sb_put(&g->c, "    {\n        purr_entity *touched = records + gone ? malloc(((size_t)records + gone) * sizeof *touched) : NULL;\n"
                  "        if (records + gone && !touched) purr_out_of_memory();\n        uint32_t n = 0;\n"
                  "        for (uint32_t i = 0; i < ln.count; i++) if (kind[i]) touched[n++] = ln.items[i].e;\n"
                  "        for (uint32_t i = 0; i < lb.count; i++) if (!left[i]) touched[n++] = lb.items[i].e;\n");
    const bool objects = waits_ask_objects(g, NULL);
    if (objects) sb_put(&g->c, "        bool objects = false;\n"
                               "        for (uint32_t i = 0; i < ln.count; i++) objects |= kind[i] == 2u && ln.items[i].archetype >= PURR_CLIENT_ARCHETYPES;\n"
                               "        for (uint32_t i = 0; i < lb.count; i++) objects |= !left[i] && lb.items[i].archetype >= PURR_CLIENT_ARCHETYPES;\n");
    sb_printf(&g->c, "        purr_client_waits_compare(&purr_client_wait_game_of, w, b, recipient, touched, n, %s, &out->waits);\n"
                     "        free(touched);\n    }\n", objects ? "objects" : "false");
}
