// The player's camera and screen: Input::DeprojectMousePositionToWorld and the rest that
// APlayerController answers, of the player whose input it is, and FPlayerCamera::Of(Player), any player's camera. Every
// input carries the camera; the pointer, the viewport's size and the control rotation are fields
// of the input only where the code asks them, filled by the plugin through UnrealScreen each frame. So each is worked
// out in the match, the same on every machine. Included by lower.c, above input_call, after traces.inc.

static void screens(lowering *l, const unsigned bits)
{
    if ((l->screens & bits) == bits) return;
    l->screens |= bits;
    l->grew = true; // The input is written before the code
}

// ETouchIndex::Touch1, a finger the input sends from here on: its number from 0, or -1 once said. `at`: its place too
static int touch_of(lowering *l, const expr *e, const bool at)
{
    int finger = -1;
    for (int i = 0; e->kind == E_SCOPE && str_eq_c(e->scope, "ETouchIndex") && i < 10; i++)
        if (str_eq_c(e->name, text("Touch%d", i + 1))) finger = i;
    if (e->kind == E_NUMBER && e->name.len == 1 && e->name.ptr[0] >= '0' && e->name.ptr[0] <= '9') finger = e->name.ptr[0] - '0';
    if (finger < 0) {
        SAY(l, e->at, "PUE0005: write the finger here, ETouchIndex::Touch1 to ETouchIndex::Touch10: the player's input sends those the code names");
        NOTE(l, "for each of several, call a method with what it's to do for each: if (Input::IsKeyDown(EKeys::TouchKeys[ETouchIndex::Touch2])) Pinch();");
        return -1;
    }
    reach(l, N_ACTIONS);
    screens(l, SCREEN_TOUCHES);
    l->grew |= !(l->touches >> finger & 1) || (at && !(l->touched_at >> finger & 1));
    l->touches |= 1u << finger;
    if (at) l->touched_at |= 1u << finger;
    return finger;
}

// The turn as Unreal's axes have it: a camera is sent looking along its z, with its x to the right
static char *looking(const char *turn)
{
    return text("Math.Mul(%s, quaternion(-0.5, -0.5, -0.5, 0.5))", turn);
}

// FPlayerCamera::Of(Player)
static value camera_of(lowering *l, const expr *call, const str n)
{
    if (!str_eq_c(n, "Of")) {
        SAY(l, call->at, "PUE0007: FPlayerCamera has no " STR_FMT, STR_ARG(n));
        NOTE(l, "write FPlayerCamera::Of(Player)");
        return lost(l);
    }
    return takes(l, call, 1, 1) ? made(text("PurrPlayerCamera.Of(%s)", arg(l, call, 0, &t_player)), &t_camera) : lost(l);
}

// Cam.Location
static value camera_member(lowering *l, const value cam, const loc at, const str n)
{
    static const struct {
        const char *cpp, *purr;
        const type *is;
    } plain[] = {
        {"Location", "%s.position", &t_vec3}, {"AspectRatio", "%s.aspect", &t_float}, {"NearClipPlane", "%s.nearClipPlane", &t_float},
        {"FarClipPlane", "%s.farClipPlane", &t_float}, {"bOrthographic", "%s.orthographic", &t_bool},
    };
    const char *c = wrap(cam);
    for (size_t i = 0; i < sizeof plain / sizeof *plain; i++)
        if (str_eq_c(n, plain[i].cpp)) return (value){.s = text(plain[i].purr, c), .type = plain[i].is, .simple = cam.simple};
    if (str_eq_c(n, "Rotation")) return turn_made(l, looking(text("%s.rotation", c)));
    if (str_eq_c(n, "FOV") || str_eq_c(n, "OrthoWidth")) {
        const value one = {.s = once(l, cam, &t_camera, at)};
        if (str_eq_c(n, "OrthoWidth")) return (value){.s = text("%s.orthographicSize * 2.0 * %s.aspect", one.s, one.s), .type = &t_float, .compound = true};
        screens(l, SCREEN_ACROSS);
        return made(text("UnrealAcross(%s.fieldOfView, %s.aspect)", one.s, one.s), &t_float);
    }
    SAY(l, at, "PUE0007: an FPlayerCamera has no '" STR_FMT "'", STR_ARG(n));
    NOTE(l, "it has Location, Rotation, FOV, AspectRatio, NearClipPlane, FarClipPlane, bOrthographic and OrthoWidth");
    return lost(l);
}

// Where a call puts its answers: each argument from the `from`th. Whether each is a local that can take it as it is
static bool answers_in(lowering *l, const expr *call, const int from, const int count, const type *is, const char *usage, value *to, bool *plain)
{
    *plain = true;
    for (int i = 0; i < count; i++) {
        const expr *e = call->args.items[from + i];
        to[i] = lower_expr(l, e);
        if (to[i].type->kind == K_BAD) return false;
        if (!same(to[i].type, is) && !(number(to[i].type) && number(is))) {
            SAY(l, e->at, "PUE0005: this is " STR_FMT ", and " STR_FMT "'s answer is " STR_FMT, STR_ARG(said_name(to[i].type)), STR_ARG(call->a->name), STR_ARG(said_name(is)));
            NOTE(l, "write Input::%s", usage);
            return false;
        }
        if (!can_change(l, e, to[i])) return false;
        *plain &= e->kind == E_NAME && to[i].local && same(to[i].type, is);
    }
    return true;
}

// `asks`, a call without its answers and its end, whose value is whether there is one
static value answered(lowering *l, const expr *call, const char *asks, const value *to, const int count, const type *is, const bool plain)
{
    sb out = {0};
    sb_put(&out, asks);
    if (plain) {
        for (int i = 0; i < count; i++) {
            changes(l, to[i].local->slot);
            sb_printf(&out, ", out %s", to[i].s);
        }
        sb_put(&out, ")");
        return made(out.data, &t_bool);
    }
    const int id = ++l->made;
    for (int i = 0; i < count; i++) sb_printf(&out, ", out var purrAnswer%d_%d", id, i);
    put(l, call->at, "var purrAsked%d = %s);", id, out.data);
    for (int i = 0; i < count; i++)
        put_change(l, call->at, to[i], "", text(" = %s", as(l, (value){.s = text("purrAnswer%d_%d", id, i), .type = is, .simple = true}, to[i].type, call->at)));
    return l->line == call ? made("", &t_void) : (value){.s = text("purrAsked%d", id), .type = &t_bool, .simple = true};
}

// What APlayerController answers of its camera and its screen. False for a name that is none of them
static bool screen_call(lowering *l, const expr *call, const str n, value *v)
{
    static const struct {
        const char *name, *usage;
        int args;
    } asked[] = {
        {"DeprojectMousePositionToWorld", "(Location, Direction)", 2}, {"DeprojectScreenPositionToWorld", "(X, Y, Location, Direction)", 4},
        {"ProjectWorldLocationToScreen", "(World, Screen)", 2}, {"GetMousePosition", "(X, Y)", 2}, {"GetViewportSize", "(X, Y)", 2},
        {"GetPlayerViewPoint", "(Location, Rotation)", 2}, {"GetControlRotation", "()", 0}, {"GetHitResultUnderCursor", "(ECC_Visibility, false, Hit)", 3},
        {"GetHitResultAtScreenPosition", "(Screen, ECC_Visibility, false, Hit)", 4}, {"GetHitResultUnderFinger", "(ETouchIndex::Touch1, ECC_Visibility, false, Hit)", 4},
        {"GetInputTouchState", "(ETouchIndex::Touch1, X, Y, bPressed)", 4},
    };
    size_t which = 0;
    while (which < sizeof asked / sizeof *asked && !str_eq_c(n, asked[which].name)) which++;
    if (which == sizeof asked / sizeof *asked) return false;
    const char *usage = text("%s%s", asked[which].name, asked[which].usage);
    *v = (value){.s = "", .type = &bad};
    if (!takes(l, call, asked[which].args, asked[which].args)) {
        NOTE(l, "write Input::%s", usage);
        *v = lost(l);
        return true;
    }
    if (!of_this_tick(l, call->at, text("Input::%s", asked[which].name))) {
        *v = lost(l);
        return true;
    }
    const bool finger = str_eq_c(n, "GetHitResultUnderFinger"), state = str_eq_c(n, "GetInputTouchState");
    const int touch = finger || state ? touch_of(l, call->args.items[0], true) : 0;
    if (touch < 0) {
        *v = lost(l);
        return true;
    }
    reach(l, N_ACTIONS);
    if (!state) screens(l, SCREEN_CAMERA);
    static const char mouse[] = "purrInput.purrPointing, float2(float(purrInput.purrMouse.x), float(purrInput.purrMouse.y))";
    value to[2];
    bool plain;
    if (str_eq_c(n, "GetControlRotation")) {
        screens(l, SCREEN_CONTROL | SCREEN_FACING);
        *v = made("UnrealFacing(purrInput.purrCamera.angles + purrInput.purrControl)", &t_turn);
    } else if (str_eq_c(n, "GetPlayerViewPoint")) {
        value at, turn;
        if (!answers_in(l, call, 0, 1, &t_vec3, usage, &at, &plain) || !answers_in(l, call, 1, 1, &t_turn, usage, &turn, &plain)) *v = lost(l);
        else {
            screens(l, SCREEN_FACING);
            put_change(l, call->at, at, "", " = PurrCameraPlace(purrInput.purrCamera)");
            put_change(l, call->at, turn, "", " = UnrealFacing(purrInput.purrCamera.angles)");
            *v = made("", &t_void);
        }
    } else if (state) {
        value held;
        if (!answers_in(l, call, 1, 2, &t_float, usage, to, &plain) || !answers_in(l, call, 3, 1, &t_bool, usage, &held, &plain)) *v = lost(l);
        else {
            for (int i = 0; i < 2; i++)
                put_change(l, call->at, to[i], "", text(" = %s", as(l, (value){.s = text("purrInput.purrTouchAt%d.%c", touch, 'x' + i), .type = &t_int, .simple = true}, to[i].type, call->at)));
            put_change(l, call->at, held, "", text(" = purrInput.purrTouch%d", touch));
            *v = made("", &t_void);
        }
    } else if (str_eq_c(n, "GetViewportSize")) {
        screens(l, SCREEN_SIZE);
        if (!answers_in(l, call, 0, 2, &t_int, usage, to, &plain)) *v = lost(l);
        else {
            for (int i = 0; i < 2; i++)
                put_change(l, call->at, to[i], "", text(" = %s", as(l, (value){.s = text("purrInput.purrScreen.%c", 'x' + i), .type = &t_int, .simple = true}, to[i].type, call->at)));
            *v = made("", &t_void);
        }
    } else if (str_eq_c(n, "GetMousePosition")) {
        screens(l, SCREEN_MOUSE);
        if (!answers_in(l, call, 0, 2, &t_float, usage, to, &plain)) *v = lost(l);
        else {
            put(l, call->at, "if (purrInput.purrPointing)");
            put(l, (loc){0}, "{");
            l->depth++;
            for (int i = 0; i < 2; i++)
                put_change(l, call->at, to[i], "", text(" = %s", as(l, (value){.s = text("purrInput.purrMouse.%c", 'x' + i), .type = &t_int, .simple = true}, to[i].type, call->at)));
            l->depth--;
            put(l, (loc){0}, "}");
            *v = l->line == call ? made("", &t_void) : (value){.s = "purrInput.purrPointing", .type = &t_bool, .simple = true};
        }
    } else if (str_eq_c(n, "ProjectWorldLocationToScreen")) {
        screens(l, SCREEN_SIZE | SCREEN_PROJECT);
        const char *at = arg(l, call, 0, &t_vec3);
        *v = !answers_in(l, call, 1, 1, &t_vec2, usage, to, &plain) ? lost(l)
            : answered(l, call, text("UnrealOnScreen(purrInput.purrCamera, purrInput.purrScreen, %s", at), to, 1, &t_vec2, plain);
    } else if (str_starts_with_c(n, "Deproject")) {
        const bool pointer = str_eq_c(n, "DeprojectMousePositionToWorld");
        screens(l, SCREEN_SIZE | SCREEN_RAY | (pointer ? SCREEN_MOUSE : 0));
        const char *at = pointer ? mouse : text("true, float2(%s, %s)", arg(l, call, 0, &t_float), arg(l, call, 1, &t_float));
        *v = !answers_in(l, call, pointer ? 0 : 2, 2, &t_vec3, usage, to, &plain) ? lost(l)
            : answered(l, call, text("UnrealRay(purrInput.purrCamera, purrInput.purrScreen, %s", at), to, 2, &t_vec3, plain);
    } else {
        const int first = finger || str_eq_c(n, "GetHitResultAtScreenPosition");
        const expr *complexes = call->args.items[first + 1], *into = call->args.items[first + 2];
        const int bit = channel_of(call->args.items[first]);
        const value hit = lower_expr(l, into);
        if (bit < 0) SAY(l, call->args.items[first]->at, "PUE0005: write the channel here, like ECC_Visibility or ECC_GameTraceChannel1, up to ECC_GameTraceChannel16");
        if (complexes->kind != E_BOOL || !str_eq_c(complexes->name, "false")) {
            SAY(l, complexes->at, "PUE0005: write false here: an Actor of the match has one collision, which every trace asks");
        }
        const bool local = hit.type->kind == K_STRUCT && str_eq_c(hit.type->of->name, "FHitResult") && hit.local;
        if (!local && hit.type->kind != K_BAD) SAY(l, into->at, "PUE0005: what's under it goes in a local: FHitResult Hit; if (Input::%s) ...", usage);
        if (bit < 0 || !local || complexes->kind != E_BOOL || !str_eq_c(complexes->name, "false") || !can_change(l, into, hit)) {
            *v = lost(l);
            return true;
        }
        changes(l, hit.local->slot);
        screens(l, SCREEN_SIZE | SCREEN_RAY | SCREEN_UNDER | (first ? 0 : SCREEN_MOUSE));
        l->physics = true;
        l->traces[0] |= T_ONE << T_LINE;
        reach(l, N_PHYSICS);
        use(l, hit.type->of);
        const long long channel = 1LL << bit;
        *v = made(text("UnrealUnderScreen(purrPhysics, %s, purrInput.purrCamera, purrInput.purrScreen, %s, Box3D.QueryFilter { category = %lld }, %s, out %s)", world(l, false),
            finger ? text("purrInput.purrTouch%d, float2(float(purrInput.purrTouchAt%d.x), float(purrInput.purrTouchAt%d.y))", touch, touch, touch) : first ? text("true, %s", arg(l, call, 0, &t_vec2)) : mouse, channel, channel & l->objects ? "false" : "true", hit.s), &t_bool);
    }
    return true;
}

// The input's own fields of the screen, and UnrealScreen's, which the plugin writes: `sent` for the input's
static void put_screen_fields(lowering *l, const bool sent)
{
    static const struct {
        unsigned bit;
        const char *type, *field, *here;
    } fields[] = {
        {SCREEN_MOUSE, "int2", "purrMouse", "mouse"}, {SCREEN_MOUSE, "bool", "purrPointing", "pointing"}, {SCREEN_SIZE, "int2", "purrScreen", "size"},
        {SCREEN_CONTROL, "int3", "purrControl", "control"},
    };
    for (size_t i = 0; i < sizeof fields / sizeof *fields; i++)
        if (l->screens & fields[i].bit) put(l, (loc){0}, "%s%s %s;", sent && fields[i].type[0] == 'i' ? "[Absolute] " : "", fields[i].type, sent ? fields[i].field : fields[i].here);
    for (int i = 0; i < 10; i++) {
        if (l->touches >> i & 1) put(l, (loc){0}, "bool %s%d;", sent ? "purrTouch" : "touch", i);
        if (l->touched_at >> i & 1) put(l, (loc){0}, "%sint2 %s%d;", sent ? "[Absolute] " : "", sent ? "purrTouchAt" : "touchAt", i);
    }
}

static void put_screen_sample(lowering *l)
{
    if (l->screens & SCREEN_MOUSE) {
        put(l, (loc){0}, "    purrMouse = screen.mouse;");
        put(l, (loc){0}, "    purrPointing = screen.pointing;");
    }
    if (l->screens & SCREEN_SIZE) put(l, (loc){0}, "    purrScreen = screen.size;");
    if (l->screens & SCREEN_CONTROL) put(l, (loc){0}, "    purrControl = screen.control;");
    for (int i = 0; i < 10; i++) {
        if (l->touches >> i & 1) put(l, (loc){0}, "    purrTouch%d = screen.touch%d;", i, i);
        if (l->touched_at >> i & 1) put(l, (loc){0}, "    purrTouchAt%d = screen.touchAt%d;", i, i);
    }
}

static void put_cameras(lowering *l)
{
    static const char *const facing[] = {
        "// A camera's sent angles as an FRotator: how far down, to the right and to the left, in 1/16777216 of a turn",
        "float UnrealDegreesOf(int part) { return float(((part + 8388608) & 16777215) - 8388608) * 0.000021457672119140625; }",
        "float3 UnrealFacing(int3 angles) { return float3(-UnrealDegreesOf(angles.x), UnrealDegreesOf(angles.y), -UnrealDegreesOf(angles.z)); }",
        "",
    };
    static const char *const across[] = {
        "// A field of view up and down as Unreal has it, across",
        "float UnrealAcross(float up, float aspect) { return Math.Degrees(2.0 * Math.Atan(Math.Tan(Math.Radians(up) * 0.5) * aspect)); }",
        "",
    };
    static const char *const ray[] = {
        "// APlayerController::DeprojectScreenPositionToWorld: a pixel's place on the near plane, and the way through it",
        "bool UnrealRay(PurrCameraSent camera, int2 screen, bool there, float2 at, out float3 from, out float3 way)",
        "{",
        "    from = float3(0);",
        "    way = float3(0);",
        "    if (!there || screen.x <= 0 || screen.y <= 0 || camera.lens.aspect <= 0) return false;",
        "    var turn = PurrCameraTurn(camera);",
        "    var near = PurrCameraNear(camera);",
        "    var flat = PurrCameraOrthographic(camera);",
        "    float up = flat ? PurrCameraSize(camera) : Math.Tan(Math.Radians(PurrCameraFieldOfView(camera)) * 0.5);",
        "    var side = float3((at.x * 2.0 / float(screen.x) - 1.0) * up * PurrCameraAspect(camera), (1.0 - at.y * 2.0 / float(screen.y)) * up, 0);",
        "    way = Math.Rotate(turn, float3(0, 0, 1));",
        "    if (flat)",
        "    {",
        "        from = PurrCameraPlace(camera) + Math.Rotate(turn, side) + way * near;",
        "        return true;",
        "    }",
        "    way += Math.Rotate(turn, side);",
        "    from = PurrCameraPlace(camera) + way * near;",
        "    way = Math.Normalize(way);",
        "    return true;",
        "}",
        "",
    };
    static const char *const project[] = {
        "// APlayerController::ProjectWorldLocationToScreen: the pixel a place is seen at, false behind the camera",
        "bool UnrealOnScreen(PurrCameraSent camera, int2 screen, float3 at, out float2 where)",
        "{",
        "    where = float2(0);",
        "    if (screen.x <= 0 || screen.y <= 0 || camera.lens.aspect <= 0) return false;",
        "    var seen = Math.Rotate(Math.Inverse(PurrCameraTurn(camera)), at - PurrCameraPlace(camera));",
        "    var flat = PurrCameraOrthographic(camera);",
        "    if (!flat && seen.z <= 0) return false;",
        "    float up = flat ? PurrCameraSize(camera) : Math.Tan(Math.Radians(PurrCameraFieldOfView(camera)) * 0.5) * seen.z;",
        "    where = float2((seen.x / (up * PurrCameraAspect(camera)) + 1.0) * 0.5 * float(screen.x), (1.0 - seen.y / up) * 0.5 * float(screen.y));",
        "    return true;",
        "}",
        "",
    };
    static const char *const under[] = {
        "// APlayerController::GetHitResultAtScreenPosition, as far as Unreal's traces it",
        "bool UnrealUnderScreen(Box3D.Physics physics, World world, PurrCameraSent camera, int2 screen, bool there, float2 at, Box3D.QueryFilter filter, bool sensors,",
        "    out FHitResult hit)",
        "{",
        "    hit = FHitResult { };",
        "    if (!UnrealRay(camera, screen, there, at, out var from, out var way)) return false;",
        "    return UnrealTrace(physics, world, from, from + way * 100000.0, default, filter, sensors, out hit);",
        "}",
        "",
    };
    if (l->screens & SCREEN_FACING) PUT_LINES(l, facing);
    if (l->screens & SCREEN_ACROSS) PUT_LINES(l, across);
    if (l->screens & SCREEN_RAY) PUT_LINES(l, ray);
    if (l->screens & SCREEN_PROJECT) PUT_LINES(l, project);
    if (l->screens & SCREEN_UNDER) PUT_LINES(l, under);
}
