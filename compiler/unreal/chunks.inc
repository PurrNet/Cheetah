// Endless worlds: Chunks::, ON(ChunkLoading) and ON(ChunkUnloading), and the
// UPurrChunkViewerComponent of an Actor, over packages/chunks. A chunk is an entity of the package's with no Actor: code
// is handed an FMatchChunk, which says what one was as it was sent.
// Included by lower.c, above static_call.

static char chunk_types[] =
    "USTRUCT() struct FMatchChunk { GENERATED_BODY() UPROPERTY() FIntVector At; UPROPERTY() int32 Dimension = 0; UPROPERTY() FVisibilityGroup Group;\n"
    "UPROPERTY() FAudience Audience; UPROPERTY() float Size = 1600;\n"
    "UFUNCTION(meta = (Purr = \"((float3($s.At) + float3(0.5)) * $s.Size)\")) FVector Center() const;\n"
    "UFUNCTION(meta = (Purr = \"Chunks.Key($s.At, $s.Dimension)\")) FString Key() const; };\n"
    "USTRUCT() struct FChunkLoading : public FMatchEvent { GENERATED_BODY() UPROPERTY() FMatchChunk Chunk; };\n"
    "USTRUCT() struct FChunkUnloading : public FMatchEvent { GENERATED_BODY() UPROPERTY() FMatchChunk Chunk; };\n";

enum { CHUNKS_LOAD = 1, CHUNKS_UNLOAD = 2, CHUNKS_USED = 4 };

static const char *streaming(lowering *l, const loc at, const bool writes)
{
    l->chunks |= CHUNKS_USED;
    hides_state(l, at, "the chunks");
    reach(l, N_CHUNKS | (writes ? N_CHUNKS_SET : 0));
    return "purrChunks";
}

// Chunks::Attach(Match::Spawn<AIsland>(E.Chunk.Center()), E.Chunk): only the players near the chunk are shown the Actor
static value chunk_attach(lowering *l, const expr *call)
{
    static const char usage[] = "Chunks::Attach(Match::Spawn<AIsland>(Loading.Chunk.Center()), Loading.Chunk)";
    if (!takes(l, call, 2, 2)) {
        NOTE(l, "write %s", usage);
        return lost(l);
    }
    decl *of;
    const char *who = seen_one(l, call, "Chunks::Attach(Island, Loading.Chunk)", &of);
    if (!who) return lost(l);
    const value chunk = lower_expr(l, call->args.items[1]);
    if (chunk.type->kind != K_STRUCT || !str_eq_c(chunk.type->of->name, "FMatchChunk")) {
        if (chunk.type->kind != K_BAD) SAY(l, call->args.items[1]->at, "PUE0015: this is " STR_FMT ", and the chunk goes here: an FMatchChunk", STR_ARG(said_name(chunk.type)));
        if (chunk.type->kind != K_BAD) NOTE(l, "an ON(ChunkLoading) method is handed one: %s", usage);
        return lost(l);
    }
    l->chunks |= CHUNKS_USED;
    hides_state(l, call->at, "the chunks");
    put_seen(l, call->at, of, who, text("%s.Group", wrap(chunk)), false);
    return made("", &t_void);
}

static value chunks_call(lowering *l, const expr *call, const str n)
{
    if (str_eq_c(n, "Attach")) return chunk_attach(l, call);
    if (str_eq_c(n, "Size") && takes(l, call, 0, 0)) return (value){.s = text("%s.size", streaming(l, call->at, false)), .type = &t_float, .simple = true};
    if (str_eq_c(n, "Linger") && takes(l, call, 0, 0)) return (value){.s = text("%s.linger", streaming(l, call->at, false)), .type = &t_int, .simple = true};
    if (str_eq_c(n, "ChunkAt") && takes(l, call, 1, 1)) {
        const char *at = arg(l, call, 0, &t_vec3);
        return made(text("Chunks.ChunkAt(%s, %s.size)", at, streaming(l, call->at, false)), &t_int3);
    }
    const bool size = str_eq_c(n, "SetSize");
    if ((size || str_eq_c(n, "SetLinger")) && takes(l, call, 1, 1)) {
        const char *to = arg(l, call, 0, size ? &t_float : &t_int);
        put(l, call->at, "%s.%s = %s;", streaming(l, call->at, true), size ? "size" : "linger", to);
        return made("", &t_void);
    }
    if (size || str_eq_c(n, "SetLinger") || str_eq_c(n, "Size") || str_eq_c(n, "Linger") || str_eq_c(n, "ChunkAt")) return lost(l);
    SAY(l, call->at, "PUE0007: Chunks has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has SetSize(Centimeters), Size(), SetLinger(Ticks), Linger(), ChunkAt(Location) and Attach(Actor, Chunk)");
    return lost(l);
}

// A method that hears `d` has the package's chunks, whose own events it's made of
static void chunk_heard(lowering *l, const decl *d, const loc at)
{
    const bool loads = str_eq_c(d->name, "FChunkLoading");
    if (!loads && !str_eq_c(d->name, "FChunkUnloading")) return;
    l->chunks |= loads ? CHUNKS_LOAD : CHUNKS_UNLOAD;
    hides_state(l, at, "the chunks");
}

static void put_chunks(lowering *l)
{
    static const char *const sizes[] = {
        "event(EarlySpawned) UnrealChunks(with Main, mut Chunks.Streaming streaming) { streaming.size = 1600; } // The package's 16 meters",
        "",
    };
    static const char *const viewers[] = {
        "// Before the chunks are kept and made, by where this tick's code took each viewer",
        "[After(Chunks.Want)]",
        "[Before(Chunks.Keep)]",
        "system UnrealWant(mut Chunks.Streaming streaming, query (UPurrChunkViewerComponent viewer, Transform at) viewers, World world)",
        "{",
        "    foreach (var one in viewers)",
        "    {",
        "        PlayerID player = one.viewer.Player == default ? UnrealOwnerOf(world, one.entity) : one.viewer.Player;",
        "        Chunks.WantAt(streaming, Chunks.Viewer { player = player, dimension = one.viewer.Dimension, radius = one.viewer.Radius }, one.at.position);",
        "    }",
        "}",
        "",
    };
    static const char *const chunk[] = {
        "FMatchChunk UnrealChunk(Chunks.Chunk chunk, Chunks.Streaming streaming)",
        "{",
        "    return FMatchChunk { At = chunk.at, Dimension = chunk.dimension, Group = chunk.group, Audience = chunk.audience, Size = streaming.size };",
        "}",
        "",
    };
    const decl *viewer = cpp_find(&l->prog, str_from("UPurrChunkViewerComponent"));
    if (viewer && viewer->used) {
        l->chunks |= CHUNKS_USED;
        l->uses_owner = true;
        hides_state(l, viewer->at, "the Purr Chunk Viewer");
        PUT_LINES(l, viewers);
    }
    if (!l->chunks) return;
    PUT_LINES(l, sizes);
    if (l->chunks & (CHUNKS_LOAD | CHUNKS_UNLOAD)) PUT_LINES(l, chunk);
    for (int i = 0; i < 2; i++) {
        const char *name = i ? "Unloading" : "Loading";
        if (l->chunks & (i ? CHUNKS_UNLOAD : CHUNKS_LOAD))
            put(l, (loc){0}, "event(Chunks.%s) UnrealChunk%s(Chunks.Chunk chunk, Chunks.Streaming streaming) { Send(FChunk%s { Chunk = UnrealChunk(chunk, streaming) }); }", name, name, name);
    }
    put(l, (loc){0}, "");
}
