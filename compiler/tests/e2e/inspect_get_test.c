#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/inspect.h"
#include "purr_test.h"

// inspect_get.purr, a dev build: what a run's `get` prints of every kind of value, by a class, a field and a field in a
// field, and what it says of a name that is none.

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_packet match_packet = {.verified = true}, local_packet;
static purr_writer said = {.grows = true};

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    purr_world_tick(&world);
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

static void stop(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
}

static bool get_of(const void *of, const char *name)
{
    const purr_inspect_api *api = purr_game_inspect();
    api->view(of, &local, &match_packet, &local_packet);
    said.size = 0;
    const bool ok = purr_inspect_get(api->layout, api->shapes, &match_packet, &local_packet, name, "\"frame\":7,", &said);
    purr_write_u8(&said, 0);
    return ok;
}

// Whether the answer has `text`, said when it hasn't
static bool has(const char *text)
{
    if (strstr((const char *)said.data, text)) return true;
    fprintf(stderr, "no `%s` in:\n%s\n", text, (const char *)said.data);
    return false;
}

static uint32_t lines(void)
{
    uint32_t n = 0;
    for (const char *p = (const char *)said.data; (p = strchr(p, '\n')); p++) n++;
    return n;
}

PURR_TEST(get_prints_a_class_and_a_field_of_it)
{
    start();
    PURR_CHECK(get_of(&world, "Arena.Player") && lines() == 2);
    PURR_CHECK(has("purr: get {\"frame\":7,\"type\":\"Arena.Player\",\"entity\":\""));
    PURR_CHECK(has("\"value\":{\"health\":3,\"speed\":0.1,\"exact\":0.1,\"big\":9007199254740993,\"ready\":true,"
                   "\"facing\":[0,0,1],\"turn\":[0,0,0,1],\"tint\":[1,0.5,0,1],\"phase\":\"Fight\",\"marks\":\"Seen|Lost\","
                   "\"hand\":\"Gold\",\"name\":\"Ann \\\"A\\\"\\n\\\\\",\"item\":{\"name\":\"key\",\"count\":2},"
                   "\"target\":null,\"shooter\":null,\"best\":7,\"worst\":null,\"shown\":0.5}}\n"));
    PURR_CHECK(has("\"shooter\":0,\"best\":null") && has("\"marks\":0,"));
    PURR_CHECK(get_of(&world, "Arena.Player.health") && lines() == 2 && has("\"value\":{\"health\":3}}\n") && has("{\"health\":1}}\n"));
    PURR_CHECK(get_of(&world, "Arena.Player.item.count") && has("\"value\":{\"item.count\":2}}\n"));
    PURR_CHECK(get_of(&world, "Arena.Player.facing.z") && has("{\"facing.z\":1}}\n"));
    PURR_CHECK(get_of(&world, "Arena.Player.tint.g") && has("{\"tint.g\":0.5}}\n"));
    PURR_CHECK(get_of(&world, "Arena.Player.shown") && has("{\"shown\":0.5}}\n")); // This machine's own
    PURR_CHECK(get_of(&world, "Score") && lines() == 1);
    PURR_CHECK(has("purr: get {\"frame\":7,\"type\":\"Score\",\"value\":{\"points\":0,\"gone\":\"Infinity\",\"glow\":2}}\n"));
    PURR_CHECK(get_of(&world, "Panel.width") && has("\"type\":\"Panel\",\"local\":true,\"value\":{\"width\":320}}\n"));
    PURR_CHECK(get_of(&world, "Spark") && lines() == 1 && has("\"local\":true,\"value\":{\"size\":2}}\n"));
    PURR_CHECK(get_of(&world, "Projectile") && has("purr: get {\"frame\":7,\"type\":\"Projectile\",\"count\":0}\n"));
    stop();
}

PURR_TEST(get_prints_what_containers_hold)
{
    start();
    PURR_CHECK(get_of(&world, "Bag") && lines() == 1);
    PURR_CHECK(has("\"value\":{\"scores\":[3,-4],\"items\":[{\"name\":\"rope\",\"count\":1}],"
                   "\"blocks\":[\"Stone\",\"Gold\",\"Air\",\"Gold\"],\"none\":[],\"stock\":{\"ore\":5,\"ash\":6},"
                   "\"placed\":{\"[1,-2]\":\"Gold\",\"[3,4]\":\"Stone\"},\"seen\":[8,9],\"floor\":{\"size\":[0,0],\"cells\":["));
    PURR_CHECK(has("{\"at\":[2,1],\"value\":\"Stone\"}") && has("{\"at\":[-1,-1],\"value\":\"Gold\"}"));
    PURR_CHECK(has("\"dials\":[0,6,0],\"rows\":[[0,0],[0,0],[0,1]],\"deep\":[[[0,0,0]],[[0,0,4]]],\"grade\":\"C\",\"marks\":[\"\\u0000\",\"Z\"],\"lines\":[\"one\",\"two\"],"
                   "\"rooms\":{\"4\":\"attic\"},\"pair\":[\"\",\"right\"],\"note\":\"kept\",\"built\":null}}\n"));
    stop();
}

PURR_TEST(get_says_what_to_ask_instead)
{
    start();
    PURR_CHECK(!get_of(&world, "Player.health") && has("'Player' is more than one class; use its whole name: Arena.Player Zoo.Player"));
    PURR_CHECK(!get_of(&world, "score") && has("there's no class 'score' in the simulation; did you mean 'Score'?"));
    PURR_CHECK(!get_of(&world, "Enemy.health") && has("there's no class 'Enemy.health' in the simulation. Here now: ") && has("Player (2)")
               && has("Bag (1)") && !strstr((const char *)said.data, "purr_"));
    PURR_CHECK(!get_of(&world, "") && has("`get` needs a class, or a class and a field, like `get Player` or `get Player.health`. Here now: "));
    PURR_CHECK(!get_of(&world, "Score.projectile.damage")
               && has(". Projectile is a component of its own: get Projectile, and the one of the same \"entity\" is this Score's"));
    PURR_CHECK(!get_of(&world, "Score.damage") && has("Score has no field 'damage'; its fields are points, gone, glow. Did you mean Projectile.damage?"));
    PURR_CHECK(!get_of(&world, "Score.points.x") && !get_of(&world, "Arena.Player.facing.r") && !get_of(&world, "Score."));
    PURR_CHECK(!get_of(&world, "Item") && has("nothing in the simulation can have 'Item'"));
    PURR_CHECK(!get_of(&world, "Unused.left") && has("nothing in the simulation can have 'Unused': no scene, prefab or spawn has that class"));
    // Outside a match its classes have nothing to say, and this machine's own still do
    PURR_CHECK(!get_of(NULL, "Score") && has("Score is the match's, and this machine isn't in a match now; ask again some frames later"));
    PURR_CHECK(get_of(NULL, "Panel") && lines() == 1);
    stop();
}

// What the desync check says of two worlds (purr_packet_diff): one line for the one field a tick changed, whatever it
// holds, and none for the rest, whose text and containers are other handles in the other packet
static bool differs(const int32_t change, const char *line)
{
    start();
    const purr_inspect_api *api = purr_game_inspect();
    static purr_packet was = {.verified = true}, is = {.verified = true};
    world.Score.points = change;
    api->view(&world, &local, &was, &local_packet);
    purr_world_tick(&world);
    api->view(&world, &local, &is, &local_packet);
    char text[800];
    const uint32_t count = purr_packet_diff(api->layout, api->shapes, was.bytes, was.size, "was", is.bytes, is.size, "is", 12u, text, sizeof text);
    stop();
    char *const time = strstr(text, "Time."), *const of = strstr(text, " of entity "); // The clock's two go on with each tick
    if (time) *time = 0;
    char said_line[800];
    snprintf(said_line, sizeof said_line, "%.*s%s", of ? (int)(of - text) : (int)strlen(text), text, of ? strchr(of, ':') : "");
    if (count == 3u && time && strcmp(said_line, line) == 0) return true;
    fprintf(stderr, "%u differences, `%s` instead of `%s`\n", count, said_line, line);
    return false;
}

PURR_TEST(two_worlds_are_compared_by_what_a_value_holds)
{
    PURR_CHECK(differs(-1, "Bag.lines: [\"one\",\"two\"] (was) vs [\"one\",\"ten\"] (is)\n"));
    PURR_CHECK(differs(-2, "Bag.rooms: {\"4\":\"attic\"} (was) vs {\"4\":\"vault\"} (is)\n"));
    PURR_CHECK(differs(-3, "Bag.seen: [8,9] (was) vs [8,9,10] (is)\n"));
    PURR_CHECK(differs(-4, "Bag.floor: {\"size\":[0,0],\"cells\":[{\"at\":[2,1],\"value\":\"Stone\"},{\"at\":[-1,-1],\"value\":\"Gold\"}]} (was) vs "
                           "{\"size\":[0,0],\"cells\":[{\"at\":[2,1],\"value\":\"Gold\"},{\"at\":[-1,-1],\"value\":\"Gold\"}]} (is)\n"));
    PURR_CHECK(differs(-5, "Bag.grade: \"C\" (was) vs \"B\" (is)\n"));
    PURR_CHECK(differs(-6, "Bag.pair: [\"\",\"right\"] (was) vs [\"\",\"wrong\"] (is)\n"));
    PURR_CHECK(differs(-7, "Bag.stock: {\"ore\":5,\"ash\":6} (was) vs {\"ore\":6,\"ash\":6} (is)\n"));
    PURR_CHECK(differs(-8, "Bag.built: null (was) vs \"Hut\" (is)\n"));
    PURR_CHECK(differs(-9, "Bag.blocks: [\"Stone\",\"Gold\",\"Air\",\"Gold\"] (was) vs [\"Stone\",\"Air\",\"Air\",\"Gold\"] (is)\n"));
    PURR_CHECK(differs(-10, "Bag.note: \"kept\" (was) vs null (is)\n"));
    PURR_CHECK(differs(-11, "Bag.lines: [\"one\",\"two\"] (was) vs [\"one\",\"two\",\"more\"] (is)\n"));
}
