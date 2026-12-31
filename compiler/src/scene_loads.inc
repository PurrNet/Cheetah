// Opening a match's scenes by their numbers, as each engine's code asks for it (Unity's SceneManager.LoadScene, Godot's
// change_scene_to_file, Unreal's OpenLevel): which one the match is in and since when, those loaded beside it, who
// started the match, and each player joining a scene that's opened. A front end numbers its scenes, [SceneNumber(1)]
// scene Level2 { }, and calls SceneLoads; 0 is Main, where the match begins. Purr's own code, in a program whose text
// names it. Included by compile.c.

enum { SCENES_NAMED = 1, SCENES_OPEN = 2, SCENES_OPENED = 4, SCENES_BESIDE = 8 };

// Which of it a file's text names. What nothing names isn't there: a sharded match can't have players join again, and
// each scene's load is code of its own
static unsigned scene_loads_wanted(const char *text, const size_t len)
{
    if (!text_has(text, len, "SceneLoads.")) return 0;
    unsigned wanted = SCENES_NAMED;
    if (text_has(text, len, "SceneLoads.To(") || text_has(text, len, "SceneLoads.Again(") || text_has(text, len, "SceneLoads.Open")) wanted |= SCENES_OPEN | SCENES_OPENED;
    if (text_has(text, len, ".Opened(")) wanted |= SCENES_OPENED;
    if (text_has(text, len, ".Beside(")) wanted |= SCENES_BESIDE;
    return wanted;
}

// `call` of the scene each number names, one a line
static void put_numbered(const program *prog, sb *out, const char *call, const bool main)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (main && d->is_scene && str_eq_c(d->name, "Main")) { // In whichever namespace
            sb_printf(out, "        if (scene == 0) return %s(", call);
            if (d->unit->ns.len) sb_printf(out, STR_FMT ".", STR_ARG(d->unit->ns));
            sb_put(out, "Main);\n");
        }
        const attribute *a = NULL;
        for (int k = 0; d->is_scene && k < d->attributes.count; k++)
            if (str_eq_c(d->attributes.items[k].name, "SceneNumber")) a = &d->attributes.items[k];
        if (!a || a->values.count < 1 || a->values.items[0]->kind != E_INT) continue; // check_attributes says it
        sb_printf(out, "        if (scene == %lld) return %s(", (long long)a->values.items[0]->int_value, call);
        if (d->unit->ns.len) sb_printf(out, STR_FMT ".", STR_ARG(d->unit->ns));
        sb_printf(out, STR_FMT ");\n", STR_ARG(d->name));
    }
    sb_put(out, "        return default;\n    }\n");
}

static bool add_scene_loads(program *prog, const unsigned wanted)
{
    sb text = {0};
    sb_put(&text, ""
        "namespace SceneLoads\n{\n"
        "    // The scenes the match has loaded, by their numbers\n"
        "    singleton Scenes\n    {\n"
        "        [Number(\"SceneLoads\")] int current; // The one opened last. 0: the one it began in\n"
        "        float loadedAt; // The match's time as that one was opened\n"
        "        [Number(\"SceneLoads\")] Map<int, Entity> loaded; // Each loaded since the match began: the one opened, and those beside it\n"
        "        PlayerID starter; // Who started the match, whose word it is which scene it begins in\n"
        "        bool started;\n\n"
        "        // Whether `player` is who started the match: the first it hears of, by a command of its opening or as it joins\n"
        "        mut bool Starts(PlayerID player)\n        {\n"
        "            if (!started)\n            {\n                started = true;\n                starter = player;\n            }\n"
        "            return player == starter;\n        }\n\n"
        "        // Lets one go. Where it was the one opened last, the first of the others is that now\n"
        "        mut void Unload(int scene)\n        {\n"
        "            if (!loaded.Has(scene)) return;\n"
        "            Scene.Unload(loaded[scene]);\n            loaded.Remove(scene);\n"
        "            if (current != scene) return;\n            current = 0;\n"
        "            foreach (var entry in loaded)\n            {\n                current = entry.key;\n                break;\n            }\n        }\n\n"
        "        // Lets every one go but `but`\n"
        "        mut void UnloadOthers(int but)\n        {\n"
        "            mut List<int> others = [];\n"
        "            foreach (var entry in loaded)\n            {\n                if (entry.key != but) others.Add(entry.key);\n            }\n"
        "            foreach (var other in others) Unload(other);\n        }\n");
    if (wanted & SCENES_BESIDE)
        sb_put(&text, "\n        // Loads one beside the others, once\n"
            "        mut void Beside(int scene)\n        {\n            if (loaded.Has(scene)) return;\n"
            "            var entity = Load(scene);\n            if (entity != default) loaded[scene] = entity;\n        }\n");
    if (wanted & SCENES_OPENED)
        sb_put(&text, "\n        // `entity` is `scene`, loaded in place of every other: each player joins it, as they joined the match's first\n"
            "        mut void Opened(int scene, Entity entity, float now)\n        {\n"
            "            loaded = [];\n            loaded[scene] = entity;\n            current = scene;\n            loadedAt = now;\n"
            "            Scene.JoinAgain(entity);\n        }\n");
    sb_put(&text, "    }\n\n"
        "    // The server's player joins first, before the match's first tick\n"
        "    event(PlayerJoined joined) Begins(mut Scenes scenes) { scenes.Starts(joined.player); }\n");
    if (wanted & SCENES_BESIDE) {
        sb_put(&text, "\n    Entity Load(int scene)\n    {\n");
        put_numbered(prog, &text, "Scene.Load", false);
    }
    if (wanted & SCENES_OPEN) {
        sb_put(&text, "\n    // Opens a scene in place of every scene the match has, at the end of the tick. -1: the one it's in, again\n"
            "    event Open { int scene; }\n\n"
            "    void To(int scene) { Send(Open { scene = scene }); }\n\n"
            "    void Again() { Send(Open { scene = -1 }); }\n\n"
            "    Entity Switch(int scene)\n    {\n");
        put_numbered(prog, &text, "Scene.Switch", true);
        sb_put(&text, "\n    event(Open open) Opens(mut Scenes scenes, Time time)\n    {\n"
            "        var scene = open.scene < 0 ? scenes.current : open.scene;\n"
            "        var entity = Switch(scene);\n        if (entity != default) scenes.Opened(scene, entity, time.now);\n    }\n");
    }
    sb_put(&text, "}\n");
    source *src = NEW(source);
    src->path = SCENES_PRELUDE_PATH;
    src->text = text.data;
    src->len = (size_t)text.len;
    diag_add_source(src);
    token *toks = lex(src);
    return toks && parse_file(prog, src, toks, false);
}
