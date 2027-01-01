// A sharded game's availability is across every world a frame draws
// (purr_frame_shards): an entity is available while any of them has it. Each
// world is compared with what it was when last drawn, by its shard (a shard no
// longer drawn with nothing), and what that finds is kept only where it's news
// for all of them: Shown for what no other drawn world had, Hidden for what no
// other has now, each once. Genuine destructions are of what no drawn world has.
// Which listeners an entity satisfies is told by each world alone: an entity
// another world has counts as available, whatever its components there.
static void gen_availability_shards(gen *g, const int side, const char *which, const char *flag)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_printf(o, "    {\n        purr_kept_worlds *kept = &l->purr_available_shards[%d];\n"
                 "        const purr_world *now[PURR_SESSION_VIEWS + 1u];\n        int32_t ids[PURR_SESSION_VIEWS + 1u];\n"
                 "        uint32_t n = 0;\n"
                 "        for (int32_t k = -1; k < (int32_t)purr_view_more_count; k++) {\n"
                 "            const purr_world *w = k < 0 ? %s : %s;\n"
                 "            if (!w) continue;\n"
                 "            bool known = false;\n"
                 "            for (uint32_t i = 0; i < n && !known; i++) known = ids[i] == purr_shard_self(w);\n"
                 "            if (known) continue;\n"
                 "            now[n] = w;\n            ids[n++] = purr_shard_self(w);\n        }\n",
              side, which, side ? "(purr_view_more[k].verified ? purr_view_more[k].verified : purr_view_more[k].current)"
                                : "purr_view_more[k].current");
    // Genuine destructions: of entities no drawn world has
    sb_printf(o, "        const uint32_t room = l->purr_available_causes.count;\n"
                 "        purr_entity *destroyed = room ? purr_alloc_zeroed(room, sizeof *destroyed) : NULL;\n"
                 "        uint32_t count = 0;\n"
                 "        for (uint32_t i = 0; i < l->purr_available_causes.size;) {\n"
                 "            purr_heard *cause = (purr_heard *)(l->purr_available_causes.bytes + i);\n"
                 "            i += cause->size;\n"
                 "            if (!(cause->as & %s)) continue;\n"
                 "            if (%s && (uint32_t)%s->Time.tick <= cause->tick) continue;\n"
                 "            bool alive = false;\n"
                 "            for (uint32_t k = 0; k < n && !alive; k++) alive = purr_entity_alive(&now[k]->entities, cause->target);\n"
                 "            if (alive) continue;\n"
                 "            destroyed[count++] = cause->target;\n"
                 "            cause->as &= (uint8_t)~%s;\n        }\n",
              flag, which, which, flag);
    // Each world against what it was, then each no longer drawn against nothing
    sb_printf(o, "        struct purr_availability_told { purr_entity target; uint32_t event; uint64_t handlers; };\n        struct purr_availability_told *told = NULL;\n        uint32_t told_count = 0, told_room = 0;\n"
                 "        for (uint32_t k = 0; k < n + kept->count; k++) {\n"
                 "            const purr_world *world = NULL, *had = NULL;\n            int32_t id;\n"
                 "            if (k < n) {\n"
                 "                world = now[k];\n                id = ids[k];\n"
                 "                for (uint32_t i = 0; i < kept->count && !had; i++) if (kept->shard[i] == id) had = kept->world[i];\n"
                 "                if (had && world->Time.tick == had->Time.tick && world->entities.pages == had->entities.pages\n"
                 "                    && purr_world_hash(world) == purr_world_hash(had)) continue;\n"
                 "            } else {\n"
                 "                had = kept->world[k - n];\n                id = kept->shard[k - n];\n"
                 "                bool drawn = false;\n"
                 "                for (uint32_t i = 0; i < n && !drawn; i++) drawn = ids[i] == id;\n"
                 "                if (drawn) continue;\n            }\n"
                 "            purr_event_log changes = {0};\n"
                 "            purr_world_hear_availability(world, had, destroyed, count, &changes, true, &l->Session.player);\n"
                 "            uint32_t change_at = 0;\n"
                 "            for (const purr_heard *r; (r = purr_event_log_next(&changes, &change_at));) {\n"
                 "                const bool shown = r->event == %du;\n"
                 "                bool news = true;\n"
                 "                if (shown) { // Unless another drawn world had it\n"
                 "                    for (uint32_t i = 0; i < kept->count && news; i++)\n"
                 "                        news = kept->shard[i] == id || !purr_entity_alive(&kept->world[i]->entities, r->target);\n"
                 "                } else { // ...or has it now\n"
                 "                    for (uint32_t i = 0; i < n && news; i++)\n"
                 "                        news = ids[i] == id || !purr_entity_alive(&now[i]->entities, r->target);\n                }\n"
                 "                for (uint32_t i = 0; i < told_count && news; i++) { // ...and once\n"
                 "                    news = !(purr_entity_equal(told[i].target, r->target) && told[i].event == r->event\n"
                 "                             && told[i].handlers == r->handlers);\n                }\n"
                 "                if (!news) continue;\n"
                 "                if (told_count == told_room) {\n"
                 "                    told_room = told_room ? told_room * 2u : 32u;\n"
                 "                    told = realloc(told, told_room * sizeof *told);\n"
                 "                    if (!told) purr_out_of_memory();\n                }\n"
                 "                told[told_count++] = (struct purr_availability_told){r->target, r->event, r->handlers};\n"
                 "                const uint32_t copied = delivery.size;\n"
                 "                purr_event_log_copy(&delivery, &changes, r, %s);\n"
                 "                ((purr_heard *)(delivery.bytes + copied))->wants &= (uint8_t)~PURR_HEARD_AVAILABILITY;\n            }\n"
                 "            purr_event_log_free(&changes);\n        }\n"
                 "        free(told);\n        free(destroyed);\n",
              prog->shown->index, flag);
    // What each drawn world is now, kept by its shard
    sb_put(o, "        purr_kept_worlds next = {0};\n"
              "        for (uint32_t k = 0; k < n; k++) {\n"
              "            purr_world *keep = NULL;\n"
              "            for (uint32_t i = 0; i < kept->count && !keep; i++) {\n"
              "                if (kept->shard[i] != ids[k]) continue;\n"
              "                keep = kept->world[i];\n                kept->world[i] = NULL;\n            }\n"
              "            if (!keep) keep = purr_alloc_zeroed(1, sizeof *keep);\n"
              "            purr_world_copy(keep, now[k]);\n"
              "            next.world[next.count] = keep;\n            next.shard[next.count++] = ids[k];\n        }\n"
              "        for (uint32_t i = 0; i < kept->count; i++) {\n"
              "            if (kept->world[i]) { purr_world_free(kept->world[i]); free(kept->world[i]); }\n        }\n"
              "        *kept = next;\n    }\n");
}

// Presentation availability is state, rather than an irreversible game event.
// Compare the endpoints actually delivered to local code, including rollback.
static void gen_availability_delivery(gen *g)
{
    const program *prog = g->prog;
    if (!hears_visibility(prog)) return;
    sb *o = &g->c;
    sb_put(o, "static int purr_available_cause_compare(const void *a, const void *b)\n{\n"
              "    const purr_heard *x = a, *y = b;\n"
              "    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;\n"
              "    return purr_entity_compare(x->target, y->target);\n}\n\n"
              "static void purr_local_clear_availability(purr_local *l)\n{\n"
              "    if (l->purr_available_predicted) { purr_world_free(l->purr_available_predicted); free(l->purr_available_predicted); }\n"
              "    if (l->purr_available_verified) { purr_world_free(l->purr_available_verified); free(l->purr_available_verified); }\n"
              "    l->purr_available_predicted = l->purr_available_verified = NULL;\n");
    const bool confirms = available_confirms(g); // What's far has objects of the confirmed world, which that one may have let go by the next frame
    if (confirms) sb_put(o, "    if (l->purr_available_confirmed) { purr_world_free(l->purr_available_confirmed); free(l->purr_available_confirmed); }\n"
                            "    l->purr_available_confirmed = NULL;\n");
    if (sharded(g)) {
        sb_put(o, "    for (uint32_t side = 0; side < 2u; side++) {\n"
                  "        purr_kept_worlds *kept = &l->purr_available_shards[side];\n"
                  "        for (uint32_t i = 0; i < kept->count; i++) { purr_world_free(kept->world[i]); free(kept->world[i]); }\n"
                  "        kept->count = 0;\n    }\n");
    }
    sb_put(o, "    purr_event_log_free(&l->purr_available_causes);\n}\n\n");
    if (confirms) {
        sb_printf(o, "// The objects of a world, and what those have in its heap, as one number\n"
                  "static uint64_t purr_available_objects(const purr_world *w)\n{\n"
                  "    uint64_t h = %s;\n", world_heap(prog, false) ? "purr_heaps_hash(PURR_HASH_START, &w->heap)" : "PURR_HASH_START");
        sb_put(o, "    for (uint32_t i = 0; i < sizeof w->purr_stores / sizeof *w->purr_stores; i++) h = purr_objects_hash(h, &w->purr_stores[i], purr_objects_descs[i]);\n"
                  "    return purr_hash_end(h);\n}\n\n");
        sb_printf(o, "static void purr_available_keep_objects(purr_world *to, const purr_world *from)\n{\n%s"
                     "    for (uint32_t i = 0; i < sizeof to->purr_stores / sizeof *to->purr_stores; i++) purr_objects_copy(&to->purr_stores[i], &from->purr_stores[i], purr_objects_descs[i]);\n}\n\n",
                  world_heap(prog, false) ? "    purr_heaps_copy(&to->heap, &from->heap);\n" : "");
    }
    sb_put(o, "static void purr_local_reconcile_availability(purr_local *l, const purr_world *predicted, const purr_world *verified, bool confirmed)\n{\n"
              "    // Keep genuine causes until both presentation clocks have reached them.\n"
              "    const uint32_t kept_causes = l->purr_available_causes.count;\n"
              "    uint32_t at = 0;\n"
              "    for (const purr_heard *r; (r = purr_event_log_next(&l->purr_heard, &at));) {\n");
    sb_printf(o, "        if (r->event != PURR_HEARD_DESTROYED_CAUSE\n"
                 "            && !(r->event == %du && (r->wants & PURR_HEARD_LIFECYCLE) && r->handlers)) continue;\n", prog->destroyed->index);
    sb_put(o, "        if (purr_entity_is_null(r->target)) continue;\n"
              "        purr_heard *cause = purr_event_log_push(&l->purr_available_causes, sizeof *cause, PURR_HEARD_BUILD);\n"
              "        cause->event = PURR_HEARD_DESTROYED_CAUSE;\n"
              "        cause->tick = r->tick; cause->target = r->target;\n"
              "        cause->as = r->as ? r->as : (PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);\n"
              "        if (!r->as || (r->as & PURR_HEARD_VERIFIED)) cause->wants |= PURR_HEARD_VERIFIED;\n    }\n"
              "    // Private fixed-size metadata can reorder; game event order remains untouched.\n"
              "    if (l->purr_available_causes.count > 1u && l->purr_available_causes.count != kept_causes) {\n"
              "        purr_heard *causes = (purr_heard *)l->purr_available_causes.bytes;\n"
              "        qsort(causes, l->purr_available_causes.count, sizeof *causes, purr_available_cause_compare);\n"
              "        uint32_t count = 1;\n"
              "        for (uint32_t i = 1; i < l->purr_available_causes.count; i++) {\n"
              "            if (!purr_available_cause_compare(&causes[count - 1u], &causes[i])) {\n"
              "                causes[count - 1u].as |= causes[i].as;\n"
              "                causes[count - 1u].wants |= causes[i].wants;\n"
              "            } else causes[count++] = causes[i];\n        }\n"
              "        l->purr_available_causes.count = count;\n"
              "        l->purr_available_causes.size = count * (uint32_t)sizeof *causes;\n"
              "        l->purr_available_causes.first_tick = causes[0].tick;\n    }\n"
              "    for (uint32_t i = 0; i < l->purr_available_causes.size;) {\n"
              "        purr_heard *cause = (purr_heard *)(l->purr_available_causes.bytes + i);\n"
              "        i += cause->size;\n"
              "        if (confirmed && verified && (uint32_t)verified->Time.tick > cause->tick\n"
              "            && !(cause->wants & PURR_HEARD_VERIFIED)) cause->as &= (uint8_t)~PURR_HEARD_PREDICTED;\n    }\n"
              "    purr_event_log delivery = {0};\n");
    for (int side = 0; side < 2; side++) {
        bool listens = false;
        const decl *events[] = {prog->shown, prog->hidden};
        for (int e = 0; e < 2; e++) {
            for (int k = 0; k < events[e]->listeners.count; k++)
                listens |= events[e]->listeners.items[k]->listens_verified == (side != 0);
        }
        const char *which = side ? "verified" : "predicted";
        const char *flag = side ? "PURR_HEARD_VERIFIED" : "PURR_HEARD_PREDICTED";
        if (listens && sharded(g)) {
            gen_availability_shards(g, side, which, flag);
            continue;
        }
        if (!listens) {
            sb_printf(o, "    (void)%s;\n"
                         "    for (uint32_t i = 0; i < l->purr_available_causes.size;) {\n"
                         "        purr_heard *cause = (purr_heard *)(l->purr_available_causes.bytes + i);\n"
                         "        i += cause->size; cause->as &= (uint8_t)~%s;\n    }\n", which, flag);
            continue;
        }
        const bool objects = confirms && !side;
        sb_printf(o, "    {\n        const purr_world *world = %s;\n"
                     "        purr_world **kept = &l->purr_available_%s;\n"
                     "        const uint32_t room = l->purr_available_causes.count;\n"
                     "        purr_entity *destroyed = room ? purr_alloc_zeroed(room, sizeof *destroyed) : NULL;\n"
                     "        uint32_t count = 0;\n"
                     "        for (uint32_t i = 0; i < l->purr_available_causes.size;) {\n"
                     "            purr_heard *cause = (purr_heard *)(l->purr_available_causes.bytes + i);\n"
                     "            i += cause->size;\n"
                     "            if (!(cause->as & %s)) continue;\n"
                     "            if (world && (uint32_t)world->Time.tick <= cause->tick) continue;\n"
                     "            if (world && purr_entity_alive(&world->entities, cause->target)) continue;\n"
                     "            destroyed[count++] = cause->target;\n"
                     "            cause->as &= (uint8_t)~%s;\n        }\n"
                     "        const bool unchanged = world && *kept && world->Time.tick == (*kept)->Time.tick\n"
                     "            && world->entities.pages == (*kept)->entities.pages\n"
                     "            && purr_world_hash(world) == purr_world_hash(*kept)%s;\n"
                     "        purr_event_log changes = {0};\n"
                     "        if (!unchanged) purr_world_hear_availability(world, *kept, destroyed, count, &changes, true, &l->Session.player%s);\n"
                     "        free(destroyed);\n"
                     "        uint32_t change_at = 0;\n"
                     "        for (const purr_heard *r; (r = purr_event_log_next(&changes, &change_at));) {\n"
                     "            const uint32_t copied = delivery.size;\n"
                     "            purr_event_log_copy(&delivery, &changes, r, %s);\n"
                     "            ((purr_heard *)(delivery.bytes + copied))->wants &= (uint8_t)~PURR_HEARD_AVAILABILITY;\n        }\n"
                     "        purr_event_log_free(&changes);\n"
                     "        if (world && !unchanged) {\n"
                     "            if (!*kept) *kept = purr_alloc_zeroed(1, sizeof **kept);\n"
                     "            purr_world_copy(*kept, world);\n%s"
                     "        } else if (!world && *kept) { purr_world_free(*kept); free(*kept); *kept = NULL; }\n    }\n",
                  which, which, flag, flag, objects ? "\n            && purr_available_objects(verified) == purr_available_objects(l->purr_available_confirmed)" : "",
                  objects ? ", l->purr_available_confirmed" : confirms ? ", NULL" : "", flag,
                  objects ? "            if (!l->purr_available_confirmed) l->purr_available_confirmed = purr_alloc_zeroed(1, sizeof **kept);\n"
                            "            purr_available_keep_objects(l->purr_available_confirmed, verified);\n" : "");
    }
    sb_put(o, "    purr_event_log pending = {0};\n"
              "    for (uint32_t i = 0; i < l->purr_available_causes.size;) {\n"
              "        const purr_heard *cause = (const purr_heard *)(l->purr_available_causes.bytes + i);\n"
              "        i += cause->size;\n"
              "        if (cause->as) purr_event_log_copy(&pending, &l->purr_available_causes, cause, cause->as);\n    }\n"
              "    purr_event_log_free(&l->purr_available_causes);\n"
              "    l->purr_available_causes = pending;\n"
              "    // Availability initializes/releases presentation before ordinary handlers.\n"
              "    purr_event_log_take(&delivery, &l->purr_heard);\n"
              "    purr_event_log_free(&l->purr_heard);\n"
              "    l->purr_heard = delivery;\n}\n\n");
}
