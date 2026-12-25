#include "game.h"
#include "purr_test.h"

static purr_views views;
static purr_entity FIRST, SECOND;
static void frame(purr_world *w, const purr_world *verified, purr_local *l)
{
    purr_frame(w, NULL, 1, verified, NULL, 1, l, &views);
}
PURR_TEST(query_local_fields_reads_defaults_and_writes_through_borrowed_helpers)
{
    purr_world w = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    const uint64_t hash = purr_world_hash(&w);
    l.Control.mode = 1; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.total == 18);
    PURR_CHECK(!purr_has_Body_local(&l, FIRST) && !purr_has_Body_local(&l, SECOND));
    l.Control.mode = 2; frame(&w, NULL, &l);
    PURR_CHECK(purr_get_Body_local(&l, FIRST).flash == 5 && purr_get_Body_local(&l, SECOND).flash == 5);
    PURR_CHECK(purr_list_count(purr_get_Body_local(&l, FIRST).trail) == 2 && purr_get_Body_local(&l, FIRST).pair.at[0] == 1);
    l.Control.mode = 1; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.total == 28 && purr_world_hash(&w) == hash);
    purr_local_free(&l); purr_world_free(&w);
}
PURR_TEST(query_local_fields_read_rows_resolve_current_local_values)
{
    purr_world w = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    l.Control.mode = 3; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.before == 8 && l.Seen.after == 12);
    PURR_CHECK(purr_get_Body_local(&l, FIRST).flash == 7);
    l.Control.mode = 5; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.total == 16);
    purr_local_free(&l); purr_world_free(&w);
}
PURR_TEST(query_local_fields_verified_match_values_keep_current_local_state)
{
    purr_world w = {0}, confirmed = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l); purr_world_copy(&confirmed, &w);
    purr_world_tick(&w);
    l.Control.mode = 4; frame(&w, &confirmed, &l);
    PURR_CHECK(l.Seen.positions == 3 && purr_get_Body_local(&l, FIRST).flash == 4);
    frame(&w, &confirmed, &l);
    PURR_CHECK(l.Seen.positions == 6 && purr_get_Body_local(&l, FIRST).flash == 5);
    purr_local_free(&l); purr_world_free(&confirmed); purr_world_free(&w);
}
PURR_TEST(query_local_fields_events_record_only_match_values)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    w.Actions.send = true; purr_world_tick_events(&w, NULL, &events); w.Actions.send = false;
    l.Control.mode = 2; frame(&w, NULL, &l); // Locals change after recording.
    const uint64_t hash = purr_world_hash(&w);
    l.Control.mode = 0; purr_local_events(&l, &events); frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.heard == 10 && l.Seen.sure == 30 && l.Seen.positions == 5);
    PURR_CHECK(purr_get_Body_local(&l, FIRST).flash == 15 && purr_world_hash(&w) == hash);
    purr_event_log_free(&events); purr_local_free(&l); purr_world_free(&w);
}
PURR_TEST(query_local_fields_methods_inline_actions_and_operand_order)
{
    purr_world w = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    l.Control.mode = 6; frame(&w, NULL, &l);
    PURR_CHECK(purr_get_Body_local(&l, FIRST).flash == 5);
    l.Control.mode = 7; frame(&w, NULL, &l);
    PURR_CHECK(purr_get_Body_local(&l, FIRST).flash == 6 && l.Seen.total == 2);
    l.Control.mode = 8; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.total == 30132);
    purr_local_free(&l); purr_world_free(&w);
}
PURR_TEST(query_local_fields_chunked_iteration_preserves_match_snapshots)
{
    purr_world w = {0}, snapshot = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    w.Actions.count = 5000; purr_world_tick(&w); w.Actions.count = 0;
    purr_world_copy(&snapshot, &w);
    const uint64_t hash = purr_world_hash(&w);
    l.Control.mode = 2; frame(&w, NULL, &l);
    l.Control.mode = 1; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.total == 5002 * 14);
    PURR_CHECK(purr_world_hash(&w) == hash && purr_world_hash(&snapshot) == hash);
    purr_local_free(&l); purr_world_free(&snapshot); purr_world_free(&w);
}
PURR_TEST(query_local_fields_nested_bindings_share_an_active_outer_alias)
{
    purr_world w = {0}, before = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l); purr_world_copy(&before, &w);
    const purr_entity first = purr_entity_in_slot(&w.entities, 3), second = purr_entity_in_slot(&w.entities, 4);
    frame(&w, NULL, &l);
    l.Control.mode = 9; frame(&w, &before, &l);
    PURR_CHECK(purr_get_Small_local(&l, first).value == 5);
    PURR_CHECK(purr_get_Small_local(&l, second).value == 7);
    purr_local_free(&l); purr_world_free(&before); purr_world_free(&w);
}
PURR_TEST(query_local_fields_mixed_verified_bindings_share_current_local_fields)
{
    purr_world w = {0}, confirmed = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l); purr_world_copy(&confirmed, &w);
    purr_world_tick(&w);
    l.Control.mode = 10; frame(&w, &confirmed, &l);
    PURR_CHECK(l.Seen.total == 4 && l.Seen.positions == 1);
    PURR_CHECK(!purr_has_Body_local(&l, SECOND));
    purr_local_free(&l); purr_world_free(&confirmed); purr_world_free(&w);
}
PURR_TEST(query_local_fields_mutable_reference_is_prepared_before_assignment_operands)
{
    purr_world w = {0}, confirmed = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l); purr_world_copy(&confirmed, &w);
    l.Control.mode = 5; frame(&w, NULL, &l);
    const purr_entity first = purr_entity_in_slot(&w.entities, 3), second = purr_entity_in_slot(&w.entities, 4);
    l.Control.mode = 11; frame(&w, &confirmed, &l);
    PURR_CHECK(purr_get_Small_local(&l, first).value == 16);
    PURR_CHECK(purr_get_Small_local(&l, second).value == 8);
    purr_local_free(&l); purr_world_free(&confirmed); purr_world_free(&w);
}
PURR_TEST(query_local_fields_readonly_outer_and_row_borrows_observe_query_writes)
{
    for (int mode = 12; mode <= 13; mode++) {
        purr_world w = {0}; purr_local l = {0};
        purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
        l.Control.mode = mode; frame(&w, NULL, &l);
        PURR_CHECK(l.Seen.total == 2);
        PURR_CHECK(purr_get_Plain_local(&l, purr_entity_in_slot(&w.entities, 5)).value == 9);
        PURR_CHECK(purr_get_Plain_local(&l, purr_entity_in_slot(&w.entities, 6)).value == 9);
        purr_local_free(&l); purr_world_free(&w);
    }
}
PURR_TEST(query_local_fields_separate_loops_read_match_fields_then_attached_helper_defaults)
{
    purr_world w = {0}; purr_local l = {0};
    purr_world_init(&w, 1.0f / 60); FIRST = purr_entity_in_slot(&w.entities, 1); SECOND = purr_entity_in_slot(&w.entities, 2); purr_local_init(&l);
    const uint64_t hash = purr_world_hash(&w);
    l.Control.mode = 14; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.before == 3 && l.Seen.total == 18);
    PURR_CHECK(!purr_has_Body_local(&l, FIRST) && !purr_has_Body_local(&l, SECOND));
    l.Control.mode = 2; frame(&w, NULL, &l);
    l.Seen.before = 0; l.Seen.total = 0;
    l.Control.mode = 14; frame(&w, NULL, &l);
    PURR_CHECK(l.Seen.before == 3 && l.Seen.total == 28);
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_local_free(&l); purr_world_free(&w);
}
