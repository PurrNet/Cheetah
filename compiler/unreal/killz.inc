// The level's Kill Z: an Actor that physics or its Purr Character Movement moves is destroyed once it's under it, as Unreal's
// CheckStillInWorld does, or its class's FellOutOfWorld runs instead. What nothing moves stays, as in Unreal. The plugin
// writes each level's height as it opens (FPurrBuild::LevelText), and one under everything where its World Bounds Checks are
// off. Included by lower.c, after lifespans.inc.

// Super::FellOutOfWorld(dmgType): Unreal's own, which destroys it
static bool fell_call(lowering *l, const expr *call, const str n, value *v)
{
    if (!str_eq_c(n, "FellOutOfWorld")) return false;
    put_destroy(l, call->at, me(l));
    *v = made("", &t_void);
    return true;
}

// The match has no UDamageType, so neither the method nor what calls it takes one (call_method)
static void find_falls(lowering *l)
{
    if (!l->physics) return;
    find_own_endings(l, "FellOutOfWorld", "purrFellOut", ENDS_FALL);
    for (int i = 0; i < l->prog.decls.count; i++) {
        method *own = l->prog.decls.items[i]->simulated ? cpp_method(l->prog.decls.items[i], str_from("FellOutOfWorld")) : NULL;
        if (own) own->params.count = 0;
    }
}

// Unreal asks as physics hands an Actor its new place
static void put_fall_order(lowering *l)
{
    put(l, (loc){0}, "[After(Box3D.PhysicsStages.Step)]");
}

static void put_fall_guard(lowering *l, const method *m)
{
    reach(l, N_BOUNDS);
    put(l, m->at, "if (!%s.TryGet<Box3D.Body>(this, out var purrFalls) || !UnrealFell(%s, this, purrFalls, %s, purrBounds)) return;", world(l, false), world(l, false), place(l, false));
}

static void put_kill_z(lowering *l)
{
    if (!l->physics) return;
    put(l, (loc){0}, "// World Settings > World > Kill Z, which each level says as it opens");
    put(l, (loc){0}, "singleton UnrealWorldBounds { float killZ = -1048575; }");
    put(l, (loc){0}, "");
    put(l, (loc){0}, "bool UnrealFell(World world, Entity e, Box3D.Body body, Transform at, UnrealWorldBounds bounds)");
    put(l, (loc){0}, "{");
    const decl *walks = cpp_find(&l->prog, str_from("UPurrCharacterMovement"));
    put(l, (loc){0}, "    if (%s) return false;", walks && walks->used ? "(body.type != Box3D.BodyType.Dynamic || body.asleep) && !world.Has<UPurrCharacterMovement>(e)" : "body.type != Box3D.BodyType.Dynamic || body.asleep");
    put(l, (loc){0}, "    return %s < bounds.killZ;", l->attaches ? "world.LocalToWorld(e).c3.z" : "at.position.z");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}

static void put_kill_z_end(lowering *l)
{
    if (!l->physics) return;
    put_fall_order(l);
    put(l, (loc){0}, "system UnrealKillZ(Box3D.Body body, Transform at, UnrealWorldBounds bounds, %sWorld world, with ASimulatedActor%s)", l->attaches && l->level_parents ? "mut " : "", without_own(l, ENDS_FALL));
    put(l, (loc){0}, "{");
    put_end_where(l, "UnrealFell(world, this, body, at, bounds)");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}
