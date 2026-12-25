// The match's clock and its own time scale. Included by lower.c, above match_call.
//
// Both are purrc's, the same for every frontend: Match::DeltaTime(), Time() and FixedTime() are
// `delta`, `now` and `stepNow` of Purr's `Time`, which says which side of the physics step its code is on, and the
// scale itself is the singleton Time.Scale. What's lowered is the same whether or not a game sets the scale.

static const char *time_scale_of(lowering *l, const bool sets)
{
    reach(l, N_SCALE | (sets ? N_SCALE_SET : 0));
    return "purrScale";
}

static value clock_value(lowering *l, const char *said, const type *type)
{
    reach(l, N_TIME);
    return (value){.s = text("purrTime.%s", said), .type = type, .simple = true};
}

// What a constant comes to, where `e` is one: numbers, what's worked out of them, and constants of the class's or a file's
static bool constant_of(const lowering *l, const expr *e, double *out, const int depth)
{
    double a, b;
    if (depth > 16) return false;
    switch (e->kind) {
    case E_NUMBER: *out = strtod(str_to_cstr(e->name), NULL); return true;
    case E_PAREN: return constant_of(l, e->a, out, depth + 1);
    case E_UNARY:
        if (!constant_of(l, e->a, &a, depth + 1) || (!op(e, "-") && !op(e, "+"))) return false;
        *out = op(e, "-") ? -a : a;
        return true;
    case E_BINARY:
        if (!constant_of(l, e->a, &a, depth + 1) || !constant_of(l, e->b, &b, depth + 1)) return false;
        if (op(e, "+")) *out = a + b;
        else if (op(e, "-")) *out = a - b;
        else if (op(e, "*")) *out = a * b;
        else if (op(e, "/") && b != 0) *out = a / b;
        else return false;
        return true;
    case E_NAME:
    case E_SCOPE: {
        const decl *of = e->kind == E_SCOPE ? cpp_find(&l->prog, e->scope) : l->m ? l->m->owner : NULL;
        if (e->kind == E_NAME && find_local(l, e->name)) return false;
        const field *f = of ? field_of(of, e->name, NULL) : NULL;
        const decl *alone = !of || (!f && e->kind == E_NAME) ? lone_constant(l, e) : NULL;
        if (alone) f = &alone->fields.items[0];
        return f && f->constant && f->value && constant_of(l, cpp_parse_default((program *)(uintptr_t)&l->prog, f), out, depth + 1);
    }
    default: return false;
    }
}

// Match::SetTimeScale(Scale): 0 pauses the match, 1 is its normal speed
static value scale_set(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 1)) return lost(l);
    const expr *given = call->args.items[0];
    double is;
    if (constant_of(l, given, &is, 0) && !(is >= 0 && is <= 1)) {
        if (is > 1) SAY(l, given->at, "PUE0013: the match's time scale can't be more than 1 yet");
        else SAY(l, given->at, "PUE0013: the match's time scale can't be below 0");
        NOTE(l, "0 pauses the match, 1 is its normal speed, and a number between slows it down: Match::SetTimeScale(0.5f)");
        return lost(l);
    }
    const char *wanted = arg(l, call, 0, &t_float);
    put(l, call->at, "Time.SetScale(%s, %s, \"Match::TimeScale()\");", time_scale_of(l, true), wanted);
    return made("", &t_void);
}

// Match::DeltaTime() and the rest of the clock. False: `n` isn't of it
static bool clock_call(lowering *l, const expr *call, const str n, value *v)
{
    static const struct { const char *name, *is; } reads[] = {
        {"DeltaTime", "delta"}, {"Time", "now"}, {"FixedTime", "stepNow"}, {"FixedDeltaTime", "dt"}, {"UnscaledDeltaTime", "dt"}, {"Dt", "dt"},
        {"UnscaledTime", "t"}, {"T", "t"}, {"Tick", "tick"}, {"TimeScale", NULL},
    };
    if (str_eq_c(n, "SetTimeScale")) {
        *v = scale_set(l, call);
        return true;
    }
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) {
        if (!str_eq_c(n, reads[i].name)) continue;
        if (!takes(l, call, 0, 0)) *v = lost(l);
        else if (reads[i].is) *v = clock_value(l, reads[i].is, str_eq_c(n, "Tick") ? &t_int : &t_float);
        else *v = (value){.s = text("%s.value", time_scale_of(l, false)), .type = &t_float, .simple = true};
        return true;
    }
    return false;
}

// Whether this tick has the physics step: under a time scale not every one has. The plugin's own simulated classes ask it
static value steps_now(lowering *l, const expr *call)
{
    return takes(l, call, 0, 0) ? clock_value(l, "stepping", &t_bool) : lost(l);
}
