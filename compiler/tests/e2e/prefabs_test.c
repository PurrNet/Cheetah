#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

PURR_TEST(prefab_complete_tree_and_root_overrides)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    PURR_CHECK(w.Probe.ready);
    PURR_CHECK(purr_get_Data(&w, w.Probe.root).value == 11);
    PURR_CHECK(purr_get_Data(&w, w.Probe.loaded).value == 12);
    PURR_CHECK(w.Probe.order == 112530122530LL);
    PURR_CHECK(w.Probe.overrideCalls == 2);
    PURR_CHECK(purr_get_LevelSettings(&w, w.Probe.root).difficulty == 2);
    PURR_CHECK(purr_get_LevelSettings(&w, w.Probe.loaded).difficulty == 3);
    const Links loaded = purr_get_Links(&w, w.Probe.loaded);
    const purr_player_id player = purr_player_from_index(0);
    PURR_CHECK(purr_world_visible(&w, w.Probe.root, player));
    PURR_CHECK(!purr_world_visible(&w, w.Probe.loaded, player));
    PURR_CHECK(!purr_world_visible(&w, loaded.child, player));
    PURR_CHECK(!purr_world_visible(&w, loaded.tip, player));
    purr_world_free(&w);
}

PURR_TEST(prefab_destroy_subtree_and_unload_scene)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const Links ordinary = purr_get_Links(&w, w.Probe.root);
    const Links loaded = purr_get_Links(&w, w.Probe.loaded);
    w.Probe.destroy = true;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Probe.root));
    PURR_CHECK(!purr_entity_alive(&w.entities, ordinary.child));
    PURR_CHECK(!purr_entity_alive(&w.entities, ordinary.tip));
    PURR_CHECK(purr_entity_alive(&w.entities, w.Probe.loaded));
    PURR_CHECK(purr_entity_alive(&w.entities, loaded.tip));
    w.Probe.unload = true;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Probe.loaded));
    PURR_CHECK(!purr_entity_alive(&w.entities, loaded.child));
    PURR_CHECK(!purr_entity_alive(&w.entities, loaded.tip));
    purr_world_free(&w);
}

PURR_TEST(prefab_references_snapshot_and_pack)
{
    purr_world w = {0}, snapshot = {0}, decoded = {0};
    purr_world_init(&w, 0.1f);
    const uint64_t hash = purr_world_hash(&w);
    purr_world_copy(&snapshot, &w);
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);
    w.Probe.destroy = true;
    purr_world_tick(&w);
    PURR_CHECK(purr_world_hash(&snapshot) == hash);
    PURR_CHECK(purr_world_hash(&decoded) == hash);
    const Links links = purr_get_Links(&decoded, decoded.Probe.root);
    PURR_CHECK(purr_get_Data(&decoded, links.child).value == 25);
    PURR_CHECK(purr_entity_alive(&decoded.entities, links.tip));
    purr_world_tick(&snapshot);
    purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&decoded));
    purr_world_free(&w);
    purr_world_free(&snapshot);
    purr_world_free(&decoded);
}

PURR_TEST(prefab_local_placement_keeps_match_unchanged)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.LocalProbe.ready);
    PURR_CHECK(purr_entity_alive(&local.entities, local.LocalProbe.root));
    PURR_CHECK(purr_entity_alive(&local.entities, local.LocalProbe.loaded));
    local.LocalProbe.unload = true;
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(!purr_entity_alive(&local.entities, local.LocalProbe.loaded));
    PURR_CHECK(purr_entity_alive(&local.entities, local.LocalProbe.root));
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_world_free(&w);
    purr_local_free(&local);
}

static void prefab_run_jobs(void *self, void (*work)(void *, uint32_t), void *context)
{
    *(bool *)self = true;
    work(context, 0);
}

PURR_TEST(prefab_inherited_values_keep_source_namespace)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    w.Probe.spawnScoped = true;
    purr_world_tick(&w);
    const ScopedLinks links = purr_get_ScopedLinks(&w, w.Probe.scoped);
    PURR_CHECK(purr_get_Data(&w, links.child).value == 42);
    PURR_CHECK(purr_get_Data(&w, links.tip).value == 41);
    purr_world_free(&w);
}

static bool prefab_label_is(const purr_heaps *heap, const purr_text label, const char *expected)
{
    const purr_str text = purr_text_read(heap, label);
    return text.bytes == (int32_t)strlen(expected) && memcmp(text.ptr, expected, (size_t)text.bytes) == 0;
}

static void prefab_check_descendant_tree(const purr_world *w, const purr_entity root)
{
    const DescendantRoots roots = purr_get_DescendantRoots(w, root);
    const DescendantRefs first = purr_get_DescendantRefs(w, roots.first);
    const DescendantRefs second = purr_get_DescendantRefs(w, roots.second);
    const DescendantRefs source = purr_get_DescendantRefs(w, roots.source);
    const DescendantRefs first_child = purr_get_DescendantRefs(w, first.kept);
    const DescendantRefs second_child = purr_get_DescendantRefs(w, second.kept);
    const DescendantRefs source_child = purr_get_DescendantRefs(w, source.kept);
    PURR_CHECK(!purr_entity_equal(first.kept, second.kept) && !purr_entity_equal(first.kept, source.kept));
    PURR_CHECK(purr_entity_equal(first.self, roots.first) && purr_entity_equal(first_child.self, first.kept));
    PURR_CHECK(purr_entity_equal(second_child.self, second.kept) && purr_entity_equal(source_child.self, source.kept));
    // Unwritten references retain their source instance; written references name
    // this composition's Anchor, including overwrites of SceneRequired fields.
    PURR_CHECK(purr_entity_equal(first_child.kept, roots.firstTip) && purr_entity_equal(first_child.changed, roots.anchor));
    PURR_CHECK(purr_entity_equal(second_child.kept, roots.anchor) && purr_entity_equal(second_child.changed, second.changed));
    PURR_CHECK(purr_entity_equal(source_child.kept, roots.sourceTip) && purr_entity_equal(source_child.changed, source.changed));
    PURR_CHECK(purr_get_Data(w, roots.first).value == 41);
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, roots.first).label, "first-root"));
    PURR_CHECK(purr_get_Data(w, first.kept).value == 42 && purr_get_Data(w, second.kept).value == 84);
    PURR_CHECK(purr_get_Data(w, source.kept).value == 41);
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, first.kept).label, "inherited-child"));
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, second.kept).label, "inherited-child"));
    PURR_CHECK(purr_get_Data(w, roots.firstTip).value == 90 && purr_get_Data(w, roots.secondTip).value == 42);
    PURR_CHECK(purr_get_Data(w, roots.sourceTip).value == 42);
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, roots.firstTip).label, "default"));
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, roots.secondTip).label, "second-tip"));
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, roots.sourceTip).label, "default"));
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, roots.source).label, "source-root"));
    PURR_CHECK(purr_get_Data(w, first.changed).value == 7 && purr_get_Data(w, second.changed).value == 7);
    PURR_CHECK(prefab_label_is(&w->heap, purr_get_Data(w, source.changed).label, "sibling"));
    PURR_CHECK(purr_get_LevelSettings(w, first.kept).difficulty == 9);
    PURR_CHECK(purr_get_LevelSettings(w, second.kept).difficulty == 1 && purr_get_LevelSettings(w, source.kept).difficulty == 1);
    PURR_CHECK(purr_get_LevelSettings(w, roots.first).difficulty == 9);
    PURR_CHECK(purr_get_Data(w, roots.added).value == 31 && purr_get_Data(w, roots.anchor).value == 66);
}

PURR_TEST(prefab_descendant_overrides_merge_values_and_preserve_instances)
{
    purr_world w = {0}, snapshot = {0}, decoded = {0};
    purr_world_init(&w, 0.1f);
    PURR_CHECK(w.Probe.order == 112530122530LL);
    const uint32_t before = w.entities.next_unused;
    w.Probe.spawnDescendants = true;
    purr_world_tick(&w);
    // Each tree has one root, three independent four-entity base instances,
    // one added child and one Anchor. Overrides never create extra children.
    PURR_CHECK(w.entities.next_unused - before == 30);
    PURR_CHECK(w.Probe.descendantReady == 2 && !w.Probe.invalidDescendants);
    prefab_check_descendant_tree(&w, w.Probe.descendants);
    prefab_check_descendant_tree(&w, w.Probe.descendantsAgain);
    const DescendantRoots roots = purr_get_DescendantRoots(&w, w.Probe.descendants);
    const DescendantRoots other = purr_get_DescendantRoots(&w, w.Probe.descendantsAgain);
    PURR_CHECK(!purr_entity_equal(roots.first, other.first) && !purr_entity_equal(roots.anchor, other.anchor));
    const uint64_t hash = purr_world_hash(&w);
    purr_world_copy(&snapshot, &w);
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);
    const DescendantRefs first = purr_get_DescendantRefs(&w, roots.first);
    Data changed = purr_get_Data(&w, first.kept);
    changed.value = 123;
    purr_set_Data(&w, first.kept, changed);
    PURR_CHECK(purr_get_Data(&w, purr_get_DescendantRefs(&w, roots.second).kept).value == 84);
    PURR_CHECK(purr_get_Data(&w, purr_get_DescendantRefs(&w, roots.source).kept).value == 41);
    prefab_check_descendant_tree(&w, w.Probe.descendantsAgain);
    PURR_CHECK(purr_world_hash(&snapshot) == hash && purr_world_hash(&decoded) == hash);
    prefab_check_descendant_tree(&snapshot, snapshot.Probe.descendants);
    prefab_check_descendant_tree(&decoded, decoded.Probe.descendantsAgain);
    purr_world_tick(&snapshot);
    purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&decoded));
    purr_world_free(&decoded);
    purr_world_free(&snapshot);
    purr_world_free(&w);
}

static void prefab_check_local_descendant_tree(const purr_local *local, const purr_entity root)
{
    const purr_local_component_LocalDescendantRoots roots = purr_get_purr_local_component_LocalDescendantRoots(local, root);
    const purr_local_component_LocalDescendantRefs item = purr_get_purr_local_component_LocalDescendantRefs(local, roots.item);
    const purr_local_component_LocalDescendantRefs source = purr_get_purr_local_component_LocalDescendantRefs(local, roots.source);
    const purr_local_component_LocalDescendantRefs child = purr_get_purr_local_component_LocalDescendantRefs(local, item.kept);
    const purr_local_component_LocalDescendantRefs source_child = purr_get_purr_local_component_LocalDescendantRefs(local, source.kept);
    PURR_CHECK(purr_entity_equal(item.self, roots.item) && purr_entity_equal(child.self, item.kept));
    PURR_CHECK(purr_entity_equal(child.kept, roots.tip) && purr_entity_equal(child.changed, roots.anchor));
    PURR_CHECK(purr_entity_equal(source_child.changed, source.changed));
    PURR_CHECK(!purr_entity_equal(item.kept, source.kept) && !purr_entity_equal(item.changed, source.changed));
    PURR_CHECK(purr_get_purr_local_component_Data(local, roots.item).value == 2);
    PURR_CHECK(prefab_label_is(&local->heap, purr_get_purr_local_component_Data(local, roots.item).label, "local-root"));
    PURR_CHECK(purr_get_purr_local_component_Data(local, item.kept).value == 9);
    PURR_CHECK(prefab_label_is(&local->heap, purr_get_purr_local_component_Data(local, item.kept).label, "local-child"));
    PURR_CHECK(purr_get_purr_local_component_Data(local, roots.tip).value == 10);
    PURR_CHECK(prefab_label_is(&local->heap, purr_get_purr_local_component_Data(local, roots.tip).label, "default"));
    PURR_CHECK(purr_get_purr_local_component_Data(local, roots.source).value == 1);
    PURR_CHECK(purr_get_purr_local_component_Data(local, source.kept).value == 4);
    PURR_CHECK(purr_get_purr_local_component_Data(local, source_child.kept).value == 6);
    PURR_CHECK(purr_get_purr_local_component_Data(local, item.changed).value == 7);
    PURR_CHECK(prefab_label_is(&local->heap, purr_get_purr_local_component_Data(local, source.changed).label, "local-sibling"));
    PURR_CHECK(purr_get_purr_local_component_LevelSettings(local, roots.item).difficulty == 5);
    PURR_CHECK(purr_get_purr_local_component_Data(local, roots.added).value == 3);
}

PURR_TEST(prefab_descendant_overrides_support_local_spawn_and_scene_load)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const uint32_t before = local.entities.next_unused;
    local.LocalProbe.spawnDescendants = true;
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.entities.next_unused - before == 22);
    PURR_CHECK(local.LocalProbe.descendantReady == 2 && !local.LocalProbe.invalidDescendants);
    prefab_check_local_descendant_tree(&local, local.LocalProbe.descendants);
    prefab_check_local_descendant_tree(&local, local.LocalProbe.descendantsAgain);
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_local_free(&local);
    purr_world_free(&w);
}

PURR_TEST(prefab_temporary_handles_and_serial_order)
{
    purr_world serial = {0}, split = {0};
    purr_world_init(&serial, 0.1f);
    purr_world_init(&split, 0.1f);
    serial.Probe.batchCount = split.Probe.batchCount = 4096;
    bool pooled = false;
    const purr_jobs jobs = {.self = &pooled, .threads = 8, .run = prefab_run_jobs};
    for (int tick = 0; tick < 3; tick++) {
        purr_world_tick(&serial);
        purr_world_tick_on(&split, &jobs);
        PURR_REQUIRE(purr_world_hash(&serial) == purr_world_hash(&split));
    }
    PURR_CHECK(pooled);
    PURR_CHECK(split.Probe.ready);
    PURR_CHECK(!split.Probe.invalidWorker);
    purr_world_free(&serial);
    purr_world_free(&split);
}
