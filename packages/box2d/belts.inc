// The bodies whose surface goes while they stay where they are (Belt, box2d.purr), for the step after: Box2D's own
// (b2World_MoveBelts). Included by bridge.c, in a game that has none too: nothing calls it there.

static b2Belt *belts;
static int32_t belt_count, belt_room;

// How fast the surface of an entity's body goes in the step after, or of one of its shapes (0: of each that isn't laid on its
// own). One that isn't a number is no belt, and an error says so once.
void b2t_lay_belt(const purr_entity entity, const int64_t body, const int64_t shape, const purr_float2 velocity, const float spin, int64_t *stamp)
{
    (void)stamp;
    if (!active || body == 0) return;
    const b2BodyId id = body_of(active, body);
    if (!b2Body_IsValid(id)) return;
    const bool goes = number_good(velocity.x) && number_good(velocity.y);
    if (!goes || !number_good(spin)) {
        const purr_float2 place = (purr_float2){b2Body_GetPosition(id).x, b2Body_GetPosition(id).y};
        if (!goes) number_refused(&entity, place, number_wrong(velocity), "belt's velocity", "so it carries nothing");
        else number_refused(&entity, place, spin, "belt's spin", "so it carries nothing");
        return;
    }
    if (b2Body_GetType(id) == b2_dynamicBody) return; // It goes itself
    belts = grown(belts, belt_count, &belt_room, sizeof *belts);
    belts[belt_count++] = (b2Belt){.body = id.index1 - 1, .shape = shape ? shape_of(active, shape).index1 - 1 : -1, .velocity = {velocity.x, velocity.y}, .spin = spin};
}

static int belts_order(const void *a, const void *b)
{
    const b2Belt *x = a, *y = b;
    return x->body != y->body ? (x->body > y->body) - (x->body < y->body) : (x->shape > y->shape) - (x->shape < y->shape);
}

// For the step: those laid this tick, by their bodies and shapes whatever order they were laid in, noted where there are any
static void move_belts(const world *w, const int32_t count)
{
    if (count == 0) return;
    if (count > 1) qsort(belts, (size_t)count, sizeof *belts, belts_order);
    note('b', belts, (size_t)count * sizeof *belts);
    b2World_MoveBelts(w->id, belts, count);
}

// ...how many, and none from here on: a step that finds nothing to step drops them, as nothing awake is on one
static int32_t belts_taken(void)
{
    const int32_t count = belt_count;
    belt_count = 0;
    return count;
}
