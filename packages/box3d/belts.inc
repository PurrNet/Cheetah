// The bodies whose surface goes while they stay where they are (Belt, box3d.purr), for the step after: Box3D's own
// (b3World_MoveBelts). Included by bridge.c, in a game that has none too: nothing calls it there.

static b3Belt *belts;
static int32_t belt_count, belt_room;

// How fast the surface of an entity's body goes in the step after, or of one of its shapes (0: of each that isn't laid on its
// own). One that isn't a number is no belt, and an error says so once.
void b3t_lay_belt(const purr_entity entity, const int64_t body, const int64_t shape, const purr_float3 velocity, const purr_float3 spin, purr_resident *state)
{
    (void)state;
    if (!active || body == 0) return;
    const b3BodyId id = body_of(active, body);
    if (!b3Body_IsValid(id)) return;
    const bool goes = numbers_good3(velocity);
    if (!goes || !numbers_good3(spin)) {
        const purr_float3 place = float3(b3ToVec3(b3Body_GetPosition(id)));
        if (!goes) number_refused(&entity, place, number_wrong(velocity), PURR_NUMBER_ANY, "belt's velocity", "so it carries nothing");
        else number_refused(&entity, place, number_wrong(spin), PURR_NUMBER_ANY, "belt's spin", "so it carries nothing");
        return;
    }
    if (b3Body_GetType(id) == b3_dynamicBody) return; // It goes itself
    belts = grown(belts, belt_count, &belt_room, sizeof *belts);
    belts[belt_count++] = (b3Belt){.body = id.index1 - 1, .shape = shape ? shape_of(active, shape).index1 - 1 : -1, .velocity = vec(velocity), .spin = vec(spin)};
}

// The shapes a copy of another shard's body was given past its first `had`: Box3D lists the newest first
void b3t_copied_shapes(const int64_t body, const int32_t had, purr_list_out *out)
{
    purr_list_out_count(out, 0);
    const b3BodyId id = body_of(active, body);
    const int32_t count = b3Body_IsValid(id) ? b3Body_GetShapeCount(id) : 0;
    if (count <= had) return;
    b3ShapeId *made = purr_alloc((size_t)count * sizeof *made);
    b3Body_GetShapes(id, made, count);
    int64_t *shapes = purr_list_out_room(out, (uint32_t)(count - had));
    for (int32_t i = 0; i < count - had; i++) shapes[i] = handle(made[i].index1, made[i].generation);
    purr_list_out_count(out, (uint32_t)(count - had));
    free(made);
}

// What's on a belt that starts or changes wakes
void b3t_wake_on(const int64_t body, purr_resident *state)
{
    (void)state;
    const b3BodyId id = body_of(active, body);
    if (!b3Body_IsValid(id)) return;
    note('w', &body, sizeof body);
    wake_moved(id);
}

static int belts_order(const void *a, const void *b)
{
    const b3Belt *x = a, *y = b;
    return x->body != y->body ? (x->body > y->body) - (x->body < y->body) : (x->shape > y->shape) - (x->shape < y->shape);
}

// For the step: those laid this tick, by their bodies and shapes whatever order they were laid in, noted where there are any
static void move_belts(const world *w, const int32_t count)
{
    if (count == 0) return;
    if (count > 1) qsort(belts, (size_t)count, sizeof *belts, belts_order);
    note('b', belts, (size_t)count * sizeof *belts);
    b3World_MoveBelts(w->id, belts, count);
}

// ...how many, and none from here on: a step that finds nothing to step drops them, as nothing awake is on one
static int32_t belts_taken(void)
{
    const int32_t count = belt_count;
    belt_count = 0;
    return count;
}
