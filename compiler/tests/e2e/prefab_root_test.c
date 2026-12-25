#include <stdlib.h>
#include "game.h"
#include "purr_test.h"

static bool same(const purr_entity a, const purr_entity b) { return purr_entity_equal(a, b); }

// One Turret's entities name `root` wherever its own text says `this.root`: the root itself, its child, its
// child's child, a T? field, and a list's element.
static void check_turret(const purr_world *w, const purr_entity root)
{
    const Parts parts = purr_get_Parts(w, root);
    PURR_CHECK(purr_entity_alive(&w->entities, parts.gun) && purr_entity_alive(&w->entities, parts.muzzle));
    PURR_CHECK(!same(parts.gun, root) && !same(parts.muzzle, root) && !same(parts.gun, parts.muzzle));
    const Home of_root = purr_get_Home(w, root), of_gun = purr_get_Home(w, parts.gun), of_muzzle = purr_get_Home(w, parts.muzzle);
    PURR_CHECK(same(of_root.home, root) && same(of_root.self, root));
    PURR_CHECK(same(of_gun.home, root) && same(of_gun.self, parts.gun));
    PURR_CHECK(same(of_muzzle.home, root) && same(of_muzzle.self, parts.muzzle));
    const Kept kept = purr_get_Kept(w, parts.gun);
    PURR_CHECK(same(kept.home, root));
    PURR_REQUIRE(purr_list_count(kept.all) == 3);
    const purr_entity *first = purr_list_at(kept.all, 0, sizeof *first), *second = purr_list_at(kept.all, 1, sizeof *second);
    const purr_entity *third = purr_list_at(kept.all, 2, sizeof *third);
    PURR_CHECK(same(*first, root) && same(*second, parts.gun) && same(*third, parts.muzzle));
}

PURR_TEST(prefab_root_named_from_any_entity_of_its_text)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    check_turret(&w, w.Probe.turret);
    const Kept kept = purr_get_Kept(&w, purr_get_Parts(&w, w.Probe.turret).gun);
    PURR_CHECK(kept.maybe.ok && same(kept.maybe.value, w.Probe.turret));
    purr_world_free(&w);
}

// A nested prefab's `this.root` is the entity that stands for its root; the nesting prefab's is its own root
PURR_TEST(prefab_root_is_the_root_of_the_text_that_wrote_it)
{
    purr_world w = {0}, snapshot = {0}, decoded = {0};
    purr_world_init(&w, 0.1f);
    w.Probe.spawnCamp = true;
    purr_world_tick(&w);
    const purr_entity camp = w.Probe.camp;
    const Sides sides = purr_get_Sides(&w, camp);
    PURR_CHECK(!same(sides.left, sides.right) && !same(sides.left, camp) && !same(sides.right, camp));
    check_turret(&w, sides.left);
    check_turret(&w, sides.right);
    check_turret(&w, w.Probe.turret); // The first one is as it was
    // Left's Gun has the value Camp's text wrote over Turret's, and Right's has Turret's
    const Kept left = purr_get_Kept(&w, purr_get_Parts(&w, sides.left).gun);
    const Kept right = purr_get_Kept(&w, purr_get_Parts(&w, sides.right).gun);
    PURR_CHECK(left.maybe.ok && same(left.maybe.value, camp));
    PURR_CHECK(right.maybe.ok && same(right.maybe.value, sides.right));
    const Home post = purr_get_Home(&w, sides.post);
    PURR_CHECK(same(post.home, camp) && same(post.self, sides.post));
    PURR_CHECK(purr_get_Label(&w, sides.left).value == 11 && purr_get_Label(&w, sides.right).value == 1);
    // The references are the world's bytes like any: a copy and a packed world have them
    const uint64_t hash = purr_world_hash(&w);
    purr_world_copy(&snapshot, &w);
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);
    PURR_CHECK(purr_world_hash(&snapshot) == hash && purr_world_hash(&decoded) == hash);
    check_turret(&decoded, purr_get_Sides(&decoded, decoded.Probe.camp).left);
    purr_world_free(&decoded);
    purr_world_free(&snapshot);
    purr_world_free(&w);
}

PURR_TEST(prefab_root_in_the_local_world)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const purr_entity root = local.LocalProbe.turret;
    PURR_REQUIRE(purr_entity_alive(&local.entities, root));
    const purr_entity gun = purr_get_purr_local_component_LocalParts(&local, root).gun;
    PURR_CHECK(purr_entity_alive(&local.entities, gun) && !same(gun, root));
    const purr_local_component_LocalHome of_root = purr_get_purr_local_component_LocalHome(&local, root);
    const purr_local_component_LocalHome of_gun = purr_get_purr_local_component_LocalHome(&local, gun);
    PURR_CHECK(same(of_root.home, root) && same(of_root.self, root));
    PURR_CHECK(same(of_gun.home, root) && same(of_gun.self, gun));
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_local_free(&local);
    purr_world_free(&w);
}
