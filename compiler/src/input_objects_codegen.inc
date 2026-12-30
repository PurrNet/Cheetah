// This tick's objects of what each player sent (objects_inputs.inc), beside the inputs in the world, by the player and the
// server last. They're there while match code runs. The last tick's inputs have none: only `.down` and `.up` read those

static void gen_input_objects_type(gen *g, sb *o)
{
    sb_put(o, "    // While match code runs: the objects of a class that each input has. Never hashed or saved\n"
              "    uint32_t purr_inputs_made;\n");
    for (int i = 0; i < g->prog->inputs.count; i++) {
        const decl *of = g->prog->inputs.items[i]->input_objects;
        if (!of) continue;
        sb_put(o, "    struct {\n");
        for (int k = 0; k < of->fields.count; k++) sb_printf(o, "        %s %s;\n", c_type(of->fields.items[k].type), field_cname(&of->fields.items[k]));
        sb_printf(o, "    } purr_input_objects%d[PURR_GAME_PLAYERS + 1];\n", of->index);
    }
}

static void gen_input_objects_start(gen *g)
{
    sb_put(&g->c, "static bool purr_inputs_make(purr_world *purr_w);\nstatic void purr_inputs_let_go(purr_world *purr_w);\n\n"
                  "// Whose an input of the match is, which code has a pointer at\n"
                  "PURR_HELPER uint32_t purr_input_slot(const purr_world *w, const void *input)\n{\n"
                  "    const size_t at = (size_t)((const uint8_t *)input - (const uint8_t *)w->inputs) / sizeof w->inputs[0];\n"
                  "#ifdef PURR_MAKING_CHECKS\n    if (!w->purr_inputs_made || at > PURR_SERVER_INPUT) { fputs(\"purr: an input is read whose objects aren't there "
                  "(PURR_MAKING_CHECKS)\\n\", stderr); abort(); }\n#endif\n    return (uint32_t)at;\n}\n\n");
}

static void gen_input_objects(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool several = several_inputs(prog);
    sb_put(o, "// Whether it made them: they can be there already\n"
                 "static bool purr_inputs_make(purr_world *purr_w)\n{\n    if (purr_w->purr_inputs_made) return false;\n    purr_w->purr_inputs_made = 1u;\n"
                 "    purr_store *const stores = purr_active_stores;\n    purr_stores_use(purr_w->purr_stores);\n"
                 "    const uint64_t purr_mark = purr_scratch_mark();\n    for (uint32_t purr_i = 0; purr_i <= PURR_SERVER_INPUT; purr_i++) {\n");
    for (int i = 0; i < prog->inputs.count; i++) {
        const decl *input = prog->inputs.items[i];
        if (!input->input_objects) continue;
        sb which = {0};
        if (several) sb_printf(&which, ".%s", type_cname(input));
        const char *part = which.data ? which.data : "";
        sb_put(o, "        {\n");
        sb_printf(o, "            const %s *const purr_in = &purr_w->inputs[purr_i]%s;\n", type_cname(input), part);
        // (Whose it is and which input say which object it is: nothing of who asks for it)
        if (objects_keyed(prog)) sb_printf(o, "            const uint64_t purr_by = purr_causal_mix(UINT64_C(0x6d1f82a5c4e7093b) + %du, purr_i);\n", i);
        const made_by by = gen_by_given(g, "purr_by");
        g->indent = 3;
        for (int k = 0; k < input->input_fills.count; k++) gen_stmt(g, input->input_fills.items[k]);
        g->indent = 0;
        g->by = by;
        sb_put(o, "        }\n");
    }
    sb_put(o, "    }\n    purr_scratch_reset(purr_mark);\n    purr_stores_use(stores);\n    return true;\n}\n\n"
                 "static void purr_inputs_let_go(purr_world *purr_w)\n{\n    const uint32_t where = PURR_IN_MATCH;\n    purr_store *const stores = purr_active_stores;\n"
                 "    purr_stores_use(purr_w->purr_stores);\n    for (uint32_t i = 0; i <= PURR_SERVER_INPUT; i++) {\n");
    for (int i = 0; i < prog->inputs.count; i++) {
        const decl *of = prog->inputs.items[i]->input_objects;
        for (int k = 0; of && k < of->fields.count; k++) {
            sb place = {0};
            sb_printf(&place, "purr_w->purr_input_objects%d[i].%s", of->index, field_cname(&of->fields.items[k]));
            sb_put(o, "        ");
            gen_heap_op(o, of->fields.items[k].type, "release", place.data);
            sb_put(o, "\n");
        }
    }
    sb_put(o, "    }\n");
    for (int i = 0; i < prog->inputs.count; i++) {
        const decl *of = prog->inputs.items[i]->input_objects;
        if (of) sb_printf(o, "    memset(purr_w->purr_input_objects%d, 0, sizeof purr_w->purr_input_objects%d);\n", of->index, of->index);
    }
    sb_put(o, "    purr_w->purr_inputs_made = 0;\n    purr_reclaim_all_stores(purr_w);\n    purr_stores_use(stores);\n}\n\n");
}
