// Where a type's floats are, for generated code that has its bytes and wants
// every NaN in them the one (purr/nan.h).

typedef struct float_run {
    int64_t at;
    int64_t count;
    bool wide;
} float_run;
typedef VEC(float_run) float_runs;

static void float_runs_add(float_runs *runs, const int64_t at, const int64_t count, const bool wide)
{
    float_run *last = runs->count ? &runs->items[runs->count - 1] : NULL;
    if (last && last->wide == wide && last->at + last->count * (wide ? 8 : 4) == at) last->count += count;
    else vec_push(*runs, ((float_run){at, count, wide}));
}

static void float_runs_of(float_runs *runs, const type t, const int64_t at)
{
    switch (t.kind) {
    case TY_FLOAT: case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4: case TY_QUATERNION:
    case TY_FLOAT2X2: case TY_FLOAT3X3: case TY_FLOAT4X4: case TY_COLOR: case TY_RECT:
        float_runs_add(runs, at, type_layout(t).size / 4, false);
        return;
    case TY_DOUBLE: case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4:
    case TY_DOUBLE2X2: case TY_DOUBLE3X3: case TY_DOUBLE4X4:
        float_runs_add(runs, at, type_layout(t).size / 8, true);
        return;
    case TY_ARRAY: {
        const type element = t.decl->fields.items[0].type;
        const int64_t size = type_layout(element).size;
        for (int64_t i = 0; i < t.decl->array_length; i++) {
            const int before = runs->count;
            float_runs_of(runs, element, at + i * size);
            if (!before && !runs->count) return; // An element of none, however many there are
        }
        return;
    }
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: {
        if (t.decl->is_shared) return; // (A number: what it has is in its store)
        int64_t place = at;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const type f = t.decl->fields.items[i].type;
            const layout l = type_layout(f);
            place = at + (place - at + l.align - 1) / l.align * l.align;
            float_runs_of(runs, f, place);
            place += l.size;
        }
        return;
    }
    default: return;
    }
}

// Writes the table `name` of `t`'s floats, and gives how many runs it has: 0
// for a type with none, which has no table.
static int gen_floats(sb *o, const type t, const char *indent, const char *name)
{
    float_runs runs = {0};
    float_runs_of(&runs, t, 0);
    const int count = runs.count;
    if (count) {
        sb_printf(o, "%sstatic const purr_floats %s[] = {", indent, name);
        for (int i = 0; i < count; i++) {
            sb_printf(o, "%s{%lldu, %lldu, %s}", i ? ", " : "", (long long)runs.items[i].at, (long long)runs.items[i].count,
                      runs.items[i].wide ? "true" : "false");
        }
        sb_put(o, "};\n");
    }
    return count;
}
