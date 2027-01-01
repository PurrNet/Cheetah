// What pushes a body at a place: Body->AddForceAtLocation(...), AddImpulseAtLocation, AddRadialForce and AddRadialImpulse, how
// fast a point of it goes, where its weight is centered, and its gravity and physics turned off and on. Included by lower.c,
// above body_call

// ERadialImpulseFalloff, as whether the push is less the farther away: "true" or "false". NULL, and said, where it's none
static const char *falloff_of(lowering *l, const expr *e)
{
    if (e->kind == E_PAREN) return falloff_of(l, e->a);
    const bool named = e->kind == E_NAME || (e->kind == E_SCOPE && str_eq_c(e->scope, "ERadialImpulseFalloff"));
    if (named && str_eq_c(e->name, "RIF_Constant")) return "false";
    if (named && str_eq_c(e->name, "RIF_Linear")) return "true";
    SAY(l, e->at, "PUE0005: write RIF_Constant or RIF_Linear here: as strong everywhere in the radius, or less the farther away");
    return NULL;
}

// The flag a call may end with, bVelChange or bAccelChange: "true", "false", or what says so
static const char *flag_of(lowering *l, const expr *call, const int at)
{
    return call->args.count > at ? arg(l, call, at, &t_bool) : "false";
}

static const char *const force_names[] = {"AddForceAtLocation", "AddImpulseAtLocation", "AddRadialForce", "AddRadialImpulse", "GetPhysicsLinearVelocityAtPoint",
    "GetCenterOfMass", "SetCenterOfMass", "SetMassOverrideInKg"};

// ...of the body of `e`, NULL for this one's. False where `n` is none of them
static bool force_call(lowering *l, const expr *call, const str n, const char *e, decl *of, value *v)
{
    enum { PUSH, KNOCK, BLOW, BLAST, SPEED, CENTER, MOVE, WEIGH };
    size_t which = 0;
    while (which < sizeof force_names / sizeof *force_names && !str_eq_c(n, force_names[which])) which++;
    if (which == sizeof force_names / sizeof *force_names) return false;
    *v = (value){.s = "default", .type = &bad};
    const bool radial = which == BLOW || which == BLAST, pushes = which == PUSH || which == KNOCK, ticks = which == PUSH || which == BLOW;
    const int least = radial ? 4 : pushes ? 2 : which == CENTER ? 0 : 1;
    if (!takes(l, call, least, least + (radial || which == WEIGH))) return lost(l), true;
    if (which == WEIGH) {
        // 0 is as its shapes make it
        const char *const over = call->args.count > 1 ? flag_of(l, call, 1) : "true", *const kilos = arg(l, call, 0, &t_float);
        const char *const mass = strcmp(over, "true") == 0 ? kilos : strcmp(over, "false") == 0 ? "0" : text("%s ? %s : 0", over, kilos);
        if (e) put_edit(l, call->at, "Box3D.Body", e, text("purrOther.mass = %s;", mass));
        else put(l, call->at, "%s.mass = %s;", body(l, true), mass);
        *v = made("", &t_void);
        return true;
    }
    if (which != MOVE) reach(l, N_PHYSICS);
    if (which == SPEED || which == CENTER) {
        const char *from = e ? text("%s.Get<Box3D.Body>(%s)", world(l, false), e) : body(l, false);
        if (which == CENTER) *v = made(text("purrPhysics.CenterOf(%s, true)", from), &t_vec3); // Of one that doesn't simulate too
        else {
            l->uses_speed_at = true;
            *v = made(text("UnrealSpeedAt(%s, purrPhysics, %s)", from, arg(l, call, 0, &t_vec3)), &t_vec3);
        }
        return true;
    }
    if (which == MOVE) {
        l->uses_center = of->centers = true;
        put_edit(l, call->at, "UnrealCentered", e ? e : me(l), text("purrOther.by = %s; purrOther.set = false;", arg(l, call, 0, &t_vec3)));
        *v = made("", &t_void);
        return true;
    }
    if (ticks) reach(l, N_TIME);
    const char *what;
    if (radial) {
        const char *from = arg(l, call, 0, &t_vec3), *radius = arg(l, call, 1, &t_float), *strength = arg(l, call, 2, &t_float), *less = falloff_of(l, call->args.items[3]);
        if (!less) return lost(l), true;
        l->uses_push_away = true;
        what = text("UnrealPushAway(%%s, purrPhysics, %s, %s, %s%s%s, %s, %s);", from, radius, ticks ? "(" : "", strength, ticks ? ") * purrTime.delta" : "", less, flag_of(l, call, 4));
    } else {
        const char *push = arg(l, call, 0, &t_vec3), *at = arg(l, call, 1, &t_vec3);
        l->uses_push_at = true;
        what = text("UnrealPushAt(%%s, purrPhysics, %s%s%s, %s);", ticks ? "(" : "", push, ticks ? ") * purrTime.delta" : "", at);
    }
    const char *const mark = strstr(what, "%s");
    const char *const line = text("%.*s%s%s", (int)(mark - what), what, e ? "purrOther" : body(l, true), mark + 2);
    if (e) put_edit(l, call->at, "Box3D.Body", e, line);
    else put(l, call->at, "%s", line);
    *v = made("", &t_void);
    return true;
}

// Body->SetEnableGravity(on), as the gravityScale of the body of `e`, a `whose`'s (NULL: this one's): pulled again, it is as
// hard as before
static const char *pulls_again(lowering *l, const char *on, const char *e, decl *whose)
{
    if (strcmp(on, "false") == 0) return "0";
    l->uses_gravity = whose->floats = true;
    const char *const scale = text("UnrealGravityOf(%s, %s)", world(l, false), e ? e : me(l));
    return strcmp(on, "true") == 0 ? scale : text("(%s) ? %s : 0", on, scale);
}

static void put_forces(lowering *l)
{
    static const char *const push_at[] = {
        "// A push at a point of a body, which turns it about where its weight is centered",
        "void UnrealPushAt(mut Box3D.Body body, Box3D.Physics physics, float3 push, float3 at)",
        "{",
        "    body.impulse += push;",
        "    body.angularImpulse += Math.Cross(at - physics.CenterOf(body), push);",
        "}",
        "",
    };
    static const char *const shoves[] = {
        "// A character's push of a body it walks into, and its weight on one it stands on. It's told, and not done, so that a crowd's",
        "// methods run on all threads: the body has it at the tick's end, for the next step",
        "event UnrealShoved { float3 push; float3 at; }",
        "",
        "event(UnrealShoved heard) UnrealShove(Box3D.Physics physics, mut Box3D.Body body) { UnrealPushAt(body, physics, heard.push, heard.at); }",
        "",
        "// What its capsule is beside, that way, pushed there: by `first` where it stands still, and by the force `on` as it goes, or",
        "// where it was pushed the tick before (`goes`)",
        "void UnrealPushBeside(Box3D.Physics physics, World world, Entity e, Transform at, float3 way, bool goes, float first, float on, bool mass, bool offset, float height, float dt)",
        "{",
        "    if (!world.TryGet<Box3D.Capsule>(e, out var capsule)) return;",
        "    mut var filter = Box3D.QueryFilter { };",
        "    if (world.TryGet<Box3D.CollisionFilter>(e, out var its)) filter = Box3D.QueryFilter { category = its.category, mask = its.mask };",
        "    mut var ignore = Box3D.Body { };",
        "    if (world.TryGet<Box3D.Body>(e, out var own)) ignore = own;",
        "    if (!physics.Cast(capsule, $A, quaternion.identity, $A + way * 6, out var met, ignore, filter)) return;",
        "    if (!world.TryGet<Box3D.Body>(met.entity, out var body) || body.type != Box3D.BodyType.Dynamic) return;",
        "    mut float3 point = met.point;",
        "    if (offset)",
        "    {",
        "        var box = physics.ExtentOf(body);",
        "        point.z = (box.low.z + box.high.z + (box.high.z - box.low.z) * height) * 0.5;",
        "    }",
        "    mut float push = !goes && Math.LengthSq(body.velocity) < 1 ? first : on * dt;",
        "    if (mass) push *= physics.MassOf(body);",
        "    met.entity.Send(UnrealShoved { push = met.normal * -push, at = point });",
        "}",
        "",
    };
    static const char *const push_away[] = {
        "// One away from a point, of a body whose weight is centered within `radius` of it. `less`: the farther, the weaker, none at",
        "// the radius. `speed`: whatever it weighs",
        "void UnrealPushAway(mut Box3D.Body body, Box3D.Physics physics, float3 at, float radius, float strength, bool less, bool speed)",
        "{",
        "    if (body.type != Box3D.BodyType.Dynamic) return;",
        "    float3 way = physics.CenterOf(body) - at;",
        "    float far = Math.Length(way);",
        "    if (far > radius || far < 0.0001) return;",
        "    float3 push = way / far * (less ? strength * (1 - far / radius) : strength);",
        "    if (speed) body.velocity += push;",
        "    else body.impulse += push;",
        "}",
        "",
    };
    static const char *const speed_at[] = {
        "// How fast a point of a body goes, its turning included",
        "float3 UnrealSpeedAt(Box3D.Body body, Box3D.Physics physics, float3 at)",
        "{",
        "    // One that doesn't simulate turns about where it is, and its speed is of that",
        "    if (body.type == Box3D.BodyType.Kinematic && body.stepType == Box3D.BodyType.Kinematic) return body.velocity + Math.Cross(body.angularVelocity, at - body.position);",
        "    return body.velocity + Math.Cross(body.angularVelocity, at - physics.CenterOf(body));",
        "}",
        "",
    };
    static const char *const center[] = {
        "// How far from where its shapes center a body's weight it's to be, and where that is, known as Box3D has the body",
        "[Before(Box3D.PhysicsStages.Step)]",
        "component UnrealCentered",
        "{",
        "    float3 by;",
        "    float3 own;",
        "    bool known;",
        "    bool set;",
        "}",
        "",
        "void UnrealPutCenter(Box3D.Physics physics, mut Box3D.Body body, mut UnrealCentered center)",
        "{",
        "    if (!center.known) center.own = physics.LocalCenterOf(body, true);",
        "    center.known = true;",
        "    center.set = true;",
        "    body.automaticCenterOfMass = false;",
        "    body.centerOfMass = center.own + center.by;",
        "}",
        "",
        "// As it's made, with what its shapes weigh (Box3D's WeighEarly)",
        "event(Spawned) UnrealCenterMade(Box3D.Physics physics, mut Box3D.Body body, mut UnrealCentered center)",
        "{",
        "    if ((body.weighed & 8) != 0) UnrealPutCenter(physics, body, center);",
        "}",
        "",
        "// In the step, once its shapes are on it and before what it weighs is told Box3D",
        "[Stage(Box3D.PhysicsStages.Step, 18)]",
        "system UnrealCenter(Box3D.Physics physics, mut Box3D.Body body, mut UnrealCentered center)",
        "{",
        "    if (center.set || body.id == 0 || body.type == Box3D.BodyType.Static) return;",
        "    if (!center.known && physics.stamp == 0) return; // Where its shapes center it is known once a step was taken",
        "    UnrealPutCenter(physics, body, center);",
        "}",
        "",
    };
    static const char *const simulate[] = {
        "// Simulate Physics, on and off. One that stops simulating stands where it is, as Unreal's does: Box3D's would go on at the",
        "// speed it had. One that didn't simulate goes on at the speed code gave it",
        "void UnrealSimulate(mut Box3D.Body body, bool on)",
        "{",
        "    if (!on && body.type == Box3D.BodyType.Dynamic)",
        "    {",
        "        body.velocity = float3(0);",
        "        body.angularVelocity = float3(0);",
        "    }",
        "    body.type = on ? Box3D.BodyType.Dynamic : Box3D.BodyType.Kinematic;",
        "}",
        "",
    };
    static const char *const gravity[] = {
        "// The Gravity Scale in the Details of a Purr Body whose gravity code turns off and on, where it's neither 0 nor 1",
        "component UnrealGravity { float scale = 1; }",
        "",
        "float UnrealGravityOf(World world, Entity e) { return world.TryGet<UnrealGravity>(e, out var its) ? its.scale : 1; }",
        "",
    };
    if (l->uses_simulate) PUT_LINES(l, simulate);
    if (l->uses_gravity) PUT_LINES(l, gravity);
    if (l->uses_push_at) PUT_LINES(l, push_at);
    if (l->uses_shoves) PUT_LINES(l, shoves);
    if (l->uses_push_away) PUT_LINES(l, push_away);
    if (l->uses_speed_at) PUT_LINES(l, speed_at);
    if (l->uses_center) PUT_LINES(l, center);
}
