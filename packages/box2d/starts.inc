// How fast each body was as the step found it, for what asks how fast two came together (box2d.purr,
// Physics.TouchVelocity). A body's component has what the step before left, and then what this one made of it, and in
// neither what the tick's code wrote, pushed, spawned and sent in between. Included by bridge.c ahead of the step, which
// puts down the speeds of the bodies Enter came to and of those a target sends; any other body's is what the step before
// left.
//
// Only in a game that asks (KeepStarts, which each tick says): any other pays a test a body code wrote. It's of the
// running tick alone, as what Leave reads of the step is (lefts), and every run of a tick puts down the same.

typedef struct started {
    int64_t body;
    uint32_t tick; // Which it's of: `opened`
    purr_float3 velocity; // ...and its spin, last
} started;

static started *starts; // By the body's index
static uint32_t starts_room;
static int64_t *starting; // The bodies whose speeds the step is to put down
static int32_t starting_count, starting_room;
static uint32_t opened; // Ticks begun, by any world: the running one's number
static bool starts_kept;

// As a tick opens the world
static void starts_open(void)
{
    opened++;
    starts_kept = false;
    starting_count = 0;
}

void b2t_keep_starts(void)
{
    starts_kept = true;
}

// A body whose speed the step may find other than the step before left it
static void start_of(const int64_t body)
{
    if (!starts_kept) return;
    starting = grown(starting, starting_count, &starting_room, sizeof *starting);
    starting[starting_count++] = body;
}

// For the step, once all that's done to a body before it is done
static void keep_starts(const world *w)
{
    for (int32_t i = 0; i < starting_count; i++) {
        const int64_t on = starting[i];
        const b2BodyId id = body_of(w, on);
        if (!b2Body_IsValid(id)) continue;
        const uint32_t index = (uint32_t)on;
        if (index >= starts_room) {
            uint32_t room = starts_room ? starts_room : 256u;
            while (room <= index) room *= 2u;
            starts = purr_realloc(starts, (size_t)starts_room * sizeof *starts, (size_t)room * sizeof *starts);
            memset(&starts[starts_room], 0, (size_t)(room - starts_room) * sizeof *starts);
            starts_room = room;
        }
        const b2Vec2 velocity = b2Body_GetLinearVelocity(id);
        starts[index] = (started){on, opened, {velocity.x, velocity.y, b2Body_GetAngularVelocity(id)}};
    }
    starting_count = 0;
}

// How fast a body was as the running tick's step found it, and how fast it spun, where the step before left them at `was`
purr_float3 b2t_started(const int64_t on, const purr_float3 was)
{
    const uint32_t index = (uint32_t)on;
    return on != 0 && index < starts_room && starts[index].body == on && starts[index].tick == opened ? starts[index].velocity : was;
}

// Where two bodies meet, as box2d.purr has it: the shapes of one contact between them, and its first point from each
// one's center, as the step found it
typedef struct meeting {
    int64_t shape;
    int64_t other_shape;
    purr_float2 arm;
    purr_float2 other_arm;
} meeting;

// Each contact between two bodies in the world asked (b2t_seek) as the last step left it, in the order b2t_contacts has
// them. The body with room for fewer contacts is gone through: a floor's are everything's that's on it.
void b2t_meetings(purr_list_out *out, const int64_t body, const int64_t other)
{
    purr_list_out_count(out, 0);
    if (!asked || body == 0 || other == 0 || hidden(body, 0) || hidden(other, 0)) return;
    const b2BodyId id = body_of(asked, body), with = body_of(asked, other);
    if (!b2Body_IsValid(id) || !b2Body_IsValid(with)) return;
    const int own_most = b2Body_GetContactCapacity(id), their_most = b2Body_GetContactCapacity(with);
    const int most = own_most < their_most ? own_most : their_most;
    if (most == 0) return;
    b2ContactData few[16];
    b2ContactData *data = most <= 16 ? few : purr_alloc((size_t)most * sizeof *data);
    const int count = b2Body_GetContactData(own_most < their_most ? id : with, data, most);
    int kept = 0;
    for (int i = 0; i < count; i++) {
        const b2BodyId a = b2Shape_GetBody(data[i].shapeIdA), b = b2Shape_GetBody(data[i].shapeIdB);
        if (data[i].manifold.pointCount == 0) continue;
        if (!(B2_ID_EQUALS(a, id) && B2_ID_EQUALS(b, with)) && !(B2_ID_EQUALS(a, with) && B2_ID_EQUALS(b, id))) continue;
        data[kept++] = data[i];
    }
    meeting *room = kept > 0 ? purr_list_out_room(out, (uint32_t)kept) : NULL;
    if (kept > 0 && !room) purr_out_of_memory();
    for (int i = 0; i < kept; i++) {
        const bool mine = B2_ID_EQUALS(b2Shape_GetBody(data[i].shapeIdA), id);
        const b2ManifoldPoint *point = &data[i].manifold.points[0];
        const b2Vec2 arm = mine ? point->anchorA : point->anchorB, other_arm = mine ? point->anchorB : point->anchorA;
        const meeting m = {shape_handle(mine ? data[i].shapeIdA : data[i].shapeIdB), shape_handle(mine ? data[i].shapeIdB : data[i].shapeIdA),
                           {arm.x, arm.y}, {other_arm.x, other_arm.y}};
        // By the other's shape, then the body's own: few enough to be put in their places one by one
        int at = i;
        for (; at > 0 && by_shapes((const int64_t[]){m.other_shape, m.shape}, (const int64_t[]){room[at - 1].other_shape, room[at - 1].shape}) < 0; at--) {
            room[at] = room[at - 1];
        }
        room[at] = m;
    }
    purr_list_out_count(out, (uint32_t)kept);
    if (data != few) free(data);
}
