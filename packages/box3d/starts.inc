// How fast each body was as the step found it, for what asks how fast two came together (box3d.purr,
// Physics.TouchVelocity). A body's component has what the step before left, and then what this one made of it, and in
// neither what the tick's code wrote and spawned in between. Included by bridge.c ahead of the step, which puts
// down the speeds of the bodies Enter came to; any other body's is what the step before left.
//
// Only in a game that asks (KeepStarts, which each tick says): any other pays a test a step. It's of the running tick
// alone, as what Leave reads of the step is (lefts), and every run of a tick puts down the same.

typedef struct started {
    int64_t body;
    uint32_t tick; // Which it's of: `opened`
    purr_float3 velocity;
} started;

static started *starts; // By the body's index
static uint32_t starts_room;
static uint32_t opened; // Ticks begun, by any world: the running one's number
static bool starts_kept;

// For Begin, as a tick opens the world
static void starts_open(void)
{
    opened++;
    starts_kept = false;
}

void b3t_keep_starts(void)
{
    starts_kept = true;
}

// How fast a body is now, unless it's down for this tick already
static void put_start(const int64_t on, const b3BodyId id)
{
    const uint32_t index = (uint32_t)on;
    if (index >= starts_room) {
        uint32_t room = starts_room ? starts_room : 256u;
        while (room <= index) room *= 2u;
        starts = purr_realloc(starts, (size_t)starts_room * sizeof *starts, (size_t)room * sizeof *starts);
        memset(&starts[starts_room], 0, (size_t)(room - starts_room) * sizeof *starts);
        starts_room = room;
    }
    if (starts[index].body == on && starts[index].tick == opened) return;
    starts[index] = (started){on, opened, float3(b3Body_GetLinearVelocity(id))};
}

// Ahead of what gives a body a speed it isn't touched at in this step, as PhysX has it: an impulse, which PhysX gives
// once it has found the touches, and the speed that takes a kinematic body to its place (b3t_move_to), which is what the
// next step finds it at (SpeedAtTouch)
static void start_ahead(const int64_t on, const b3BodyId id)
{
    if (starts_kept) put_start(on, id);
}

// For the step, once all that's done to a body before it is done
static void keep_starts(const world *w)
{
    if (!starts_kept) return;
    for (int32_t i = 0; i < synced_count; i++) {
        const b3BodyId id = body_of(w, synced[i]);
        if (b3Body_IsValid(id) && b3Body_IsEnabled(id)) put_start(synced[i], id); // Box3D has no speed of one that's out
    }
}

// How fast a body was as the running tick's step found it, where the step before left it at `was`
purr_float3 b3t_started(const int64_t on, const purr_float3 was)
{
    const uint32_t index = (uint32_t)on;
    return on != 0 && index < starts_room && starts[index].body == on && starts[index].tick == opened ? starts[index].velocity : was;
}

