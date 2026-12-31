// Tests for purr/embed_view.h: schema parsing, zero-copy view packet reading,
// frame-to-frame entity/row diffing, command payload encoding, and malformed
// input bounds safety.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr/time.h"
#include "purr_test.h"

// Stubs for extern functions declared in platform/tests/embed.purr.
void Seen(const int ticks, const int presses)
{
    (void)ticks;
    (void)presses;
}

void Held(const int note, const int number, const purr_external_ref shape, const purr_external_ref look,
          const purr_external_ref ding)
{
    (void)note;
    (void)number;
    (void)shape;
    (void)look;
    (void)ding;
}

static char program_name[] = "embed_view";

static purr_embed *start_game(void)
{
    static char *argv[] = {program_name, (char *)"--start"};
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
}

static void step_frames(purr_embed *e, const int count)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
}

static void put_u32(uint8_t *p, const uint32_t v)
{
    memcpy(p, &v, sizeof v);
}

static void put_u64(uint8_t *p, const uint64_t v)
{
    memcpy(p, &v, sizeof v);
}

static void write_entity_row(uint8_t *row, const uint64_t birth, const uint64_t lineage, const uint32_t flags,
                             const uint32_t prefab, const uint32_t parent)
{
    put_u64(row, birth);
    put_u64(row + 8u, lineage);
    put_u32(row + 16u, flags);
    put_u32(row + 20u, prefab);
    put_u32(row + 24u, parent);
    put_u32(row + 28u, 0u);
}

// ---------------------------------------------------------------------------
// 1. Real game schema parsing & indexed lookups

PURR_TEST(embed_view_schema_from_real_game)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e != NULL);
    uint32_t json_size = 0;
    const char *json = purr_embed_schema(e, &json_size);
    PURR_REQUIRE(json != NULL && json_size > 0u);

    char err[256] = {0};
    purr_view_schema *s = purr_view_schema_parse(json, json_size, err, sizeof err);
    PURR_REQUIRE(s != NULL);
    PURR_CHECK(err[0] == '\0');
    PURR_CHECK(s->abi == PURR_SCHEMA_ABI);
    PURR_CHECK(s->hash == purr_game_api.hash);
    PURR_CHECK(s->tick_rate == 30u);
    PURR_CHECK(s->type_count >= purr_game_layout.type_count + 3u);

    // Component lookup by name & by id, local companion, defaults, perEntity, has_strings
    const purr_view_type *counter = purr_view_schema_find_type(s, "Counter");
    PURR_REQUIRE(counter != NULL);
    PURR_CHECK(purr_view_schema_type(s, counter->id) == counter);
    PURR_CHECK(counter->kind == PURR_VIEW_TYPE_COMPONENT);
    PURR_CHECK(counter->size == (uint32_t)sizeof(Counter));
    PURR_CHECK(counter->per_entity);
    PURR_CHECK(!counter->is_scene);
    PURR_CHECK(counter->has_strings);
    PURR_CHECK(counter->local_type >= 0);
    PURR_REQUIRE(counter->defaults != NULL && counter->defaults_size == counter->size);

    uint32_t rate_idx = 0;
    const purr_view_field *rate_f = purr_view_type_find_field(counter, "rate", &rate_idx);
    PURR_REQUIRE(rate_f != NULL);
    PURR_CHECK(rate_f->kind == PURR_VIEW_FIELD_FLOAT && rate_f->offset == (uint32_t)offsetof(Counter, rate));
    float default_rate = 0.0f;
    PURR_CHECK(purr_view_read_f32(counter->defaults, counter->defaults_size, rate_f->offset, &default_rate));
    PURR_CHECK(default_rate == 2.5f);

    const purr_view_type *counter_local = purr_view_schema_type(s, (uint32_t)counter->local_type);
    PURR_REQUIRE(counter_local != NULL);
    PURR_CHECK(counter_local->kind == PURR_VIEW_TYPE_LOCAL);
    PURR_CHECK(counter_local->owner_type == (int32_t)counter->id);
    PURR_CHECK(counter_local->per_entity);

    // Scene tag component
    const purr_view_type *main_tag = purr_view_schema_find_type(s, "Main");
    PURR_REQUIRE(main_tag != NULL);
    PURR_CHECK(main_tag->kind == PURR_VIEW_TYPE_COMPONENT && main_tag->is_scene && main_tag->per_entity);

    // Unplaced component defaults (yes = 69.0f)
    const purr_view_type *unplaced = purr_view_schema_find_type(s, "Unplaced");
    PURR_REQUIRE(unplaced != NULL && unplaced->defaults != NULL);
    float yes = 0.0f;
    PURR_CHECK(purr_view_read_f32(unplaced->defaults, unplaced->defaults_size, 0u, &yes) && yes == 69.0f);

    // Singleton & its local companion (per_entity == false)
    const purr_view_type *tally = purr_view_schema_find_type(s, "Tally");
    PURR_REQUIRE(tally != NULL);
    PURR_CHECK(tally->kind == PURR_VIEW_TYPE_SINGLETON && !tally->per_entity && tally->local_type >= 0);
    const purr_view_type *tally_local = purr_view_schema_type(s, (uint32_t)tally->local_type);
    PURR_REQUIRE(tally_local != NULL);
    PURR_CHECK(tally_local->kind == PURR_VIEW_TYPE_LOCAL && tally_local->owner_type == (int32_t)tally->id
               && !tally_local->per_entity);

    // Placement does not shadow its component in find_type, and is reachable via find_type_kind
    const purr_view_type *spark = purr_view_schema_find_type(s, "Spark");
    const purr_view_type *spark_place = purr_view_schema_find_type_kind(s, "Spark", PURR_VIEW_TYPE_PLACEMENT);
    PURR_REQUIRE(spark != NULL && spark_place != NULL);
    PURR_CHECK(spark->kind == PURR_VIEW_TYPE_COMPONENT && spark_place->kind == PURR_VIEW_TYPE_PLACEMENT);
    PURR_CHECK(spark_place->of_type == (int32_t)spark->id && spark_place->per_entity);

    // Commands, events, prefabs, scenes
    const purr_view_type *bump = purr_view_schema_find_command(s, "Bump");
    const purr_view_type *rename = purr_view_schema_find_command(s, "Rename");
    const purr_view_type *ticked = purr_view_schema_find_event(s, "Ticked");
    PURR_REQUIRE(bump != NULL && rename != NULL && ticked != NULL);
    PURR_CHECK(bump->kind == PURR_VIEW_TYPE_COMMAND && !bump->has_strings);
    PURR_CHECK(rename->kind == PURR_VIEW_TYPE_COMMAND && rename->has_strings);
    PURR_CHECK(ticked->kind == PURR_VIEW_TYPE_EVENT && ticked->has_strings);
    PURR_CHECK(purr_view_schema_find_prefab(s, "Lamp") == 0);
    PURR_CHECK(purr_view_schema_find_prefab(s, "Missing") == -1);
    PURR_CHECK(purr_view_schema_find_scene(s, "Arena") >= 0);
    PURR_CHECK(purr_view_schema_find_scene(s, "Puppets") >= 0);
    PURR_CHECK(purr_view_schema_find_scene(s, "Missing") == -1);

    purr_view_schema_free(s);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// 2. Real game view packet reading: entities, components, singletons, strings, lists, events

PURR_TEST(embed_view_packet_real_game_and_events)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e != NULL);
    uint32_t json_size = 0;
    const char *json = purr_embed_schema(e, &json_size);
    purr_view_schema *s = purr_view_schema_parse(json, json_size, NULL, 0);
    PURR_REQUIRE(s != NULL);

    const purr_view_type *counter_t = purr_view_schema_find_type(s, "Counter");
    const purr_view_type *tally_t = purr_view_schema_find_type(s, "Tally");
    const purr_view_type *ticked_t = purr_view_schema_find_event(s, "Ticked");
    PURR_REQUIRE(counter_t && tally_t && ticked_t);

    const purr_view_field *f_ticks = purr_view_type_find_field(counter_t, "ticks", NULL);
    const purr_view_field *f_label = purr_view_type_find_field(counter_t, "label", NULL);
    const purr_view_field *f_marks = purr_view_type_find_field(counter_t, "marks", NULL);
    const purr_view_field *f_rate = purr_view_type_find_field(counter_t, "rate", NULL);
    const purr_view_field *f_level = purr_view_type_find_field(tally_t, "level", NULL);
    const purr_view_field *ev_ticks = purr_view_type_find_field(ticked_t, "ticks", NULL);
    const purr_view_field *ev_label = purr_view_type_find_field(ticked_t, "label", NULL);
    const purr_view_field *ev_words = purr_view_type_find_field(ticked_t, "words", NULL);
    PURR_REQUIRE(f_ticks && f_label && f_marks && f_rate && f_level && ev_ticks && ev_label && ev_words);

    int predicted_events = 0, verified_events = 0;
    bool checked_components = false;

    for (int frame = 0; frame < 60; frame++) {
        step_frames(e, 1);
        uint32_t size = 0;
        const uint8_t *raw = purr_embed_view(e, &size);
        PURR_REQUIRE(raw != NULL);

        purr_view_packet pkt;
        char err[256] = {0};
        PURR_REQUIRE(purr_view_packet_open(&pkt, raw, size, err, sizeof err));
        PURR_CHECK(pkt.game_hash == s->hash);
        if (frame >= 5) PURR_CHECK(pkt.in_match);

        if (frame == 30) {
            PURR_CHECK(pkt.entity_count == 2u);
            purr_view_section sec;
            PURR_REQUIRE(purr_view_packet_component(&pkt, counter_t->id, &sec));
            PURR_REQUIRE(sec.count == 1u && sec.stride == counter_t->size);

            uint32_t erow = 0;
            const uint8_t *val = NULL;
            PURR_REQUIRE(purr_view_section_row(&sec, 0u, &erow, &val));
            PURR_CHECK(purr_view_section_value_for_entity(&sec, erow) == val);

            purr_view_entity ent;
            PURR_REQUIRE(purr_view_packet_entity(&pkt, erow, &ent));
            PURR_CHECK((ent.flags & PURR_VIEW_ENTITY_OWNED_BY_ME) != 0u);
            PURR_CHECK((ent.flags & PURR_VIEW_ENTITY_OWNED) != 0u);
            PURR_CHECK((ent.flags & PURR_VIEW_ENTITY_LOCAL) == 0u);
            PURR_CHECK(ent.parent == PURR_PACKET_NONE);

            uint64_t mask[4] = {0};
            purr_view_packet_entity_component_mask(&pkt, erow, mask, 4u);
            PURR_CHECK((mask[counter_t->id >> 6] & (UINT64_C(1) << (counter_t->id & 63u))) != 0u);

            int32_t ticks = 0;
            float rate = 0.0f;
            purr_view_str label = {0};
            purr_view_list marks = {0};
            PURR_CHECK(purr_view_read_i32(val, sec.stride, f_ticks->offset, &ticks) && ticks >= 10);
            PURR_CHECK(purr_view_read_f32(val, sec.stride, f_rate->offset, &rate) && rate == 2.5f);
            PURR_CHECK(purr_view_read_field_string(&pkt, val, sec.stride, f_label, &label));
            PURR_CHECK(label.size == 7u && memcmp(label.data, "counted", 7u) == 0);
            PURR_CHECK(purr_view_read_field_list(&pkt, val, sec.stride, f_marks, &marks));
            PURR_REQUIRE(marks.count == 3u && marks.element_size == 4u);
            int32_t m0 = 0, m1 = 0, m2 = 0;
            PURR_CHECK(purr_view_read_i32(purr_view_list_at(&marks, 0u), 4u, 0u, &m0) && m0 == 4);
            PURR_CHECK(purr_view_read_i32(purr_view_list_at(&marks, 1u), 4u, 0u, &m1) && m1 == 5);
            PURR_CHECK(purr_view_read_i32(purr_view_list_at(&marks, 2u), 4u, 0u, &m2) && m2 == 6);

            purr_view_section tsec;
            PURR_REQUIRE(purr_view_packet_singleton(&pkt, tally_t->id, &tsec));
            uint32_t tsize = 0;
            const uint8_t *tval = purr_view_section_singleton_value(&tsec, &tsize);
            PURR_REQUIRE(tval != NULL && tsize == tally_t->size);
            float level = 0.0f;
            PURR_CHECK(purr_view_read_f32(tval, tsize, f_level->offset, &level) && level > 0.3f && level < 0.7f);
            checked_components = true;
        }

        purr_view_event_iter eit;
        purr_view_event_iter_begin(&eit, &pkt);
        purr_view_event ev;
        while (purr_view_event_iter_next(&eit, &ev)) {
            if (ev.type_id != ticked_t->id) continue;
            if (ev.flags & PURR_VIEW_EVENT_PREDICTED) predicted_events++;
            if (ev.flags & PURR_VIEW_EVENT_VERIFIED) verified_events++;
            PURR_CHECK(ev.target_row < pkt.entity_count);
            purr_view_entity target;
            PURR_CHECK(purr_view_packet_entity(&pkt, ev.target_row, &target));
            PURR_CHECK(target.birth == ev.target_birth && target.lineage == ev.target_lineage);
            int32_t tval = 0;
            purr_view_str lstr = {0};
            purr_view_list wlist = {0};
            PURR_CHECK(purr_view_read_i32(ev.value, ev.value_size, ev_ticks->offset, &tval) && tval % 10 == 0);
            PURR_CHECK(purr_view_read_field_string(&pkt, ev.value, ev.value_size, ev_label, &lstr));
            PURR_CHECK(lstr.size == 7u && memcmp(lstr.data, "counted", 7u) == 0);
            PURR_CHECK(purr_view_read_field_list(&pkt, ev.value, ev.value_size, ev_words, &wlist));
            PURR_REQUIRE(wlist.count == 2u);
            purr_view_str w0 = {0}, w1 = {0};
            PURR_CHECK(purr_view_read_string(&pkt, purr_view_list_at(&wlist, 0u), wlist.element_size, 0u, &w0));
            PURR_CHECK(purr_view_read_string(&pkt, purr_view_list_at(&wlist, 1u), wlist.element_size, 0u, &w1));
            PURR_CHECK(w0.size == 1u && w0.data[0] == 'a' && w1.size == 1u && w1.data[0] == 'b');
        }
    }

    PURR_CHECK(checked_components);
    PURR_CHECK(predicted_events >= 2 && verified_events >= 2);
    purr_view_schema_free(s);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// 3. Command builder end-to-end with purr_embed_command (primitives, strings, lists)

PURR_TEST(dev_console)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e);
    step_frames(e, 8);
    PURR_CHECK(strstr(purr_embed_console(e, "GiveA", 1), "GiveAmmo(int amount)"));
    const uint64_t start = purr_time_now_ns();
    for (int i = 0; i < 500; ++i) {
        PURR_CHECK(!strcmp(purr_embed_console(e, "givea", 2), "GiveAmmo "));
    }
    printf("console: 500 completions in %.3f ms\n", (double)(purr_time_now_ns() - start) * 1e-6);
    PURR_CHECK(!strstr(purr_embed_console(e, "help", 0), "Bump"));
    PURR_CHECK(strstr(purr_embed_console(e, "ResetScore", 0), "Sent"));
    PURR_CHECK(strstr(purr_embed_console(e, "Bump 10", 0), "Unknown"));
    PURR_CHECK(strstr(purr_embed_console(e, "SetLabel \"hi", 0), "Close quotes"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 2x", 0), "amount"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 2147483648", 0), "amount"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 5 6", 0), "Usage"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 10 @0:0", 0), "No matching"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 30", 0), "Sent"));
    PURR_CHECK(strstr(purr_embed_console(e, "SetLabel \"hello world\"", 0), "Sent"));
    step_frames(e, 8);
    PURR_CHECK(strstr(purr_embed_console(e, "entities", 0), "Counter"));
    PURR_CHECK(strstr(purr_embed_console(e, "network", 0), "ping"));
    PURR_CHECK(strstr(purr_embed_console(e, "hash", 0), "Tick"));
    bool found = false;
    for (int i = 0; i < 10; ++i) {
        char line[32];
        snprintf(line, sizeof line, "inspect %d", i);
        const char *reply = purr_embed_console(e, line, 0);
        if (strstr(reply, "presses=30") && strstr(reply, "hello world")) found = true;
    }
    PURR_CHECK(found);
    purr_embed_destroy(e);
}

PURR_TEST(console_editor)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e);
    step_frames(e, 8);
    PURR_CHECK(!strcmp(purr_embed_console(e, "calc (10 + 5) * 2", PURR_CONSOLE_HINT), "= 30"));
    PURR_CHECK(!strcmp(purr_embed_console(e, "calc 10 - 2*3 + -1", PURR_CONSOLE_SUBMIT), "+3"));
    PURR_CHECK(strstr(purr_embed_console(e, "calc 4/(1-1)", PURR_CONSOLE_SUBMIT), "!Cannot divide"));
    PURR_CHECK(strstr(purr_embed_console(e, "calc -------------------------------(---5)", 0), "nested"));
    PURR_CHECK(strstr(purr_embed_console(e, "calc 1e300*1e300", 0), "range"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 3/2", 6), "!amount"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 1/0", 1), "divide"));
    PURR_CHECK(strstr(purr_embed_console(e, "GiveAmmo 5*6", 1), "= 30"));
    char picked[128];
    strcpy(picked, purr_embed_console(e, "GiveAmmo 1 ", 2));
    PURR_CHECK(strstr(picked, "GiveAmmo 1 @"));
    PURR_CHECK(strstr(purr_embed_console(e, picked, 1), "Enter to submit"));
    PURR_CHECK(strstr(purr_embed_console(e, "help GiveAmmo", 0), "int amount"));
    PURR_CHECK(!strcmp(purr_embed_console(e, "h", 2), "help "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "help ", 2), "hash "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "hash ", 3), "help "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "bind F6 Gi", 2), "bind F6 GiveAmmo "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "GiveAmmo 5", 4), "calc 10 - 2*3 + -1"));
    PURR_CHECK(!strcmp(purr_embed_console(e, "calc 10 - 2*3 + -1", 5), "GiveAmmo 5"));
    PURR_CHECK(*purr_embed_console(e, "bind F6 GiveAmmo 5*6", 6) == '=');
    PURR_CHECK(*purr_embed_console(e, "bind F7 SetLabel \"hello there\"", 6) == '=');
    PURR_CHECK(*purr_embed_console(e, "bind F6 GiveAmmo 1/0", 6) == '!');
    PURR_CHECK(*purr_embed_console(e, "bind F8 bind F9 hash", 6) == '!');
    PURR_CHECK(*purr_embed_console(e, "bind F8 Bump 1", 6) == '!');
    char saved[4096];
    strcpy(saved, purr_embed_console(e, "", PURR_CONSOLE_DUMP));
    PURR_CHECK(!strcmp(saved, "F6 GiveAmmo 5*6\nF7 SetLabel \"hello there\""));
    // A key that opens the console takes no shortcut, and one it had says it doesn't run and is kept
    purr_embed_console(e, "Tilde F6 F10", PURR_CONSOLE_KEYS);
    PURR_CHECK(!strcmp(purr_embed_console(e, "bind F10 hash", 6), "!F10 opens the console. Choose another key."));
    PURR_CHECK(*purr_embed_console(e, "bind F6 hash", 6) == '!');
    PURR_CHECK(!strcmp(purr_embed_console(e, "bind F1", 2), "bind F1 "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "bind F1 ", 2), "bind F11 "));
    PURR_CHECK(strstr(purr_embed_console(e, "binds", 0), "F6 GiveAmmo 5*6  (doesn't run: F6 opens the console)\nF7 SetLabel"));
    PURR_CHECK(!*purr_embed_console(e, "F6", PURR_CONSOLE_SHORTCUT) && *purr_embed_console(e, "F7", PURR_CONSOLE_SHORTCUT));
    PURR_CHECK(!strcmp(purr_embed_console(e, "", PURR_CONSOLE_DUMP), saved));
    purr_embed_console(e, "", PURR_CONSOLE_KEYS);
    PURR_CHECK(!strcmp(purr_embed_console(e, "binds", 0), saved));
    PURR_CHECK(!*purr_embed_console(e, "Camera.SetFov float value", PURR_CONSOLE_LOCAL));
    PURR_CHECK(*purr_embed_console(e, "Camera.SetFov", PURR_CONSOLE_LOCAL));
    PURR_CHECK(*purr_embed_console(e, "Camera.Invalid object scene", PURR_CONSOLE_LOCAL));
    PURR_CHECK(!strcmp(purr_embed_console(e, "setf", 2), "SetFov "));
    PURR_CHECK(strstr(purr_embed_console(e, "SetFov ", 1), "[local]"));
    PURR_CHECK(*purr_embed_console(e, "SetFov 1/0", 6) == '!');
    PURR_CHECK(!strcmp(purr_embed_console(e, "SetFov 5*12", 6), "~Camera.SetFov\n60"));
    purr_embed_console(e, "SetFov 5*12", PURR_CONSOLE_LOCAL_OK);
    PURR_CHECK(!strcmp(purr_embed_console(e, "", 4), "SetFov 5*12"));
    PURR_CHECK(*purr_embed_console(e, "bind F9 SetFov 4*20", 6) == '=');
    PURR_CHECK(!strcmp(purr_embed_console(e, "F9", 8), "~Camera.SetFov\n80"));
    PURR_CHECK(!*purr_embed_console(e, "Overlay.Show Mode=All,Some mode bool on float2 pos string text", 11));
    PURR_CHECK(!strcmp(purr_embed_console(e, "Show S", 2), "Show Some "));
    PURR_CHECK(!strcmp(purr_embed_console(e, "Show all 1 1+1,3 \"a b\"", 6), "~Overlay.Show\nAll\ntrue\n2,3\na b"));
    PURR_CHECK(!*purr_embed_console(e, "Other.SetFov", 11));
    PURR_CHECK(*purr_embed_console(e, "SetFov", 6) == '!');
    PURR_CHECK(!strcmp(purr_embed_console(e, "Other.SetFov", 6), "~Other.SetFov"));
    purr_embed_console(e, "", PURR_CONSOLE_CLEAR_LOCALS);
    PURR_CHECK(*purr_embed_console(e, "SetFov 10", 6) == '!');
    step_frames(e, 8);
    PURR_CHECK(strstr(purr_embed_console(e, "inspect 0", 0), "presses=0"));
    purr_embed_destroy(e);

    e = start_game();
    PURR_REQUIRE(e);
    step_frames(e, 8);
    PURR_CHECK(!*purr_embed_console(e, "F6", 8));
    purr_embed_console(e, saved, PURR_CONSOLE_RESTORE);
    PURR_CHECK(!strcmp(purr_embed_console(e, "binds", 0), saved));
    PURR_CHECK(strstr(purr_embed_console(e, "F6", 8), "Sent"));
    PURR_CHECK(strstr(purr_embed_console(e, "F7", 8), "Sent"));
    step_frames(e, 8);
    const char *reply = purr_embed_console(e, "inspect 0", 0);
    PURR_CHECK(strstr(reply, "presses=30") && strstr(reply, "hello there"));
    PURR_CHECK(*purr_embed_console(e, "unbind F6", 6) == '=');
    PURR_CHECK(!*purr_embed_console(e, "F6", 8));
    purr_embed_destroy(e);
}

PURR_TEST(embed_view_command_builder_real_game)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e != NULL);
    step_frames(e, 5);

    uint32_t json_size = 0;
    const char *json = purr_embed_schema(e, &json_size);
    purr_view_schema *s = purr_view_schema_parse(json, json_size, NULL, 0);
    PURR_REQUIRE(s != NULL);

    const purr_view_type *bump_t = purr_view_schema_find_command(s, "Bump");
    const purr_view_type *rename_t = purr_view_schema_find_command(s, "Rename");
    const purr_view_type *ticked_t = purr_view_schema_find_event(s, "Ticked");
    const purr_view_type *tally_t = purr_view_schema_find_type(s, "Tally");
    PURR_REQUIRE(bump_t && rename_t && ticked_t && tally_t);

    purr_view_command_builder b = {0};

    // Non-command type rejected
    PURR_CHECK(!purr_view_cmd_begin(&b, s, ticked_t->id));
    PURR_CHECK(!purr_view_cmd_begin_named(&b, s, "NoSuchCommand"));

    // Encode Bump by name and send
    const uint8_t *payload = NULL;
    uint32_t payload_size = 0;
    PURR_CHECK(purr_view_cmd_begin_named(&b, s, "Bump"));
    PURR_CHECK(purr_view_cmd_set_i32(&b, "by", 11));
    PURR_CHECK(purr_view_cmd_finish(&b, &payload, &payload_size));
    PURR_CHECK(payload_size == bump_t->size);
    PURR_CHECK(purr_embed_command(e, bump_t->id, 0, 0, payload, payload_size));

    // Reuse builder: encode Rename by field index with UTF-8 string + List<byte> + List<int>
    uint32_t idx_name = 0, idx_marks = 0, idx_scores = 0;
    PURR_REQUIRE(purr_view_type_find_field(rename_t, "name", &idx_name) != NULL);
    PURR_REQUIRE(purr_view_type_find_field(rename_t, "marks", &idx_marks) != NULL);
    PURR_REQUIRE(purr_view_type_find_field(rename_t, "scores", &idx_scores) != NULL);

    const uint8_t marks_in[3] = {3u, 1u, 4u};
    const int32_t scores_in[3] = {-10, 42, 99999};
    PURR_CHECK(purr_view_cmd_begin(&b, s, rename_t->id));
    PURR_CHECK(purr_view_cmd_set_cstr_at(&b, idx_name, "hello-view"));
    PURR_CHECK(purr_view_cmd_set_list_at(&b, idx_marks, marks_in, 3u, 1u));
    PURR_CHECK(purr_view_cmd_set_list_at(&b, idx_scores, scores_in, 3u, 4u));
    PURR_CHECK(purr_view_cmd_finish(&b, &payload, &payload_size));
    PURR_CHECK(purr_embed_command(e, rename_t->id, 0, 0, payload, payload_size));

    step_frames(e, 10);

    // Verify match state via purr_view_packet
    uint32_t psize = 0;
    const uint8_t *raw = purr_embed_view(e, &psize);
    purr_view_packet pkt;
    PURR_REQUIRE(purr_view_packet_open(&pkt, raw, psize, NULL, 0));
    purr_view_section tsec;
    PURR_REQUIRE(purr_view_packet_singleton(&pkt, tally_t->id, &tsec));
    uint32_t tsize = 0;
    const uint8_t *tval = purr_view_section_singleton_value(&tsec, &tsize);
    PURR_REQUIRE(tval != NULL);

    int32_t bumps = 0;
    const purr_view_field *f_bumps = purr_view_type_find_field(tally_t, "bumps", NULL);
    const purr_view_field *f_name = purr_view_type_find_field(tally_t, "name", NULL);
    const purr_view_field *f_marks = purr_view_type_find_field(tally_t, "marks", NULL);
    const purr_view_field *f_scores = purr_view_type_find_field(tally_t, "scores", NULL);
    PURR_REQUIRE(f_bumps && f_name && f_marks && f_scores);
    PURR_CHECK(purr_view_read_i32(tval, tsize, f_bumps->offset, &bumps) && bumps == 11);

    purr_view_str got_name = {0};
    purr_view_list got_marks = {0}, got_scores = {0};
    PURR_CHECK(purr_view_read_field_string(&pkt, tval, tsize, f_name, &got_name));
    PURR_CHECK(got_name.size == 10u && memcmp(got_name.data, "hello-view", 10u) == 0);
    PURR_CHECK(purr_view_read_field_list(&pkt, tval, tsize, f_marks, &got_marks));
    PURR_CHECK(got_marks.count == 3u && memcmp(got_marks.data, marks_in, 3u) == 0);
    PURR_CHECK(purr_view_read_field_list(&pkt, tval, tsize, f_scores, &got_scores));
    PURR_CHECK(got_scores.count == 3u && memcmp(got_scores.data, scores_in, sizeof scores_in) == 0);

    // Empty strings & lists produce valid zero-tail payload accepted by purr_embed_command
    PURR_CHECK(purr_view_cmd_begin(&b, s, rename_t->id));
    PURR_CHECK(purr_view_cmd_set_cstr_at(&b, idx_name, ""));
    PURR_CHECK(purr_view_cmd_set_list_at(&b, idx_marks, NULL, 0u, 1u));
    PURR_CHECK(purr_view_cmd_set_list_at(&b, idx_scores, NULL, 0u, 4u));
    PURR_CHECK(purr_view_cmd_finish(&b, &payload, &payload_size));
    PURR_CHECK(payload_size == rename_t->size);
    PURR_CHECK(purr_embed_command(e, rename_t->id, 0, 0, payload, payload_size));

    // Error handling: invalid UTF-8, wrong list element size, unknown field poison the builder until next begin
    PURR_CHECK(purr_view_cmd_begin(&b, s, rename_t->id));
    PURR_CHECK(!purr_view_cmd_set_string_at(&b, idx_name, "\xFF\xFE", 2u));
    PURR_CHECK(!purr_view_cmd_finish(&b, &payload, &payload_size));

    PURR_CHECK(purr_view_cmd_begin(&b, s, rename_t->id));
    PURR_CHECK(!purr_view_cmd_set_list_at(&b, idx_scores, scores_in, 3u, 2u)); // element_size mismatch (2 != 4)
    PURR_CHECK(!purr_view_cmd_finish(&b, &payload, &payload_size));

    PURR_CHECK(purr_view_cmd_begin(&b, s, bump_t->id));
    PURR_CHECK(!purr_view_cmd_set_f32(&b, "by", 1.0f)); // int field rejects float
    PURR_CHECK(!purr_view_cmd_finish(&b, &payload, &payload_size));

    purr_view_cmd_free(&b);
    purr_view_schema_free(s);
    purr_embed_destroy(e);
}

// A field of the match written by a purr_view_writer, for purr_embed_match_field and purr_embed_local_field: its bytes
// alone, with what a text and a list hold after them
PURR_TEST(embed_view_field_changes)
{
    purr_embed *e = start_game();
    PURR_REQUIRE(e != NULL);
    step_frames(e, 5);
    uint32_t size = 0;
    const char *json = purr_embed_schema(e, &size);
    purr_view_schema *s = purr_view_schema_parse(json, size, NULL, 0);
    PURR_REQUIRE(s != NULL);
    const purr_view_type *tally = purr_view_schema_find_type(s, "Tally"), *rename = purr_view_schema_find_command(s, "Rename");
    PURR_REQUIRE(tally && rename && tally->local_type >= 0);
    const purr_view_type *local = purr_view_schema_type(s, (uint32_t)tally->local_type);
    uint32_t bumps = 0, name = 0, scores = 0, shown = 0;
    PURR_REQUIRE(purr_view_type_find_field(tally, "bumps", &bumps) && purr_view_type_find_field(tally, "name", &name) &&
                 purr_view_type_find_field(tally, "scores", &scores) && purr_view_type_find_field(local, "shown", &shown));

    purr_view_command_builder b = {0};
    purr_view_writer w;
    const uint8_t *value = NULL;
    PURR_CHECK(!purr_view_cmd_begin(&b, s, tally->id) && !purr_view_cmd_begin_change(&b, s, rename->id));
    PURR_CHECK(!purr_view_cmd_finish_field(&b, 0u, &value, &size) && !value && !size);

    PURR_REQUIRE(purr_view_cmd_begin_change(&b, s, tally->id));
    purr_view_write_begin(&w, &b, "`Tally`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, bumps) && purr_view_write_int(&w, 4321));
    PURR_CHECK(!purr_view_cmd_finish_field(&b, tally->field_count, &value, &size));
    PURR_REQUIRE(purr_view_cmd_finish_field(&b, bumps, &value, &size));
    PURR_CHECK(size == sizeof(int32_t));
    PURR_CHECK(purr_embed_match_field(e, tally->id, tally->fields[bumps].offset, 0, 0, value, size));

    PURR_REQUIRE(purr_view_cmd_begin_change(&b, s, tally->id));
    purr_view_write_begin(&w, &b, "`Tally`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, name) && purr_view_write_text(&w, "typed", 5u));
    PURR_REQUIRE(purr_view_cmd_finish_field(&b, name, &value, &size));
    PURR_CHECK(size > tally->fields[name].size + 5u);
    PURR_CHECK(purr_embed_match_field(e, tally->id, tally->fields[name].offset, 0, 0, value, size));

    PURR_REQUIRE(purr_view_cmd_begin_change(&b, s, tally->id));
    purr_view_write_begin(&w, &b, "`Tally`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, scores) && purr_view_write_items(&w, 2u) && purr_view_write_int(&w, -7) && purr_view_write_int(&w, 70000));
    PURR_REQUIRE(purr_view_cmd_finish_field(&b, scores, &value, &size));
    PURR_CHECK(purr_embed_match_field(e, tally->id, tally->fields[scores].offset, 0, 0, value, size));

    PURR_REQUIRE(purr_view_cmd_begin_change(&b, s, local->id));
    purr_view_write_begin(&w, &b, "`Tally`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, shown) && purr_view_write_int(&w, 12));
    PURR_REQUIRE(purr_view_cmd_finish_field(&b, shown, &value, &size));
    PURR_CHECK(purr_embed_local_field(e, local->id, local->fields[shown].offset, 0, 0, value, size));

    step_frames(e, 3);
    const uint8_t *raw = purr_embed_view(e, &size);
    purr_view_packet pkt;
    purr_view_section section;
    PURR_REQUIRE(purr_view_packet_open(&pkt, raw, size, NULL, 0) && purr_view_packet_singleton(&pkt, tally->id, &section));
    const uint8_t *now = purr_view_section_singleton_value(&section, &size);
    PURR_REQUIRE(now != NULL);
    int32_t got = 0;
    PURR_CHECK(purr_view_read_i32(now, size, tally->fields[bumps].offset, &got) && got == 4321);
    purr_view_str text = {0};
    PURR_CHECK(purr_view_read_field_string(&pkt, now, size, &tally->fields[name], &text) && text.size == 5u && memcmp(text.data, "typed", 5u) == 0);
    purr_view_list list = {0};
    const int32_t wanted[2] = {-7, 70000};
    PURR_CHECK(purr_view_read_field_list(&pkt, now, size, &tally->fields[scores], &list) && list.count == 2u && memcmp(list.data, wanted, sizeof wanted) == 0);

    purr_view_cmd_free(&b);
    purr_view_schema_free(s);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// 4. All primitive/vector/quaternion/color/entity/enum readers + command defaults

PURR_TEST(embed_view_all_types_and_command_defaults)
{
    // A synthetic schema covering every scalar/vector/quaternion/color/entity/enum/text/list type,
    // plus declared default bytes (default i32 = 0x11223344, default f32 = 2.0f = 0x40000000).
    static const char schema_json[] =
        "{"
        "\"abi\":2,\"hash\":\"0123456789ABCDEF\",\"typesHash\":\"FEDCBA9876543210\","
        "\"game\":\"Synth\",\"tickRate\":60,"
        "\"types\":["
        "  {\"name\":\"All\",\"kind\":\"command\",\"size\":160,\"local\":-1,\"perEntity\":false,"
        "   \"defaults\":\""
        "44332211" // 0: i32 = 0x11223344
        "00000000" // 4: u32
        "0000000000000000" // 8: i64
        "00000040" // 16: f32 = 2.0f
        "00000000" // 20: pad
        "0000000000000000" // 24: f64
        "01" // 32: flag = true
        "00" // 33: b
        "0000" // 34: pad
        "0000000000000000" // 36: v2
        "000000000000000000000000" // 44: v3
        "00000000000000000000000000000000" // 56: v4
        "0000000000000000000000000000803f" // 72: q = (0,0,0,1)
        "0000000000000000" // 88: iv2
        "000000000000000000000000" // 96: iv3
        "00000000000000000000000000000000" // 108: col
        "00000000000000000000000000000000" // 124: ent
        "02000000" // 140: team = 2 (Blue)
        "0000000000000000" // 144: text
        "0000000000000000" // 152: items
        "\","
        "   \"fields\":["
        "     {\"name\":\"i\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":0},"
        "     {\"name\":\"u\",\"type\":\"uint\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":4,\"size\":4,\"element\":0,\"shape\":1},"
        "     {\"name\":\"l\",\"type\":\"long\",\"kind\":\"long\",\"dim\":1,\"ref\":-1,\"offset\":8,\"size\":8,\"element\":0,\"shape\":2},"
        "     {\"name\":\"f\",\"type\":\"float\",\"kind\":\"float\",\"dim\":1,\"ref\":-1,\"offset\":16,\"size\":4,\"element\":0,\"shape\":3},"
        "     {\"name\":\"d\",\"type\":\"double\",\"kind\":\"double\",\"dim\":1,\"ref\":-1,\"offset\":24,\"size\":8,\"element\":0,\"shape\":4},"
        "     {\"name\":\"flag\",\"type\":\"bool\",\"kind\":\"bool\",\"dim\":1,\"ref\":-1,\"offset\":32,\"size\":1,\"element\":0,\"shape\":5},"
        "     {\"name\":\"b\",\"type\":\"byte\",\"kind\":\"byte\",\"dim\":1,\"ref\":-1,\"offset\":33,\"size\":1,\"element\":0,\"shape\":6},"
        "     {\"name\":\"v2\",\"type\":\"float2\",\"kind\":\"float\",\"dim\":2,\"ref\":-1,\"offset\":36,\"size\":8,\"element\":0,\"shape\":7},"
        "     {\"name\":\"v3\",\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"ref\":-1,\"offset\":44,\"size\":12,\"element\":0,\"shape\":8},"
        "     {\"name\":\"v4\",\"type\":\"float4\",\"kind\":\"float\",\"dim\":4,\"ref\":-1,\"offset\":56,\"size\":16,\"element\":0,\"shape\":9},"
        "     {\"name\":\"q\",\"type\":\"quaternion\",\"kind\":\"plain\",\"dim\":1,\"ref\":-1,\"offset\":72,\"size\":16,\"element\":0,\"shape\":10},"
        "     {\"name\":\"iv2\",\"type\":\"int2\",\"kind\":\"int\",\"dim\":2,\"ref\":-1,\"offset\":88,\"size\":8,\"element\":0,\"shape\":11},"
        "     {\"name\":\"iv3\",\"type\":\"int3\",\"kind\":\"int\",\"dim\":3,\"ref\":-1,\"offset\":96,\"size\":12,\"element\":0,\"shape\":12},"
        "     {\"name\":\"col\",\"type\":\"Color\",\"kind\":\"plain\",\"dim\":1,\"ref\":-1,\"offset\":108,\"size\":16,\"element\":0,\"shape\":13},"
        "     {\"name\":\"ent\",\"type\":\"Entity\",\"kind\":\"entity\",\"dim\":1,\"ref\":-1,\"offset\":124,\"size\":16,\"element\":0,\"shape\":14},"
        "     {\"name\":\"team\",\"type\":\"Team\",\"kind\":\"enum\",\"dim\":1,\"ref\":0,\"offset\":140,\"size\":4,\"element\":0,\"shape\":15},"
        "     {\"name\":\"text\",\"type\":\"string\",\"kind\":\"text\",\"dim\":1,\"ref\":-1,\"offset\":144,\"size\":8,\"element\":0,\"shape\":16},"
        "     {\"name\":\"items\",\"type\":\"List<int>\",\"kind\":\"list\",\"dim\":1,\"ref\":-1,\"offset\":152,\"size\":8,\"element\":4,\"shape\":17}"
        "   ]}"
        "],"
        "\"shapes\":["
        "  {\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"uint\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"long\",\"kind\":\"long\",\"dim\":1,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"float\",\"kind\":\"float\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"double\",\"kind\":\"double\",\"dim\":1,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"bool\",\"kind\":\"bool\",\"dim\":0,\"size\":1,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"byte\",\"kind\":\"byte\",\"dim\":1,\"size\":1,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"float2\",\"kind\":\"float\",\"dim\":2,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"size\":12,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"float4\",\"kind\":\"float\",\"dim\":4,\"size\":16,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"quaternion\",\"kind\":\"quaternion\",\"dim\":0,\"size\":16,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"int2\",\"kind\":\"int\",\"dim\":2,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"int3\",\"kind\":\"int\",\"dim\":3,\"size\":12,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"Color\",\"kind\":\"color\",\"dim\":0,\"size\":16,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"Entity\",\"kind\":\"entity\",\"dim\":0,\"size\":16,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"Team\",\"kind\":\"enum\",\"dim\":0,\"size\":4,\"ref\":0,\"item\":-1},"
        "  {\"type\":\"string\",\"kind\":\"text\",\"dim\":0,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"List<int>\",\"kind\":\"list\",\"dim\":0,\"size\":8,\"ref\":-1,\"item\":0}"
        "],"
        "\"enums\":[{\"name\":\"Team\",\"size\":4,\"members\":[\"Red\",\"Blue\"],\"values\":[1,2]},"
        "{\"name\":\"Grip\",\"size\":1,\"members\":[\"Loose\"],\"values\":[0]}],"
        "\"components\":[],\"singletons\":[],"
        "\"commands\":[{\"name\":\"All\",\"type\":0}],\"events\":[],\"prefabs\":[],\"scenes\":[]"
        "}";

    char err[256] = {0};
    purr_view_schema *s = purr_view_schema_parse(schema_json, sizeof(schema_json) - 1u, err, sizeof err);
    PURR_REQUIRE(s != NULL);
    PURR_CHECK(s->hash == UINT64_C(0x0123456789ABCDEF));
    PURR_CHECK(s->types_hash == UINT64_C(0xFEDCBA9876543210));
    PURR_CHECK(strcmp(s->game, "Synth") == 0 && s->tick_rate == 60u);

    const purr_view_enum *team_enum = purr_view_schema_find_enum(s, "Team"), *grip = purr_view_schema_find_enum(s, "Grip");
    PURR_CHECK(team_enum && team_enum->size == 4u && grip && grip->size == 1u);
    PURR_REQUIRE(team_enum != NULL);
    int32_t ev = 0;
    PURR_CHECK(purr_view_enum_value(team_enum, "Blue", &ev) && ev == 2);
    PURR_CHECK(strcmp(purr_view_enum_name(team_enum, 1), "Red") == 0);
    PURR_CHECK(purr_view_enum_name(team_enum, 99) == NULL);

    // Build command leaving `i`, `f`, `flag`, `q` at defaults and setting the rest
    purr_view_command_builder b = {0};
    PURR_REQUIRE(purr_view_cmd_begin_named(&b, s, "All"));
    PURR_CHECK(purr_view_cmd_set_u32(&b, "u", 0xDEADBEEFu));
    PURR_CHECK(purr_view_cmd_set_i64(&b, "l", INT64_C(-1234567890123)));
    PURR_CHECK(purr_view_cmd_set_f64(&b, "d", 3.141592653589793));
    PURR_CHECK(purr_view_cmd_set_u8(&b, "b", 0xABu));
    PURR_CHECK(purr_view_cmd_set_float2(&b, "v2", (purr_float2){1.5f, -2.5f}));
    PURR_CHECK(purr_view_cmd_set_float3(&b, "v3", (purr_float3){3.0f, 4.0f, 5.0f}));
    PURR_CHECK(purr_view_cmd_set_float4(&b, "v4", (purr_float4){6.0f, 7.0f, 8.0f, 9.0f}));
    PURR_CHECK(purr_view_cmd_set_int2(&b, "iv2", (purr_int2){-1, 2}));
    PURR_CHECK(purr_view_cmd_set_int3(&b, "iv3", (purr_int3){3, -4, 5}));
    PURR_CHECK(purr_view_cmd_set_color(&b, "col", (purr_color){0.25f, 0.5f, 0.75f, 1.0f}));
    PURR_CHECK(purr_view_cmd_set_entity(&b, "ent", (purr_entity){42u, 99u}));
    PURR_CHECK(purr_view_cmd_set_enum_name(&b, "team", "Red"));
    PURR_CHECK(purr_view_cmd_set_cstr(&b, "text", "utf8-\xC3\xA9"));
    const int32_t list_data[2] = {7, 8};
    PURR_CHECK(purr_view_cmd_set_list(&b, "items", list_data, 2u, 4u));

    const uint8_t *out = NULL;
    uint32_t out_size = 0;
    PURR_REQUIRE(purr_view_cmd_finish(&b, &out, &out_size));
    PURR_REQUIRE(out_size > 160u);

    // Copy to an intentionally misaligned (+1) buffer to verify alignment-safe reads under UBSan!
    uint8_t *misaligned = (uint8_t *)malloc((size_t)out_size + 1u);
    PURR_REQUIRE(misaligned != NULL);
    memcpy(misaligned + 1u, out, out_size);
    const uint8_t *v = misaligned + 1u;

    int32_t ri = 0, rteam = 0;
    uint32_t ru = 0;
    int64_t rl = 0;
    float rf = 0.0f;
    double rd = 0.0;
    bool rflag = false;
    uint8_t rb = 0;
    purr_float2 rv2 = {0};
    purr_float3 rv3 = {0};
    purr_float4 rv4 = {0};
    purr_quaternion rq = {0};
    purr_int2 riv2 = {0};
    purr_int3 riv3 = {0};
    purr_color rcol = {0};
    purr_entity rent = {0};

    // Untouched fields keep defaults
    PURR_CHECK(purr_view_read_i32(v, 160u, 0u, &ri) && ri == 0x11223344);
    PURR_CHECK(purr_view_read_f32(v, 160u, 16u, &rf) && rf == 2.0f);
    PURR_CHECK(purr_view_read_bool(v, 160u, 32u, &rflag) && rflag == true);
    PURR_CHECK(purr_view_read_quaternion(v, 160u, 72u, &rq) && rq.value.x == 0.0f && rq.value.w == 1.0f);

    // Written fields match exactly
    PURR_CHECK(purr_view_read_u32(v, 160u, 4u, &ru) && ru == 0xDEADBEEFu);
    PURR_CHECK(purr_view_read_i64(v, 160u, 8u, &rl) && rl == INT64_C(-1234567890123));
    PURR_CHECK(purr_view_read_f64(v, 160u, 24u, &rd) && rd == 3.141592653589793);
    PURR_CHECK(purr_view_read_u8(v, 160u, 33u, &rb) && rb == 0xABu);
    PURR_CHECK(purr_view_read_float2(v, 160u, 36u, &rv2) && rv2.x == 1.5f && rv2.y == -2.5f);
    PURR_CHECK(purr_view_read_float3(v, 160u, 44u, &rv3) && rv3.x == 3.0f && rv3.y == 4.0f && rv3.z == 5.0f);
    PURR_CHECK(purr_view_read_float4(v, 160u, 56u, &rv4) && rv4.x == 6.0f && rv4.w == 9.0f);
    PURR_CHECK(purr_view_read_int2(v, 160u, 88u, &riv2) && riv2.x == -1 && riv2.y == 2);
    PURR_CHECK(purr_view_read_int3(v, 160u, 96u, &riv3) && riv3.x == 3 && riv3.y == -4 && riv3.z == 5);
    PURR_CHECK(purr_view_read_color(v, 160u, 108u, &rcol) && rcol.r == 0.25f && rcol.a == 1.0f);
    PURR_CHECK(purr_view_read_entity(v, 160u, 124u, &rent) && rent.birth == 42u && rent.lineage == 99u);
    PURR_CHECK(purr_view_read_i32(v, 160u, 140u, &rteam) && rteam == 1);

    // Check high 32 bits of 64-bit string & list handles are 0
    uint64_t h_text = 0, h_items = 0;
    PURR_CHECK(purr_view_read_u64(v, 160u, 144u, &h_text) && h_text == 1u);
    PURR_CHECK(purr_view_read_u64(v, 160u, 152u, &h_items) && h_items == 2u);

    free(misaligned);
    purr_view_cmd_free(&b);
    purr_view_schema_free(s);
}

// ---------------------------------------------------------------------------
// 5. Frame-to-frame entity & changed-row diff (spawn, gone, reorder, one in another's place,
//    string content diff, component add/modify/remove, hot-reload hash change)

PURR_TEST(embed_view_diff_entities_and_changed_rows)
{
    // Schema: type 0 = Pos { float3 p (12 bytes) }, type 1 = Tag { string name (8 bytes) }, type 2 = Cfg { int v (4 bytes) }
    static const char schema_json[] =
        "{"
        "\"abi\":2,\"hash\":\"0000000000001111\",\"typesHash\":\"0000000000001111\",\"game\":\"Diff\",\"tickRate\":30,"
        "\"types\":["
        "  {\"name\":\"Pos\",\"kind\":\"component\",\"size\":12,\"local\":-1,\"fields\":["
        "    {\"name\":\"p\",\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"ref\":-1,\"offset\":0,\"size\":12,\"element\":0,\"shape\":0}"
        "  ]},"
        "  {\"name\":\"Tag\",\"kind\":\"component\",\"size\":8,\"local\":-1,\"fields\":["
        "    {\"name\":\"name\",\"type\":\"string\",\"kind\":\"text\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":8,\"element\":0,\"shape\":1}"
        "  ]},"
        "  {\"name\":\"Cfg\",\"kind\":\"singleton\",\"size\":4,\"local\":-1,\"fields\":["
        "    {\"name\":\"v\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}"
        "  ]}"
        "],"
        "\"shapes\":["
        "  {\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"size\":12,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"string\",\"kind\":\"text\",\"dim\":0,\"size\":8,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1}"
        "],"
        "\"enums\":[],\"components\":[0,1],\"singletons\":[2],\"commands\":[],\"events\":[],\"prefabs\":[],\"scenes\":[]"
        "}";
    purr_view_schema *s = purr_view_schema_parse(schema_json, sizeof(schema_json) - 1u, NULL, 0);
    PURR_REQUIRE(s != NULL);

    purr_view_diff *diff = purr_view_diff_create(s);
    PURR_REQUIRE(diff != NULL);

    purr_packet raw = {0};
    purr_view_packet pkt;
    uint32_t *rows = NULL;
    uint8_t *vals = NULL;
    uint32_t count = 0;

    // --- Frame 1: Entities A(1,10), B(2,20), C(3,30 parent=A); Pos on A & B; Tag("alpha") on A; Cfg=7
    purr_packet_begin(&raw);
    uint8_t *ents = purr_packet_entity_rows(&raw, 3u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 1u, 10u, 3u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 2u, 20u, 0u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 2u * PURR_PACKET_ENTITY, 3u, 30u, 0u, PURR_PACKET_NONE, 0u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 2u, 12u, &rows);
    rows[0] = 0u;
    rows[1] = 1u;
    const purr_float3 pA = {1.0f, 2.0f, 3.0f}, pB1 = {4.0f, 5.0f, 6.0f};
    memcpy(vals, &pA, 12u);
    memcpy(vals + 12u, &pB1, 12u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, 1u, 8u, &rows);
    rows[0] = 0u;
    const uint64_t h1 = purr_packet_text(&raw, "alpha", 5u);
    memcpy(vals, &h1, 8u);
    vals = purr_packet_section(&raw, PURR_PACKET_SINGLETON, 2u, 1u, 4u, NULL);
    put_u32(vals, 7u);
    purr_packet_end(&raw, UINT64_C(0x1111), true, 1u, 1u, 0.5f, 3u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    const uint32_t *spawned = purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 3u && spawned[0] == 0u && spawned[1] == 1u && spawned[2] == 2u);
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 0u);
    const uint8_t *cfg_val = NULL;
    uint32_t cfg_sz = 0;
    PURR_CHECK(purr_view_diff_singleton_changed(diff, PURR_PACKET_SINGLETON, 2u, &cfg_val, &cfg_sz) && cfg_sz == 4u);

    purr_view_row_iter rit;
    purr_view_row_delta rd;
    uint32_t added = 0, modified = 0, removed = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 0u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        if (rd.change == PURR_VIEW_ROW_ADDED) added++;
        else if (rd.change == PURR_VIEW_ROW_MODIFIED) modified++;
        else if (rd.change == PURR_VIEW_ROW_REMOVED) removed++;
    }
    PURR_CHECK(added == 2u && modified == 0u && removed == 0u);

    // --- Frame 2: Same order, B's Pos modified, A's Tag gets handle 2 (after dummy handle 1) with SAME text "alpha", Cfg unchanged
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, 3u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 1u, 10u, 3u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 2u, 20u, 0u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 2u * PURR_PACKET_ENTITY, 3u, 30u, 0u, PURR_PACKET_NONE, 0u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 2u, 12u, &rows);
    rows[0] = 0u;
    rows[1] = 1u;
    const purr_float3 pB2 = {9.0f, 5.0f, 6.0f};
    memcpy(vals, &pA, 12u);
    memcpy(vals + 12u, &pB2, 12u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, 1u, 8u, &rows);
    rows[0] = 0u;
    (void)purr_packet_text(&raw, "dummy", 5u); // Shifts handle of "alpha" from 1 to 2!
    const uint64_t h2 = purr_packet_text(&raw, "alpha", 5u);
    PURR_CHECK(h2 == 2u);
    memcpy(vals, &h2, 8u);
    vals = purr_packet_section(&raw, PURR_PACKET_SINGLETON, 2u, 1u, 4u, NULL);
    put_u32(vals, 7u);
    purr_packet_end(&raw, UINT64_C(0x1111), true, 2u, 2u, 0.5f, 3u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    (void)purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 0u);
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 0u);
    PURR_CHECK(!purr_view_diff_singleton_changed(diff, PURR_PACKET_SINGLETON, 2u, &cfg_val, &cfg_sz));

    // Only B changed in Pos
    added = modified = removed = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 0u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        if (rd.change == PURR_VIEW_ROW_MODIFIED) {
            modified++;
            PURR_CHECK(rd.entity_row == 1u && rd.entity.birth == 2u && rd.prev_value != NULL && rd.value != NULL);
        } else {
            added++;
        }
    }
    PURR_CHECK(modified == 1u && added == 0u);

    // Tag("alpha") did NOT change despite handle moving 1 -> 2
    uint32_t tag_changes = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 1u);
    while (purr_view_diff_rows_next(&rit, &rd)) tag_changes++;
    PURR_CHECK(tag_changes == 0u);

    // --- Frame 3: Reorder [B(0), A(1), C(2), D(3)]; C reparented to B(0); B flags changed; B loses Pos;
    //              D gains Pos; A keeps Pos (unchanged!); A's Tag text changes to "beta" at handle 2 (same handle!)
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, 4u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 2u, 20u, 2u, PURR_PACKET_NONE, PURR_PACKET_NONE); // B: flags 0->2
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 1u, 10u, 3u, PURR_PACKET_NONE, PURR_PACKET_NONE); // A moved 0->1
    write_entity_row(ents + 2u * PURR_PACKET_ENTITY, 3u, 30u, 0u, PURR_PACKET_NONE, 0u);               // C parent now B(0)
    write_entity_row(ents + 3u * PURR_PACKET_ENTITY, 4u, 40u, 0u, PURR_PACKET_NONE, PURR_PACKET_NONE); // D spawned
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 2u, 12u, &rows);
    rows[0] = 1u; // A
    rows[1] = 3u; // D
    const purr_float3 pD = {7.0f, 8.0f, 9.0f};
    memcpy(vals, &pA, 12u);
    memcpy(vals + 12u, &pD, 12u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, 1u, 8u, &rows);
    rows[0] = 1u; // A
    (void)purr_packet_text(&raw, "dummy", 5u);
    const uint64_t h3 = purr_packet_text(&raw, "beta", 4u); // Same handle 2, different bytes!
    PURR_CHECK(h3 == 2u);
    memcpy(vals, &h3, 8u);
    vals = purr_packet_section(&raw, PURR_PACKET_SINGLETON, 2u, 1u, 4u, NULL);
    put_u32(vals, 8u); // Cfg changed 7 -> 8
    purr_packet_end(&raw, UINT64_C(0x1111), true, 3u, 3u, 0.5f, 4u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    spawned = purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 1u && spawned[0] == 3u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 1u, 10u, false) == 1u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 2u, 20u, false) == 0u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 99u, 99u, false) == PURR_PACKET_NONE);

    bool p_chg = false, f_chg = false;
    PURR_CHECK(purr_view_diff_entity_changed(diff, 0u, &p_chg, &f_chg) && !p_chg && f_chg); // B flags changed
    PURR_CHECK(!purr_view_diff_entity_changed(diff, 1u, &p_chg, &f_chg));                   // A unchanged
    PURR_CHECK(purr_view_diff_entity_changed(diff, 2u, &p_chg, &f_chg) && p_chg && !f_chg); // C reparented A->B
    PURR_CHECK(purr_view_diff_singleton_changed(diff, PURR_PACKET_SINGLETON, 2u, &cfg_val, &cfg_sz));

    // Pos diff: D ADDED, B REMOVED (entity_row == 0, still alive!), A skipped (unchanged despite reorder)
    added = modified = removed = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 0u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        if (rd.change == PURR_VIEW_ROW_ADDED) {
            added++;
            PURR_CHECK(rd.entity_row == 3u && rd.entity.birth == 4u);
        } else if (rd.change == PURR_VIEW_ROW_REMOVED) {
            removed++;
            PURR_CHECK(rd.entity_row == 0u && rd.entity.birth == 2u && rd.value == NULL && rd.prev_value != NULL);
        } else {
            modified++;
        }
    }
    PURR_CHECK(added == 1u && modified == 0u && removed == 1u);

    // Tag diff: A MODIFIED even though handle index stayed 2
    tag_changes = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 1u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        tag_changes++;
        PURR_CHECK(rd.change == PURR_VIEW_ROW_MODIFIED && rd.entity_row == 1u);
    }
    PURR_CHECK(tag_changes == 1u);

    // --- Frame 4: another entity in A's place, C disappears
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, 3u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 2u, 20u, 2u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 9u, 10u, 3u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 2u * PURR_PACKET_ENTITY, 4u, 40u, 0u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    purr_packet_end(&raw, UINT64_C(0x1111), true, 4u, 4u, 0.5f, 3u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    spawned = purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 1u && spawned[0] == 1u); // The one in its place
    const purr_view_entity *gone = purr_view_diff_gone(diff, &count);
    PURR_REQUIRE(count == 2u);
    PURR_CHECK((gone[0].birth == 1u && gone[1].birth == 3u) || (gone[1].birth == 1u && gone[0].birth == 3u));

    // --- Frame 5: Hot reload (game_hash changes 0x1111 -> 0x2222)
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, 1u);
    write_entity_row(ents, 2u, 20u, 2u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 1u, 12u, &rows);
    rows[0] = 0u;
    memcpy(vals, &pA, 12u);
    purr_packet_end(&raw, UINT64_C(0x2222), true, 5u, 5u, 0.0f, 1u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    spawned = purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 1u && spawned[0] == 0u);
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 3u); // All 3 from previous build retired

    // --- Frame 6: NULL update retires everything cleanly
    PURR_REQUIRE(purr_view_diff_update(diff, NULL));
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 1u);
    PURR_CHECK(purr_view_diff_packet(diff) == NULL);

    purr_packet_free(&raw);
    purr_view_diff_free(diff);
    purr_view_schema_free(s);
}

// ---------------------------------------------------------------------------
// 6. Malformed & truncated packets and schemas (memory safety contract)

PURR_TEST(embed_view_reference_bounds)
{
    // Include a tail after the vectorized part. NONE is legal only for parent links.
    const uint32_t count = 65u;
    purr_packet raw = {0};
    purr_packet_begin(&raw);
    uint8_t *entities = purr_packet_entity_rows(&raw, count);
    for (uint32_t i = 0; i < count; i++)
        write_entity_row(entities + i * PURR_PACKET_ENTITY, i + 1u, 1u, 0u, PURR_PACKET_NONE,
                         i == 0 ? PURR_PACKET_NONE : i - 1u);
    uint32_t *rows = NULL;
    (void)purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, count, 4u, &rows);
    for (uint32_t i = 0; i < count; i++) rows[i] = i;
    purr_packet_end(&raw, 1u, true, 1u, 1u, 0.0f, count);

    purr_view_packet pkt;
    char err[160];
    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));
    uint8_t *parents = raw.bytes + PURR_PACKET_HEADER + 24u;
    uint8_t *indices = raw.bytes + PURR_PACKET_HEADER + count * PURR_PACKET_ENTITY + PURR_PACKET_SECTION;
    for (uint32_t i = 0; i < count; i++) {
        put_u32(parents + i * PURR_PACKET_ENTITY, count);
        PURR_CHECK(!purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));
        put_u32(parents + i * PURR_PACKET_ENTITY, PURR_PACKET_NONE);
        put_u32(indices + i * 4u, PURR_PACKET_NONE);
        PURR_CHECK(!purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));
        put_u32(indices + i * 4u, i);
    }
    PURR_CHECK(purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));
    put_u32(indices + 64u * 4u, count);
    put_u32(indices + 32u * 4u, count);
    PURR_CHECK(!purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));
    PURR_CHECK(strstr(err, "section 0 row 32 references entity 65") != NULL);
    purr_packet_free(&raw);
}

PURR_TEST(embed_view_malformed_and_truncated_safety)
{
    purr_view_packet pkt;
    char err[256] = {0};

    // NULL / empty / short
    PURR_CHECK(!purr_view_packet_open(&pkt, NULL, 0u, err, sizeof err));
    uint8_t tiny[47] = {0};
    PURR_CHECK(!purr_view_packet_open(&pkt, tiny, sizeof tiny, err, sizeof err));

    // Build a valid baseline packet with entities, component, singleton, STRINGS, and EVENTS
    purr_packet raw = {0};
    purr_packet_begin(&raw);
    uint8_t *ents = purr_packet_entity_rows(&raw, 2u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 1u, 2u, 1u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 3u, 4u, 0u, PURR_PACKET_NONE, 0u);
    uint32_t *rows = NULL;
    uint8_t *vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 1u, 8u, &rows);
    rows[0] = 1u;
    const uint64_t h = purr_packet_text(&raw, "safe", 4u);
    memcpy(vals, &h, 8u);
    vals = purr_packet_section(&raw, PURR_PACKET_SINGLETON, 1u, 1u, 4u, NULL);
    put_u32(vals, 123u);
    // Add an EVENTS section with 1 record (48 bytes = 40 header + 8 payload)
    uint8_t *ev = purr_packet_section(&raw, PURR_PACKET_EVENTS, 0u, 1u, 0u, NULL);
    // Re-grow for EVENTS properly by writing header + 48 bytes
    (void)ev;
    // Build a second clean packet with an EVENTS section of 48 bytes
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, 2u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 1u, 2u, 1u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 3u, 4u, 0u, PURR_PACKET_NONE, 0u);
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, 1u, 8u, &rows);
    rows[0] = 1u;
    const uint64_t h_safe = purr_packet_text(&raw, "safe", 4u);
    memcpy(vals, &h_safe, 8u);
    uint8_t *ev_hdr = purr_packet_grow(&raw, PURR_PACKET_SECTION + 48u, true);
    put_u32(ev_hdr, PURR_PACKET_EVENTS);
    put_u32(ev_hdr + 8u, 1u);   // count
    put_u32(ev_hdr + 16u, 48u); // bytes
    raw.sections++;
    uint8_t *ev_rec = ev_hdr + PURR_PACKET_SECTION;
    put_u32(ev_rec, 48u);       // record size
    put_u32(ev_rec + 4u, 5u);   // type
    put_u32(ev_rec + 8u, 1u);   // flags
    put_u32(ev_rec + 12u, 10u); // tick
    put_u64(ev_rec + 16u, 1u);  // target birth
    put_u64(ev_rec + 24u, 2u);  // target lineage
    put_u32(ev_rec + 32u, 0u);  // target row
    purr_packet_end(&raw, UINT64_C(0xABCD), true, 10u, 9u, 0.25f, 2u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, err, sizeof err));

    // Every single prefix truncation must fail cleanly with no OOB read
    purr_view_packet bad_pkt;
    for (uint32_t len = 0u; len < raw.size; len++) {
        PURR_CHECK(!purr_view_packet_open(&bad_pkt, raw.bytes, len, NULL, 0));
    }

    // Mutated copies testing individual validation checks
    uint8_t *bad = (uint8_t *)malloc(raw.size);
    PURR_REQUIRE(bad != NULL);

    // Bad magic
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad, 0x12345678u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Bad version
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + 4u, PURR_PACKET_VERSION + 1u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Declared size smaller than header
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + 16u, 16u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Declared size larger than buffer
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + 16u, raw.size + 8u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Overflowing entity_count
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + 36u, 0x20000000u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Out-of-bounds entity parent
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + PURR_PACKET_HEADER + 24u, 99u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Out-of-bounds component entity row index
    const uint32_t comp_sec = PURR_PACKET_HEADER + 2u * PURR_PACKET_ENTITY;
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + comp_sec + PURR_PACKET_SECTION, 2u); // >= entity_count (2)
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Overflowing component stride
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + comp_sec + 12u, 0xFFFFFFFFu);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Corrupt EVENTS record size (smaller than 40, unaligned, and larger than section)
    const uint32_t ev_sec_at = (uint32_t)(ev_hdr - raw.bytes);
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + ev_sec_at + PURR_PACKET_SECTION, 32u); // < 40
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + ev_sec_at + PURR_PACKET_SECTION, 44u); // not multiple of 8
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + ev_sec_at + PURR_PACKET_SECTION + 32u, 7u); // target_row >= entity_count
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Corrupt STRINGS entry length past section end
    const uint32_t str_body = pkt.strings_body;
    memcpy(bad, raw.bytes, raw.size);
    put_u32(bad + str_body + 4u, 9999u);
    PURR_CHECK(!purr_view_packet_open(&bad_pkt, bad, raw.size, err, sizeof err));

    // Bounds checks on value readers & string/list helpers
    int32_t dummy_i32 = 0;
    const uint8_t handle_one[4] = {1, 0, 0, 0};
    PURR_CHECK(!purr_view_read_i32(handle_one, 4u, 1u, &dummy_i32));
    PURR_CHECK(!purr_view_read_i32(handle_one, 4u, UINT32_MAX - 1u, &dummy_i32));
    purr_view_bytes sb = {0};
    PURR_CHECK(purr_view_packet_string_entry(&pkt, 0u, &sb) && sb.data == NULL && sb.size == 0u);
    PURR_CHECK(!purr_view_packet_string_entry(&pkt, 99u, &sb));
    purr_view_list bl = {0};
    PURR_CHECK(!purr_view_read_list(&pkt, handle_one, 4u, 0u, 0u, &bl)); // element_size == 0
    PURR_CHECK(!purr_view_read_list(&pkt, handle_one, 4u, 0u, 3u, &bl)); // "safe" (4 bytes) % 3 != 0
    PURR_CHECK(purr_view_read_list(&pkt, handle_one, 4u, 0u, 2u, &bl) && bl.count == 2u);

    // Malformed schemas
    PURR_CHECK(purr_view_schema_parse(NULL, 0u, err, sizeof err) == NULL);
    PURR_CHECK(purr_view_schema_parse("[]", 2u, err, sizeof err) == NULL);
    PURR_CHECK(purr_view_schema_parse("{\"abi\":99,\"types\":[]}", 21u, err, sizeof err) == NULL);
    // Field offset+size exceeds type size (with uint32 overflow)
    static const char oob_field[] =
        "{\"abi\":2,\"types\":[{\"name\":\"Bad\",\"kind\":\"struct\",\"size\":8,\"fields\":["
        "{\"name\":\"x\",\"type\":\"int\",\"kind\":\"int\",\"offset\":4294967290,\"size\":16,\"shape\":0}]}],\"shapes\":["
        "  {\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1}"
        "]}";
    PURR_CHECK(purr_view_schema_parse(oob_field, sizeof(oob_field) - 1u, err, sizeof err) == NULL);
    // Bad defaults hex length
    static const char bad_def[] =
        "{\"abi\":2,\"types\":[{\"name\":\"Bad\",\"kind\":\"component\",\"size\":4,\"defaults\":\"00ff\",\"fields\":[]}]}";
    PURR_CHECK(purr_view_schema_parse(bad_def, sizeof(bad_def) - 1u, err, sizeof err) == NULL);
    // Out-of-range command type
    static const char bad_cmd[] =
        "{\"abi\":2,\"types\":[],\"commands\":[{\"name\":\"C\",\"type\":5}]}";
    PURR_CHECK(purr_view_schema_parse(bad_cmd, sizeof(bad_cmd) - 1u, err, sizeof err) == NULL);
    // Enum members/values length mismatch
    static const char bad_enum[] =
        "{\"abi\":2,\"types\":[],\"enums\":[{\"name\":\"E\",\"members\":[\"A\",\"B\"],\"values\":[1]}]}";
    PURR_CHECK(purr_view_schema_parse(bad_enum, sizeof(bad_enum) - 1u, err, sizeof err) == NULL);

    free(bad);
    purr_packet_free(&raw);
}

// ---------------------------------------------------------------------------
// 7. Stable entity table fast path (identity row mapping, cached entity map reuse,
//    unchanged section skip, transition to flag/parent change, reorder, and churn)

// An entity of a made up packet: its key, and the value it has of the one component.
typedef struct made_entity {
    uint64_t birth;
    bool local;
    bool has;
    uint32_t value;
} made_entity;

static uint32_t next_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static bool same_made(const made_entity *a, const made_entity *b)
{
    return a->birth == b->birth && a->local == b->local;
}

// Entities that come, leave, move and come back in random places, with a component some gain and lose: what the
// differ finds beside what every row compared with every other says.
PURR_TEST(embed_view_diff_finds_what_a_walk_finds)
{
    enum { MOST = 96, FRAMES = 600 };
    static made_entity was[MOST], now[MOST];
    uint32_t was_count = 0, now_count = 0, random = 0x9E3779B9u;
    uint64_t next_birth = 1;
    purr_view_diff *diff = purr_view_diff_create(NULL);
    PURR_REQUIRE(diff != NULL);
    purr_packet raw = {0};
    for (uint32_t frame = 0; frame < FRAMES; frame++) {
        memcpy(now, was, sizeof now);
        now_count = was_count;
        const uint32_t changes = frame % 7u == 0u ? 40u : next_random(&random) % 4u;
        for (uint32_t c = 0; c < changes; c++) {
            const uint32_t kind = next_random(&random) % 6u;
            const uint32_t at = now_count ? next_random(&random) % now_count : 0u;
            if (kind <= 1u && now_count < MOST) { // One comes, sometimes one that was there before, as a rollback has it
                uint64_t birth = next_random(&random) % 8u ? next_birth++ : 1u + next_random(&random) % next_birth;
                for (uint32_t i = 0; i < now_count; i++) if (now[i].birth == birth) birth = next_birth++;
                if (birth == next_birth) next_birth++;
                memmove(&now[at + 1u], &now[at], (size_t)(now_count - at) * sizeof *now);
                now[at] = (made_entity){birth, next_random(&random) % 5u == 0u, next_random(&random) % 4u != 0u, frame};
                now_count++;
            } else if (kind == 2u && now_count) { // One leaves
                memmove(&now[at], &now[at + 1u], (size_t)(now_count - at - 1u) * sizeof *now);
                now_count--;
            } else if (kind == 3u && now_count) { // One moves to another place, as a changed archetype does
                const made_entity e = now[at];
                const uint32_t to = next_random(&random) % now_count;
                memmove(&now[at], &now[at + 1u], (size_t)(now_count - at - 1u) * sizeof *now);
                memmove(&now[to + 1u], &now[to], (size_t)(now_count - 1u - to) * sizeof *now);
                now[to] = e;
            } else if (kind == 4u && now_count) { // One gains or loses its component
                now[at].has = !now[at].has;
            } else if (now_count) {
                now[at].value++;
            }
        }

        purr_packet_begin(&raw);
        uint8_t *ents = purr_packet_entity_rows(&raw, now_count);
        uint32_t has = 0;
        for (uint32_t i = 0; i < now_count; i++) {
            write_entity_row(ents + (size_t)i * PURR_PACKET_ENTITY, now[i].birth, 7u,
                             now[i].local ? PURR_VIEW_ENTITY_LOCAL : 0u, PURR_PACKET_NONE, PURR_PACKET_NONE);
            has += now[i].has;
        }
        uint32_t *rows = NULL;
        uint8_t *vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, has, 4u, &rows);
        for (uint32_t i = 0, r = 0; i < now_count; i++) {
            if (!now[i].has) continue;
            rows[r] = i;
            put_u32(vals + (size_t)r++ * 4u, now[i].value);
        }
        purr_packet_end(&raw, UINT64_C(0x3333), true, frame + 1u, frame + 1u, 0.0f, now_count);
        purr_view_packet pkt;
        PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
        PURR_REQUIRE(purr_view_diff_update(diff, &pkt));

        uint32_t came = 0, left = 0, count = 0;
        for (uint32_t i = 0; i < now_count; i++) {
            uint32_t prev = PURR_PACKET_NONE;
            for (uint32_t p = 0; p < was_count && prev == PURR_PACKET_NONE; p++) {
                if (same_made(&now[i], &was[p])) prev = p;
            }
            PURR_CHECK(purr_view_diff_prev_row(diff, i) == prev);
            const uint32_t *spawned = purr_view_diff_spawned(diff, &count);
            if (prev == PURR_PACKET_NONE) {
                PURR_REQUIRE(came < count);
                PURR_CHECK(spawned[came++] == i);
            }
        }
        (void)purr_view_diff_spawned(diff, &count);
        PURR_CHECK(count == came);
        const purr_view_entity *gone = purr_view_diff_gone(diff, &count);
        for (uint32_t p = 0; p < was_count; p++) {
            bool there = false;
            for (uint32_t i = 0; i < now_count && !there; i++) there = same_made(&now[i], &was[p]);
            if (there) continue;
            PURR_REQUIRE(left < count);
            PURR_CHECK(gone[left].birth == was[p].birth);
            left++;
        }
        PURR_CHECK(count == left);

        // The component's rows: each that is new, other than it was, or gone, once, in order
        purr_view_row_iter it;
        purr_view_row_delta d;
        purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, 0u);
        for (uint32_t i = 0; i < now_count; i++) {
            const uint32_t prev = purr_view_diff_prev_row(diff, i);
            const bool had = prev != PURR_PACKET_NONE && was[prev].has;
            if (!now[i].has || (had && was[prev].value == now[i].value)) continue;
            PURR_REQUIRE(purr_view_diff_rows_next(&it, &d));
            PURR_CHECK(d.entity_row == i && d.change == (had ? PURR_VIEW_ROW_MODIFIED : PURR_VIEW_ROW_ADDED));
            PURR_CHECK(memcmp(d.value, &now[i].value, 4u) == 0);
            PURR_CHECK(!had || memcmp(d.prev_value, &was[prev].value, 4u) == 0);
        }
        for (uint32_t p = 0; p < was_count; p++) {
            if (!was[p].has) continue;
            bool still = false;
            for (uint32_t i = 0; i < now_count && !still; i++) still = same_made(&now[i], &was[p]) && now[i].has;
            if (still) continue;
            PURR_REQUIRE(purr_view_diff_rows_next(&it, &d));
            PURR_CHECK(d.change == PURR_VIEW_ROW_REMOVED && d.prev_entity_row == p);
        }
        PURR_CHECK(!purr_view_diff_rows_next(&it, &d));

        memcpy(was, now, sizeof was);
        was_count = now_count;
    }
    purr_packet_free(&raw);
    purr_view_diff_free(diff);
}

PURR_TEST(embed_view_diff_stable_entity_table_and_transitions)
{
    static const char schema_json[] =
        "{"
        "\"abi\":2,\"hash\":\"0000000000003333\",\"typesHash\":\"0000000000003333\",\"game\":\"Stable\",\"tickRate\":60,"
        "\"types\":["
        "  {\"name\":\"Pos\",\"kind\":\"component\",\"size\":12,\"local\":-1,\"fields\":["
        "    {\"name\":\"p\",\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"ref\":-1,\"offset\":0,\"size\":12,\"element\":0,\"shape\":0}"
        "  ]},"
        "  {\"name\":\"Mark\",\"kind\":\"component\",\"size\":4,\"local\":-1,\"fields\":["
        "    {\"name\":\"id\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":1}"
        "  ]}"
        "],"
        "\"shapes\":["
        "  {\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"size\":12,\"ref\":-1,\"item\":-1},"
        "  {\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"ref\":-1,\"item\":-1}"
        "],"
        "\"enums\":[],\"components\":[0,1],\"singletons\":[],\"commands\":[],\"events\":[],\"prefabs\":[],\"scenes\":[]"
        "}";
    purr_view_schema *s = purr_view_schema_parse(schema_json, sizeof(schema_json) - 1u, NULL, 0);
    PURR_REQUIRE(s != NULL);
    purr_view_diff *diff = purr_view_diff_create(s);
    PURR_REQUIRE(diff != NULL);

    const uint32_t n = 64u;
    purr_packet raw = {0};
    purr_view_packet pkt;
    uint32_t *rows = NULL;
    uint8_t *vals = NULL;
    uint32_t count = 0;

    // Frame 1: 64 entities with Pos & Mark (Mark will stay unchanged on frame 2; only entity 37 Pos moves).
    purr_packet_begin(&raw);
    uint8_t *ents = purr_packet_entity_rows(&raw, n);
    for (uint32_t i = 0; i < n; i++) {
        write_entity_row(ents + (size_t)i * PURR_PACKET_ENTITY, 100u + i, 7u, i == 0 ? 1u : 0u, PURR_PACKET_NONE,
                         i == 5 ? 0u : PURR_PACKET_NONE);
    }
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, n, 12u, &rows);
    for (uint32_t i = 0; i < n; i++) {
        rows[i] = i;
        const purr_float3 p = {(float)i, 0.0f, 0.0f};
        memcpy(vals + (size_t)i * 12u, &p, 12u);
    }
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, n, 4u, &rows);
    for (uint32_t i = 0; i < n; i++) {
        rows[i] = i;
        put_u32(vals + (size_t)i * 4u, i * 10u);
    }
    purr_packet_end(&raw, UINT64_C(0x3333), true, 1u, 1u, 0.0f, n);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    // Warm curr_ent_map on frame 1 so we verify its reuse across stable frames.
    PURR_CHECK(purr_view_diff_find_entity(diff, 137u, 7u, false) == 37u);
    PURR_CHECK(purr_view_diff_prev_row(diff, 37u) == PURR_PACKET_NONE);

    // Frame 2: Byte-identical entity table, Mark byte-identical, only entity 37 Pos modified.
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, n);
    for (uint32_t i = 0; i < n; i++) {
        write_entity_row(ents + (size_t)i * PURR_PACKET_ENTITY, 100u + i, 7u, i == 0 ? 1u : 0u, PURR_PACKET_NONE,
                         i == 5 ? 0u : PURR_PACKET_NONE);
    }
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, n, 12u, &rows);
    for (uint32_t i = 0; i < n; i++) {
        rows[i] = i;
        const purr_float3 p = {(float)i, i == 37u ? 9.0f : 0.0f, 0.0f};
        memcpy(vals + (size_t)i * 12u, &p, 12u);
    }
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, n, 4u, &rows);
    for (uint32_t i = 0; i < n; i++) {
        rows[i] = i;
        put_u32(vals + (size_t)i * 4u, i * 10u);
    }
    purr_packet_end(&raw, UINT64_C(0x3333), true, 2u, 2u, 0.0f, n);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    (void)purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 0u);
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 0u);
    PURR_CHECK(purr_view_diff_prev_row(diff, 0u) == 0u);
    PURR_CHECK(purr_view_diff_prev_row(diff, 37u) == 37u);
    PURR_CHECK(purr_view_diff_prev_row(diff, n) == PURR_PACKET_NONE);
    PURR_CHECK(purr_view_diff_find_entity(diff, 137u, 7u, false) == 37u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 100u, 7u, false) == 0u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 999u, 7u, false) == PURR_PACKET_NONE);

    bool p_chg = true, f_chg = true;
    PURR_CHECK(!purr_view_diff_entity_changed(diff, 5u, &p_chg, &f_chg) && !p_chg && !f_chg);

    purr_view_row_iter rit;
    purr_view_row_delta rd;
    uint32_t pos_mod = 0, pos_other = 0, mark_chg = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 0u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        if (rd.change == PURR_VIEW_ROW_MODIFIED && rd.entity_row == 37u && rd.prev_entity_row == 37u) pos_mod++;
        else pos_other++;
    }
    PURR_CHECK(pos_mod == 1u && pos_other == 0u);

    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 1u);
    PURR_CHECK(rit.has_curr && rit.has_prev && rit.curr_sec.count == n);
    while (purr_view_diff_rows_next(&rit, &rd)) mark_chg++;
    PURR_CHECK(mark_chg == 0u);

    // Frame 3: Same entity identities and order, but entity 5 reparented (0 -> 1) and entity 0 flags changed (1 -> 3).
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, n);
    for (uint32_t i = 0; i < n; i++) {
        write_entity_row(ents + (size_t)i * PURR_PACKET_ENTITY, 100u + i, 7u, i == 0 ? 3u : 0u, PURR_PACKET_NONE,
                         i == 5 ? 1u : PURR_PACKET_NONE);
    }
    vals = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 1u, n - 1u, 4u, &rows);
    uint32_t wi = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (i == 10u) continue; // Remove Mark from entity 10 while keeping entity 10 alive!
        rows[wi] = i;
        put_u32(vals + (size_t)wi * 4u, i * 10u);
        wi++;
    }
    purr_packet_end(&raw, UINT64_C(0x3333), true, 3u, 3u, 0.0f, n);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    (void)purr_view_diff_spawned(diff, &count);
    PURR_CHECK(count == 0u);
    (void)purr_view_diff_gone(diff, &count);
    PURR_CHECK(count == 0u);
    PURR_CHECK(purr_view_diff_entity_changed(diff, 0u, &p_chg, &f_chg) && !p_chg && f_chg);
    PURR_CHECK(purr_view_diff_entity_changed(diff, 5u, &p_chg, &f_chg) && p_chg && !f_chg);
    PURR_CHECK(!purr_view_diff_entity_changed(diff, 6u, &p_chg, &f_chg) && !p_chg && !f_chg);
    PURR_CHECK(purr_view_diff_find_entity(diff, 110u, 7u, false) == 10u);

    uint32_t mark_rem = 0, mark_other = 0;
    purr_view_diff_rows_begin(&rit, diff, PURR_PACKET_COMPONENT, 1u);
    while (purr_view_diff_rows_next(&rit, &rd)) {
        if (rd.change == PURR_VIEW_ROW_REMOVED && rd.entity_row == 10u && rd.prev_entity_row == 10u) mark_rem++;
        else mark_other++;
    }
    PURR_CHECK(mark_rem == 1u && mark_other == 0u);

    // Frame 4: Swap rows 0 and 1, drop row 63 -> must invalidate cached curr_ent_map and report gone/reordered properly.
    purr_packet_begin(&raw);
    ents = purr_packet_entity_rows(&raw, n - 1u);
    write_entity_row(ents + 0u * PURR_PACKET_ENTITY, 101u, 7u, 0u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    write_entity_row(ents + 1u * PURR_PACKET_ENTITY, 100u, 7u, 3u, PURR_PACKET_NONE, PURR_PACKET_NONE);
    for (uint32_t i = 2u; i < n - 1u; i++) {
        write_entity_row(ents + (size_t)i * PURR_PACKET_ENTITY, 100u + i, 7u, 0u, PURR_PACKET_NONE,
                         i == 5 ? 0u : PURR_PACKET_NONE); // Entity 5 still parented to 101 (now row 0)
    }
    purr_packet_end(&raw, UINT64_C(0x3333), true, 4u, 4u, 0.0f, n - 1u);

    PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
    PURR_CHECK(purr_view_diff_find_entity(diff, 101u, 7u, false) == 0u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 100u, 7u, false) == 1u);
    PURR_CHECK(purr_view_diff_find_entity(diff, 163u, 7u, false) == PURR_PACKET_NONE);
    PURR_CHECK(purr_view_diff_prev_row(diff, 0u) == 1u && purr_view_diff_prev_row(diff, 1u) == 0u);
    PURR_CHECK(!purr_view_diff_entity_changed(diff, 5u, &p_chg, &f_chg) && !p_chg && !f_chg);
    const purr_view_entity *gone = purr_view_diff_gone(diff, &count);
    PURR_REQUIRE(count == 1u);
    PURR_CHECK(gone[0].birth == 163u);

    // Reuse both section tables across a reset. A section from the old world must stay gone.
    for (uint32_t type = 0; type < 2; type++) {
        purr_view_diff_reset(diff);
        purr_packet_begin(&raw);
        vals = purr_packet_section(&raw, PURR_PACKET_SINGLETON, type, 1u, 4u, NULL);
        put_u32(vals, type);
        purr_packet_end(&raw, UINT64_C(0x3333), true, 1u, 1u, 0.0f, 0u);
        PURR_REQUIRE(purr_view_packet_open(&pkt, raw.bytes, raw.size, NULL, 0));
        for (int j = 0; j < 2; j++) {
            purr_view_section sec;
            PURR_REQUIRE(purr_view_diff_update(diff, &pkt));
            PURR_CHECK(purr_view_diff_section(diff, PURR_PACKET_SINGLETON, type, &sec));
            PURR_CHECK(!purr_view_diff_section(diff, PURR_PACKET_SINGLETON, type ^ 1u, &sec));
        }
    }

    purr_packet_free(&raw);
    purr_view_diff_free(diff);
    purr_view_schema_free(s);
}
