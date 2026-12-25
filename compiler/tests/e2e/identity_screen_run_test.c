// What the simulation's code asks of the player's camera and screen, for a game written in C#
// (compiler/csharp/tests/identity-screen, whose lowered Purr this is). Each expression of `Camera.main`, the pointer
// and the screen's size alone is a field of the player's input: Unity works it out on the player's machine every frame
// and keeps it in the local singleton `UnityScreen` (what the generator writes, identity-screen.screen.expected), the
// input's `Sample` copies it, and the simulation reads it from the owner's input. Here the test is Unity: it sets the
// singleton as the sampler would, and checks what each object did with what its owner's machine said.
//
// The scene makes a Beacon nobody owns, and each player who joins gets a Turret. The fields, in the order the
// lowering found them:
//   screen0  Input.mousePosition.x / Screen.width                     (Beacon's and Turret's `across`)
//   screen1  ray.direction, of Camera.main.ScreenPointToRay(...)        (`facing`, and the Turret's rotation), sent as
//                                                                       a pitch and a yaw in degrees
//   screen2  Camera.main.ScreenToWorldPoint(new Vector3(x, y, 10f))     (`target`)
//   screen3  ...that place's y > 0f                                     (a bit: `above` counts the ticks it was)
//   screen4  view.ScreenToViewportPoint(mouse.position.ReadValue())     (`seen`)
//   screen5  Camera.main.ScreenPointToRay(Pointer.current...).origin.y  (`high`, in the method Update calls)

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity TURRET[2]; // Each player's own
static purr_entity BEACON;    // Nobody's

static const purr_devices NONE;

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Beacon(&world, e)) BEACON = e;
        if (purr_has_Turret(&world, e) && purr_has_Owner(&world, e)) {
            const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
            if (owner < 2u) TURRET[owner] = e;
        }
    }
}

static void start(void)
{
    memset(TURRET, 0, sizeof TURRET);
    BEACON = (purr_entity){0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// What one machine's camera and screen say this frame, as the sampler keeps them
typedef struct Said {
    float across;
    purr_float2 facing; // The direction's pitch and yaw
    purr_float3 target;
    bool above;
    purr_float3 seen;
    float high;
} Said;

static purr_input sample(const Said *said)
{
    static purr_local local;
    purr_local_init(&local);
    local.UnityScreen.screen0 = said->across;
    local.UnityScreen.screen1 = said->facing;
    local.UnityScreen.screen2 = said->target;
    local.UnityScreen.screen3 = said->above;
    local.UnityScreen.screen4 = said->seen;
    local.UnityScreen.screen5 = said->high;
    const purr_input in = purr_input_sample(&NONE, &local);
    purr_local_free(&local);
    return in;
}

static void tick(const Said *first, const Said *second, const Said *host)
{
    purr_world_set_input(&world, purr_player_from_index(0), sample(first));
    purr_world_set_input(&world, purr_player_from_index(1), sample(second));
    purr_world_set_server_input(&world, sample(host));
    purr_world_tick(&world);
}

static bool same3(const purr_float3 a, const purr_float3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static bool same2(const purr_float2 a, const purr_float2 b)
{
    return a.x == b.x && a.y == b.y;
}

static bool near(const float value, const float wanted)
{
    return value > wanted - 0.0001f && value < wanted + 0.0001f;
}

static bool near3(const purr_float3 value, const float x, const float y, const float z)
{
    return near(value.x, x) && near(value.y, y) && near(value.z, z);
}

// Each turret does what its own player's machine said, and the beacon, which nobody owns, what the host's did
PURR_TEST(identity_screen_run_each_object_reads_its_owners_camera_and_the_hosts_for_what_nobody_owns)
{
    start();
    PURR_REQUIRE(purr_has_Turret(&world, TURRET[0]) && purr_has_Turret(&world, TURRET[1]));
    PURR_REQUIRE(purr_has_Beacon(&world, BEACON));
    const Said first = {0.25f, {0.0f, 90.0f}, {3.0f, 4.0f, 10.0f}, true, {0.25f, 0.5f, 1.0f}, 2.0f};
    const Said second = {0.75f, {0.0f, 0.0f}, {-3.0f, -4.0f, 10.0f}, false, {0.75f, 0.125f, 1.0f}, -1.0f};
    const Said host = {0.5f, {270.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, false, {0.0f, 0.0f, 0.0f}, 0.0f};
    tick(&first, &second, &host);
    const Turret a = purr_get_Turret(&world, TURRET[0]);
    const Turret b = purr_get_Turret(&world, TURRET[1]);
    PURR_CHECK(near3(a.facing, 1.0f, 0.0f, 0.0f) && same3(a.target, first.target) && same3(a.seen, first.seen));
    PURR_CHECK(a.across == 0.25f && a.high == 2.0f && a.above == 1);
    PURR_CHECK(near3(b.facing, 0.0f, 0.0f, 1.0f) && same3(b.target, second.target) && same3(b.seen, second.seen));
    PURR_CHECK(b.across == 0.75f && b.high == -1.0f && b.above == 0);
    PURR_CHECK(purr_get_Beacon(&world, BEACON).across == 0.5f);
    // `transform.rotation = Quaternion.LookRotation(ray.direction)`: the first turret turned a quarter about y, to
    // face x; the second faces z, as it started
    const Transform ta = purr_get_Transform(&world, TURRET[0]);
    const Transform tb = purr_get_Transform(&world, TURRET[1]);
    PURR_CHECK(near(ta.localRotation.value.y, 0.70710678f) && near(ta.localRotation.value.w, 0.70710678f));
    PURR_CHECK(near(tb.localRotation.value.y, 0.0f) && near(tb.localRotation.value.w, 1.0f));
    // The test of the place is a bit, counted each tick it is true
    tick(&first, &second, &host);
    PURR_CHECK(purr_get_Turret(&world, TURRET[0]).above == 2 && purr_get_Turret(&world, TURRET[1]).above == 0);
    purr_world_free(&world);
}

// The input carries what the code asks and nothing else: no device, as the code reads none. Ten numbers and a
// bit (of the ray, its direction alone, as two angles; a place; a viewport's place; two numbers; a test), 41 bytes whole and 43 at
// most as a tick's change; a tick in which nothing moved sends a bit for each number and the test's, two bytes
PURR_TEST(identity_screen_run_the_input_sends_what_the_code_asks)
{
    const Said said = {0.25f, {0.0f, 90.0f}, {3.0f, 4.0f, 10.0f}, true, {0.25f, 0.5f, 1.0f}, 2.0f};
    const purr_input in = sample(&said);
    PURR_CHECK(in.screen0 == 0.25f && same2(in.screen1, said.facing) && in.screen3 && in.screen5 == 2.0f);
    uint8_t bytes[128];
    purr_input out;
    const uint32_t whole = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_CHECK(whole == 41u && purr_game_api.max_input_bytes == 43u);
    PURR_REQUIRE(purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
    const uint32_t still = purr_game_api.write_input_delta(&in, &in, bytes, sizeof bytes);
    PURR_CHECK(still == 2u);
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, still, &in, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
}
