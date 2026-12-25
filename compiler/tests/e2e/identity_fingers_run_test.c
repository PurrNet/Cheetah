// The screen's fingers in simulated C#, for a game written in C# (compiler/csharp/tests/identity-fingers, whose
// lowered Purr this is). `Input.touchCount`, `Input.GetTouch(i)`, `Input.touches` and a touch's `phase`, `fingerId`
// and `deltaPosition` read the simulation's touch screen of the player who owns the object: `GetTouch(n)` is the nth
// finger on the screen this tick, the first to touch first, and its `fingerId` its slot. The Input System's
// `Touchscreen.current` is the devices' own. A finger's place asked of `Camera.main` is a field of the player's input,
// which Unity's sampler works out (identity-fingers.screen.expected); here the test sets it as the sampler would.
// Every number below is worked out by hand from the C#.
//
// Each player who joins gets a Painter (Painter.cs, the Input Manager's touches) and a Swiper (Swiper.cs, the Input
// System's touch screen). The platform's own functions make the fingers (purr_touch_event), as a host's do.

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity PAINTER[2], SWIPER[2];

static const purr_devices NONE;

// A machine whose camera said nothing: the input's Sample reads what the camera said from the local singleton
static purr_input sampled(const purr_devices *devices)
{
    static purr_local quiet;
    purr_local_init(&quiet);
    const purr_input in = purr_input_sample(devices, &quiet);
    purr_local_free(&quiet);
    return in;
}

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Owner(&world, e)) continue;
        const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
        if (owner >= 2u) continue;
        if (purr_has_Painter(&world, e)) PAINTER[owner] = e;
        if (purr_has_Swiper(&world, e)) SWIPER[owner] = e;
    }
}

static void start(void)
{
    memset(PAINTER, 0, sizeof PAINTER);
    memset(SWIPER, 0, sizeof SWIPER);
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// A tick in which the first player's touch screen is `first` and the second player has none, then the poll after it
// begins, as a host's frame does: what was sampled is consumed (lifted fingers leave their slots) and the next poll starts
static void tick(purr_devices *first)
{
    purr_world_set_input(&world, purr_player_from_index(0), sampled(first));
    purr_world_set_input(&world, purr_player_from_index(1), sampled(&NONE));
    purr_world_set_server_input(&world, sampled(&NONE));
    purr_world_tick(&world);
    purr_devices_consume(first);
    purr_touches_poll(&first->touchscreen);
}

static void finger(purr_devices *d, const purr_touch_phase phase, const uint32_t source, const float x, const float y)
{
    purr_touch_event(&d->touchscreen, phase, source, purr_f2(x, y));
}

// The Input Manager's touches: counted, in the order they touched, each with its slot, its phase and what it moved.
// A finger lifts as a key does: the sample of the poll it lifts in still has it held (no tap is lost), and the tick
// after sees it go up, when its slot has emptied: a finger seen lifting comes after those still on the screen
PURR_TEST(identity_fingers_run_the_input_managers_touches_are_the_fingers_in_the_order_they_touched)
{
    start();
    PURR_REQUIRE(purr_has_Painter(&world, PAINTER[0]) && purr_has_Painter(&world, PAINTER[1]));
    purr_devices d = {0};
    d.touchscreen.connected = true;
    purr_touches_poll(&d.touchscreen);
    // Two fingers touch: slots 0 and 1
    finger(&d, PURR_TOUCH_BEGAN, 7, 100.0f, 200.0f);
    finger(&d, PURR_TOUCH_BEGAN, 3, 300.0f, 50.0f);
    tick(&d);
    Painter p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.supported == 1 && p.first == 0 && p.second == 1);
    PURR_CHECK(p.began == 1 && p.ended == 0 && p.moved == 0 && p.held == 0);
    PURR_CHECK(p.tapped == 2 && p.strokes == 2 && p.slots == 2 && p.switched == 1);
    // The second player has no touch screen: nothing is there, and `Input.touches[0].phase` is Stationary
    const Painter none = purr_get_Painter(&world, PAINTER[1]);
    PURR_CHECK(none.fingers == 0 && none.supported == 0 && none.began == 0 && none.tapped == 0 && none.switched == 0);
    // The first moves ten pixels to the right: Moved, by (10, 0); the second stays
    finger(&d, PURR_TOUCH_MOVED, 7, 110.0f, 200.0f);
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.first == 0 && p.moved == 1 && p.dragged.x == 10.0f && p.dragged.y == 0.0f);
    PURR_CHECK(p.began == 1 && p.held == 0 && p.tapped == 2 && p.strokes == 3 && p.switched == 1);
    // It lifts where it is: held for this sample, where it was
    finger(&d, PURR_TOUCH_ENDED, 7, 110.0f, 200.0f);
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.first == 0 && p.ended == 0 && p.held == 1 && p.strokes == 3 && p.switched == 1);
    // ...and seen going up in the next, after the finger still on the screen: GetTouch(0) is the one in slot 1, held
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.first == 1 && p.second == 0 && p.ended == 0 && p.held == 2 && p.strokes == 4 && p.switched == 1);
    // ...and gone in the next
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 1 && p.first == 1 && p.held == 3 && p.strokes == 4);
    // A third touches and takes the free slot, 0: the finger in slot 1 touched first, so it is still GetTouch(0)
    finger(&d, PURR_TOUCH_BEGAN, 9, 20.0f, 20.0f);
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.first == 1 && p.second == 0 && p.held == 4 && p.tapped == 3 && p.strokes == 5);
    // Both lift: two fingers seen going up, by slot: GetTouch(0) is the one in slot 0, Ended
    finger(&d, PURR_TOUCH_ENDED, 9, 20.0f, 20.0f);
    finger(&d, PURR_TOUCH_ENDED, 3, 300.0f, 50.0f);
    tick(&d);
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 2 && p.first == 0 && p.second == 1 && p.held == 5 && p.ended == 1 && p.strokes == 7 && p.switched == 101);
    tick(&d);
    p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.fingers == 0 && p.ended == 1 && p.strokes == 7);
    purr_world_free(&world);
}

// The Input System's touch screen: the devices' own, its primary touch the finger that touched while no other was
PURR_TEST(identity_fingers_run_the_input_systems_touch_screen_is_the_devices)
{
    start();
    PURR_REQUIRE(purr_has_Swiper(&world, SWIPER[0]) && purr_has_Swiper(&world, SWIPER[1]));
    purr_devices d = {0};
    d.touchscreen.connected = true;
    purr_touches_poll(&d.touchscreen);
    finger(&d, PURR_TOUCH_BEGAN, 7, 100.0f, 200.0f);
    finger(&d, PURR_TOUCH_BEGAN, 3, 300.0f, 50.0f);
    tick(&d);
    Swiper s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.connected == 1 && s.pressed == 1 && s.down == 1 && s.up == 0 && s.id == 1);
    PURR_CHECK(s.moving == 0 && s.inProgress == 1 && s.slots == 10 && s.active == 2 && s.second == 1);
    // No touch screen: `if (screen == null) return;`
    PURR_CHECK(purr_get_Swiper(&world, SWIPER[1]).connected == 0);
    finger(&d, PURR_TOUCH_MOVED, 7, 110.0f, 200.0f);
    tick(&d);
    s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.pressed == 2 && s.down == 1 && s.moving == 1 && s.inProgress == 2 && s.active == 4 && s.second == 2);
    PURR_CHECK(s.swipe.x == 10.0f && s.swipe.y == 0.0f && s.pushed.x == 10.0f && s.pushed.y == 0.0f);
    // The primary touch lifts: held for this sample, up in the next, emptied
    finger(&d, PURR_TOUCH_ENDED, 7, 110.0f, 200.0f);
    tick(&d);
    s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.pressed == 3 && s.up == 0 && s.inProgress == 3 && s.active == 6 && s.second == 3);
    tick(&d);
    s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.pressed == 3 && s.up == 1 && s.id == 0 && s.inProgress == 3 && s.moving == 1 && s.active == 7 && s.second == 4);
    // The other finger never was the primary touch: the next to touch is
    finger(&d, PURR_TOUCH_BEGAN, 9, 20.0f, 20.0f);
    tick(&d);
    s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.pressed == 4 && s.down == 2 && s.id == 3 && s.inProgress == 4 && s.active == 9 && s.second == 5);
    purr_world_free(&world);
}

// A finger's place asked of the camera: the fields of the owner's input, set as Unity's sampler sets them
PURR_TEST(identity_fingers_run_a_fingers_place_through_the_camera_is_the_owners_input)
{
    start();
    static purr_local local;
    purr_local_init(&local);
    local.UnityScreen.screen0 = purr_f3(1.0f, 2.0f, 10.0f);                                  // `aimed`
    local.UnityScreen.screen1 = purr_f3(0.0f, 1.0f, -10.0f);                                 // `ray`: where it starts
    local.UnityScreen.screen2 = purr_f2(0.0f, 0.0f);                                         // ...and its pitch and yaw
    local.UnityScreen.screen3 = purr_f3(-4.0f, 0.5f, 10.0f);                                 // `pointed`
    purr_devices d = {0};
    d.touchscreen.connected = true;
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&d, &local));
    purr_world_set_input(&world, purr_player_from_index(1), sampled(&NONE));
    purr_world_set_server_input(&world, sampled(&NONE));
    purr_world_tick(&world);
    const Painter p = purr_get_Painter(&world, PAINTER[0]);
    PURR_CHECK(p.aimed.x == 1.0f && p.aimed.y == 2.0f && p.aimed.z == 10.0f);
    PURR_CHECK(p.ray.origin.y == 1.0f && p.ray.origin.z == -10.0f && p.ray.direction.z == 1.0f);
    const Swiper s = purr_get_Swiper(&world, SWIPER[0]);
    PURR_CHECK(s.pointed.x == -4.0f && s.pointed.y == 0.5f && s.pointed.z == 10.0f);
    // The second player's machine said nothing
    PURR_CHECK(purr_get_Painter(&world, PAINTER[1]).aimed.z == 0.0f);
    purr_local_free(&local);
    purr_world_free(&world);
}

// A static [View, Native] method, the simulation's local code, reads where a finger is on this machine's screen, this
// frame's. A class's own [View] is plain C# on its object, which reads Unity's own `Input`
// (identity_input_run_test.c, its view's case)
PURR_TEST(identity_fingers_run_a_view_reads_where_a_finger_is)
{
    start();
    purr_local local = {0};
    purr_local_init(&local);
    purr_views views = {0};
    purr_devices frame = {0};
    frame.touchscreen.connected = true;
    purr_touches_poll(&frame.touchscreen);
    finger(&frame, PURR_TOUCH_BEGAN, 4, 40.0f, 560.0f);
    purr_views_begin(&views, &frame);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    for (int i = 0; i < 2; i++) {
        const Painter_local painted = purr_get_Painter_local(&local, PAINTER[i]);
        const Swiper_local swiped = purr_get_Swiper_local(&local, SWIPER[i]);
        PURR_CHECK(painted.shown.x == 40.0f && painted.shown.y == 560.0f);
        PURR_CHECK(swiped.shown.x == 40.0f && swiped.shown.y == 560.0f);
    }
    purr_local_free(&local);
    purr_world_free(&world);
}

// The game's input is what its code reads and nothing else: of the touch screen, whether there is one, each slot's
// press, id and movement (a finger read by a number worked out sends every slot) and the primary touch's, and none of
// the places, which the views alone read; and the four fields of what the camera says
PURR_TEST(identity_fingers_run_the_input_sends_what_the_code_reads)
{
    static purr_local local;
    purr_local_init(&local);
    local.UnityScreen.screen0 = purr_f3(1.0f, 2.0f, 10.0f);
    purr_devices d = {0};
    d.touchscreen.connected = true;
    purr_touches_poll(&d.touchscreen);
    finger(&d, PURR_TOUCH_BEGAN, 7, 100.0f, 200.0f);
    const purr_input in = purr_input_sample(&d, &local);
    PURR_CHECK(in.purr_dev.touchscreen.connected && in.purr_dev.touchscreen.touches.at[0].press.pressed && in.purr_dev.touchscreen.touches.at[0].id == 1);
    PURR_CHECK(in.purr_dev.touchscreen.primaryTouch.press.pressed && in.purr_dev.touchscreen.primaryTouch.id == 1);
    PURR_CHECK(in.purr_dev.touchscreen.touches.at[0].position.x == 0.0f && in.purr_dev.touchscreen.primaryTouch.position.x == 0.0f);
    PURR_CHECK(in.screen0.z == 10.0f);
    PURR_CHECK(purr_game_api.max_input_bytes == 200u);
    uint8_t bytes[512];
    purr_input out;
    const uint32_t whole = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_CHECK(whole == 145u); // 33 numbers of 32 bits, 11 ids of a byte, 12 bits
    PURR_REQUIRE(purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
    const uint32_t still = purr_game_api.write_input_delta(&in, &in, bytes, sizeof bytes);
    PURR_CHECK(still == 7u); // a bit for each of the 44 numbers and the 12 bits
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, still, &in, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
    purr_local_free(&local);
}
