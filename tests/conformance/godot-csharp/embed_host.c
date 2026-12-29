// Native embed conformance host for Godot 4 .NET (C#) lowered games (C01-C04, C07-C09, C11).
// Loads a game DLL compiled by `purr unity` via purr_embed_create(.library_dir = ...) and drives it
// through purr/embed.h + purr/embed_view.h (the exact C runtime wrapped by godot/extension/purr_godot.c).
//
// Usage:
//   purr_godot_csharp_embed_host --scenario <C01|C02|C03|C04|C07_host|C07_join|C08|C09|C11>
//                                --library-dir <dir> [--relay <ws://...>] [--room <code>]

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "purr/devices.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/math.h"

static void sleep_ms(uint32_t ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    const struct timespec t = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    nanosleep(&t, NULL);
#endif
}

static uint64_t now_us(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)(ts.tv_nsec / 1000l);
}

static int fail_msg(const char *scenario, const char *msg)
{
    fprintf(stderr, "FAIL [%s]: %s\n", scenario, msg);
    return 1;
}

static void drain_logs(purr_embed *e)
{
    for (purr_embed_said line; purr_embed_log_next(e, &line);) {
        if (line.weight == PURR_EMBED_ERROR) fprintf(stderr, "[embed log %u] %s\n", line.kind, line.text);
    }
}

static bool open_pkt(purr_embed *e, purr_view_packet *pkt)
{
    uint32_t sz = 0;
    const uint8_t *raw = purr_embed_view(e, &sz);
    if (!raw || sz == 0u) return false;
    return purr_view_packet_open(pkt, raw, sz, NULL, 0u);
}

static bool str_ends_with(const char *s, const char *suffix)
{
    if (!s || !suffix) return false;
    size_t sl = strlen(s), xl = strlen(suffix);
    return sl >= xl && strcmp(s + sl - xl, suffix) == 0;
}

static const purr_view_type *find_command_like(const purr_view_schema *s, const char *short_name)
{
    const purr_view_type *exact = purr_view_schema_find_command(s, short_name);
    if (exact) return exact;
    char suff[128];
    snprintf(suff, sizeof suff, "_%s", short_name);
    for (uint32_t i = 0; i < s->command_count; i++) {
        if (str_ends_with(s->commands[i].name, suff)) {
            return purr_view_schema_type(s, s->commands[i].type_id);
        }
    }
    return NULL;
}

static const purr_view_type *find_type_like(const purr_view_schema *s, const char *name, purr_view_type_kind kind)
{
    const purr_view_type *t = purr_view_schema_find_type_kind(s, name, kind);
    if (t) return t;
    for (uint32_t i = 0; i < s->type_count; i++) {
        if (s->types[i].kind == kind && str_ends_with(s->types[i].name, name)) return &s->types[i];
    }
    return NULL;
}

static const purr_view_field *find_field_ci(const purr_view_type *t, const char *name, uint32_t *out_idx)
{
    const purr_view_field *f = purr_view_type_find_field(t, name, out_idx);
    if (f) return f;
    // Try lowercase/uppercase first char
    char alt[128];
    snprintf(alt, sizeof alt, "%s", name);
    if (alt[0] >= 'A' && alt[0] <= 'Z') alt[0] = (char)(alt[0] - 'A' + 'a');
    else if (alt[0] >= 'a' && alt[0] <= 'z') alt[0] = (char)(alt[0] - 'a' + 'A');
    return purr_view_type_find_field(t, alt, out_idx);
}

static bool get_first_row(const purr_view_packet *pkt, const purr_view_type *t, uint32_t *out_row,
                          const uint8_t **out_val, uint32_t *out_size)
{
    purr_view_section sec;
    if (!t || !purr_view_packet_component(pkt, t->id, &sec) || sec.count == 0u) return false;
    uint32_t row = 0u;
    const uint8_t *val = NULL;
    if (!purr_view_section_row(&sec, 0u, &row, &val) || !val) return false;
    if (out_row) *out_row = row;
    if (out_val) *out_val = val;
    if (out_size) *out_size = sec.stride;
    return true;
}

static bool get_row_for_entity(const purr_view_packet *pkt, const purr_view_type *t, uint32_t entity_row,
                               const uint8_t **out_val, uint32_t *out_size)
{
    purr_view_section sec;
    if (!t || !purr_view_packet_component(pkt, t->id, &sec)) return false;
    const uint8_t *v = purr_view_section_value_for_entity(&sec, entity_row);
    if (!v) return false;
    if (out_val) *out_val = v;
    if (out_size) *out_size = sec.stride;
    return true;
}

static bool get_singleton_val(const purr_view_packet *pkt, const purr_view_type *t,
                              const uint8_t **out_val, uint32_t *out_size)
{
    purr_view_section sec;
    if (!t || !purr_view_packet_singleton(pkt, t->id, &sec)) return false;
    uint32_t sz = 0u;
    const uint8_t *v = purr_view_section_singleton_value(&sec, &sz);
    if (!v) return false;
    if (out_val) *out_val = v;
    if (out_size) *out_size = sz;
    return true;
}

static bool read_i32(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, int32_t *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_i32(v, sz, f->offset, out);
}

static bool read_u64(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, uint64_t *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_u64(v, sz, f->offset, out);
}

static bool read_f32(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, float *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_f32(v, sz, f->offset, out);
}

static bool read_bool(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, bool *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_bool(v, sz, f->offset, out);
}

static bool read_f3(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, purr_float3 *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_float3(v, sz, f->offset, out);
}

static bool read_f2(const purr_view_type *t, const uint8_t *v, uint32_t sz, const char *name, purr_float2 *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_float2(v, sz, f->offset, out);
}

static bool read_str(const purr_view_packet *pkt, const purr_view_type *t, const uint8_t *v, uint32_t sz,
                     const char *name, purr_view_str *out)
{
    const purr_view_field *f = find_field_ci(t, name, NULL);
    return f && purr_view_read_field_string(pkt, v, sz, f, out);
}

static void set_key(purr_embed_input *in, size_t button_offset)
{
    uint32_t idx = (uint32_t)(button_offset / sizeof(purr_button));
    if (idx < 128u) in->keys[idx / 8u] |= (uint8_t)(1u << (idx % 8u));
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va > vb) - (va < vb);
}

// ---------------------------------------------------------------------------
// C01_lifecycle: EarlySpawned before Spawned, per-tick advance, blended Transform, destroy cleanup

static int run_c01(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *runner_t = purr_view_schema_find_type(s, "C01Runner");
    const purr_view_type *xform_t = purr_view_schema_find_type(s, "Transform");
    if (!runner_t || !xform_t) return fail_msg("C01", "missing C01Runner or Transform in schema");

    purr_view_diff *diff = purr_view_diff_create(s);
    int32_t order_log = 0, max_ticks = 0;
    uint32_t last_tick = 0;
    float last_alpha = -1.0f, last_x = 0.0f;
    int blended_frames = 0;
    bool saw_spawned = false, saw_destroyed = false;

    // Step at 240Hz (4 frames per 60Hz tick) so fractional alpha interpolation is observed
    for (int f = 0; f < 300; f++) {
        purr_embed_frame(e, 1.0f / 240.0f, NULL, 800.0f, 600.0f);
        drain_logs(e);
        purr_view_packet pkt;
        if (!open_pkt(e, &pkt) || !pkt.in_match) continue;
        purr_view_diff_update(diff, &pkt);

        uint32_t row = 0, vsz = 0;
        const uint8_t *val = NULL;
        if (get_first_row(&pkt, runner_t, &row, &val, &vsz)) {
            saw_spawned = true;
            read_i32(runner_t, val, vsz, "OrderLog", &order_log);
            int32_t ticks = 0;
            if (read_i32(runner_t, val, vsz, "Ticks", &ticks) && ticks > max_ticks) max_ticks = ticks;

            const uint8_t *xval = NULL;
            uint32_t xsz = 0;
            purr_float3 pos = {0};
            if (get_row_for_entity(&pkt, xform_t, row, &xval, &xsz) && read_f3(xform_t, xval, xsz, "localPosition", &pos)) {
                if (pkt.tick == last_tick && pkt.tick > 2u && fabsf(pkt.alpha - last_alpha) > 0.01f) {
                    if (fabsf(pos.x - last_x) > 0.001f) blended_frames++;
                }
                last_tick = pkt.tick;
                last_alpha = pkt.alpha;
                last_x = pos.x;
            }
        } else if (saw_spawned) {
            uint32_t gone_count = 0;
            (void)purr_view_diff_gone(diff, &gone_count);
            saw_destroyed = true;
            break;
        }
    }
    purr_view_diff_free(diff);

    if (!saw_spawned) return fail_msg("C01", "C01Runner never spawned");
    if (order_log != 12) {
        char buf[128];
        snprintf(buf, sizeof buf, "expected OrderLog==12 (EarlySpawned before Spawned), got %d", order_log);
        return fail_msg("C01", buf);
    }
    if (max_ticks < 30) return fail_msg("C01", "C01Runner did not advance ticks");
    if (blended_frames < 5) {
        char buf[128];
        snprintf(buf, sizeof buf, "Transform did not blend between ticks (blended_frames=%d)", blended_frames);
        return fail_msg("C01", buf);
    }
    if (!saw_destroyed) return fail_msg("C01", "C01Runner did not destroy cleanly at tick 40");

    printf("PURR_CONFORMANCE {\"scenario\":\"C01_lifecycle\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%d,\"metrics\":{\"blendedFrames\":%d}}\n",
           max_ticks, blended_frames);
    return 0;
}

// ---------------------------------------------------------------------------
// C02_commands_ownership: typed payload, sender PlayerID, ownership transfer, invalid refusal

static int run_c02(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *target_t = purr_view_schema_find_type(s, "C02Target");
    const purr_view_type *apply_cmd = find_command_like(s, "ApplyPayload");
    const purr_view_type *claim_cmd = find_command_like(s, "Claim");
    const purr_view_type *bump_cmd = find_command_like(s, "BumpOwned");
    const purr_view_type *release_cmd = find_command_like(s, "Release");
    if (!target_t || !apply_cmd || !claim_cmd || !bump_cmd || !release_cmd) {
        return fail_msg("C02", "missing C02Target or commands in schema");
    }

    // Advance until entity spawns
    purr_view_entity ent = {0};
    bool found = false;
    for (int f = 0; f < 30 && !found; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        purr_view_packet pkt;
        uint32_t row = 0;
        if (open_pkt(e, &pkt) && pkt.in_match && get_first_row(&pkt, target_t, &row, NULL, NULL)) {
            found = purr_view_packet_entity(&pkt, row, &ent);
        }
    }
    if (!found) return fail_msg("C02", "C02Target did not spawn");

    purr_embed_status st;
    purr_embed_status_of(e, &st);
    if (st.player == 0u) return fail_msg("C02", "local player id is 0");

    // 1. Invalid command type / wrong payload size refused
    uint8_t tiny[1] = {0};
    if (purr_embed_command(e, 999999u, ent.birth, ent.lineage, tiny, 1u)) {
        return fail_msg("C02", "invalid command type was accepted");
    }
    if (apply_cmd->size > 1u && purr_embed_command(e, apply_cmd->id, ent.birth, ent.lineage, tiny, 1u)) {
        return fail_msg("C02", "truncated command payload was accepted");
    }

    purr_view_command_builder b = {0};
    const uint8_t *payload = NULL;
    uint32_t payload_sz = 0u;

    // 2. [WithOwnership] BumpOwned ignored before owning
    if (!purr_view_cmd_begin(&b, s, bump_cmd->id) || !purr_view_cmd_finish(&b, &payload, &payload_sz)
        || !purr_embed_command(e, bump_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "failed to submit unowned BumpOwned");
    }

    // 3. ApplyPayload with typed int, float, bool, string, Vector3
    if (!purr_view_cmd_begin(&b, s, apply_cmd->id)
        || !purr_view_cmd_set_i32(&b, "amount", 42)
        || !purr_view_cmd_set_f32(&b, "scale", 2.5f)
        || !purr_view_cmd_set_bool(&b, "flag", true)
        || !purr_view_cmd_set_cstr(&b, "tag", "godot-cs")
        || !purr_view_cmd_set_float3(&b, "offset", (purr_float3){1.0f, 2.0f, 3.0f})
        || !purr_view_cmd_finish(&b, &payload, &payload_sz)
        || !purr_embed_command(e, apply_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "failed to encode/send ApplyPayload");
    }

    for (int f = 0; f < 15; f++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    drain_logs(e);

    purr_view_packet pkt;
    uint32_t row = 0, vsz = 0;
    const uint8_t *val = NULL;
    if (!open_pkt(e, &pkt) || !get_first_row(&pkt, target_t, &row, &val, &vsz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "C02Target missing after ApplyPayload");
    }
    int32_t amount = 0, bumps = -1;
    float scale = 0.0f;
    bool flag = false;
    purr_float3 offset = {0};
    uint64_t sender_seen = 0;
    purr_view_str tag = {0};
    read_i32(target_t, val, vsz, "Amount", &amount);
    read_f32(target_t, val, vsz, "Scale", &scale);
    read_bool(target_t, val, vsz, "Flag", &flag);
    read_f3(target_t, val, vsz, "Offset", &offset);
    read_u64(target_t, val, vsz, "SenderSeen", &sender_seen);
    read_i32(target_t, val, vsz, "OwnerBumps", &bumps);
    read_str(&pkt, target_t, val, vsz, "Tag", &tag);

    if (amount != 42 || fabsf(scale - 2.5f) > 1e-4f || !flag
        || tag.size != 8u || memcmp(tag.data, "godot-cs", 8u) != 0
        || fabsf(offset.x - 1.0f) > 1e-4f || fabsf(offset.y - 2.0f) > 1e-4f || fabsf(offset.z - 3.0f) > 1e-4f) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "typed command fields did not round-trip accurately");
    }
    if (sender_seen != (uint64_t)st.player) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "command sender PlayerID did not match caller");
    }
    if (bumps != 0) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "[WithOwnership] command ran before ownership was granted");
    }

    // 4. Claim ownership -> verify OWNED_BY_ME -> BumpOwned -> verify OwnerBumps==1 -> Release -> verify cleared
    if (!purr_view_cmd_begin(&b, s, claim_cmd->id) || !purr_view_cmd_finish(&b, &payload, &payload_sz)
        || !purr_embed_command(e, claim_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "failed to send Claim");
    }
    for (int f = 0; f < 10; f++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    if (!open_pkt(e, &pkt) || !get_first_row(&pkt, target_t, &row, &val, &vsz)
        || !purr_view_packet_entity(&pkt, row, &ent)
        || (ent.flags & PURR_VIEW_ENTITY_OWNED_BY_ME) == 0u) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "GiveOwnership did not grant OWNED_BY_ME");
    }

    if (!purr_view_cmd_begin(&b, s, bump_cmd->id) || !purr_view_cmd_finish(&b, &payload, &payload_sz)
        || !purr_embed_command(e, bump_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "failed to send owned BumpOwned");
    }
    for (int f = 0; f < 10; f++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    if (!open_pkt(e, &pkt) || !get_first_row(&pkt, target_t, &row, &val, &vsz)
        || !read_i32(target_t, val, vsz, "OwnerBumps", &bumps) || bumps != 1) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "owned BumpOwned did not increment OwnerBumps to 1");
    }

    if (!purr_view_cmd_begin(&b, s, release_cmd->id) || !purr_view_cmd_finish(&b, &payload, &payload_sz)
        || !purr_embed_command(e, release_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
        purr_view_cmd_free(&b);
        return fail_msg("C02", "failed to send Release");
    }
    for (int f = 0; f < 10; f++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    purr_view_cmd_free(&b);
    if (!open_pkt(e, &pkt) || !get_first_row(&pkt, target_t, &row, &val, &vsz)
        || !purr_view_packet_entity(&pkt, row, &ent)
        || (ent.flags & PURR_VIEW_ENTITY_OWNED) != 0u) {
        return fail_msg("C02", "RemoveOwnership did not clear OWNED flag");
    }

    printf("PURR_CONFORMANCE {\"scenario\":\"C02_commands_ownership\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u}\n", pkt.tick);
    return 0;
}

// ---------------------------------------------------------------------------
// C03_events_local_verified: entity & world events, PlayerJoined, predicted vs verified, View(() => ...)

static int run_c03(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *actor_t = purr_view_schema_find_type(s, "C03Actor");
    const purr_view_type *statics_t = find_type_like(s, "C03ActorStatics", PURR_VIEW_TYPE_SINGLETON);
    const purr_view_type *trigger_cmd = find_command_like(s, "Trigger");
    if (!actor_t || !trigger_cmd) return fail_msg("C03", "missing C03Actor or Trigger in schema");

    bool saw_joined_pred = false, saw_joined_ver = false;
    bool saw_pulse_pred = false, saw_pulse_ver = false;
    bool saw_round_pred = false, saw_round_ver = false;
    bool saw_shown_pred = false, saw_shown_ver = false;
    bool sent_trigger = false;
    purr_view_entity ent = {0};

    purr_view_command_builder b = {0};
    for (int f = 0; f < 60; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        drain_logs(e);
        purr_view_packet pkt;
        if (!open_pkt(e, &pkt) || !pkt.in_match) continue;

        uint32_t row = 0;
        if (!sent_trigger && get_first_row(&pkt, actor_t, &row, NULL, NULL) && purr_view_packet_entity(&pkt, row, &ent)) {
            const uint8_t *payload = NULL;
            uint32_t payload_sz = 0u;
            if (purr_view_cmd_begin(&b, s, trigger_cmd->id)
                && purr_view_cmd_set_i32(&b, "amount", 7)
                && purr_view_cmd_set_cstr(&b, "note", "boom")
                && purr_view_cmd_finish(&b, &payload, &payload_sz)
                && purr_embed_command(e, trigger_cmd->id, ent.birth, ent.lineage, payload, payload_sz)) {
                sent_trigger = true;
            }
        }

        purr_view_event_iter evit;
        purr_view_event ev;
        purr_view_event_iter_begin(&evit, &pkt);
        while (purr_view_event_iter_next(&evit, &ev)) {
            const purr_view_type *et = purr_view_schema_type(s, ev.type_id);
            if (!et) continue;
            bool pred = (ev.flags & PURR_VIEW_EVENT_PREDICTED) != 0u;
            bool ver = (ev.flags & PURR_VIEW_EVENT_VERIFIED) != 0u;
            if (strcmp(et->name, "PlayerJoined") == 0) {
                if (pred) saw_joined_pred = true;
                if (ver) saw_joined_ver = true;
            } else if (strcmp(et->name, "Pulse") == 0) {
                if (pred) saw_pulse_pred = true;
                if (ver) saw_pulse_ver = true;
            } else if (strcmp(et->name, "RoundChanged") == 0) {
                if (pred) saw_round_pred = true;
                if (ver) saw_round_ver = true;
            } else if (strncmp(et->name, "PurrShownVerified_", 18) == 0) {
                if (ver) saw_shown_ver = true;
            } else if (strncmp(et->name, "PurrShown_", 10) == 0) {
                if (pred) saw_shown_pred = true;
            }
        }
    }
    purr_view_cmd_free(&b);

    purr_view_packet pkt;
    uint32_t row = 0, vsz = 0;
    const uint8_t *val = NULL;
    if (!open_pkt(e, &pkt) || !get_first_row(&pkt, actor_t, &row, &val, &vsz)) {
        return fail_msg("C03", "C03Actor missing at end");
    }
    int32_t hits = 0;
    purr_view_str note = {0};
    read_i32(actor_t, val, vsz, "Hits", &hits);
    read_str(&pkt, actor_t, val, vsz, "LastNote", &note);

    int32_t joined_cnt = 0, world_rounds = 0;
    if (statics_t) {
        const uint8_t *sv = NULL;
        uint32_t ssz = 0;
        if (get_singleton_val(&pkt, statics_t, &sv, &ssz)) {
            read_i32(statics_t, sv, ssz, "JoinedCount", &joined_cnt);
            read_i32(statics_t, sv, ssz, "WorldRounds", &world_rounds);
        }
    }

    if (hits != 7 || note.size != 4u || memcmp(note.data, "boom", 4u) != 0) {
        return fail_msg("C03", "Pulse event did not update C03Actor state");
    }
    if (statics_t && (joined_cnt < 1 || world_rounds != 7)) {
        return fail_msg("C03", "PlayerJoined / RoundChanged static handlers did not run");
    }
    if (!saw_joined_pred || !saw_joined_ver) return fail_msg("C03", "missing predicted/verified PlayerJoined");
    if (!saw_pulse_pred || !saw_pulse_ver) return fail_msg("C03", "missing predicted/verified Pulse entity event");
    if (!saw_round_pred || !saw_round_ver) return fail_msg("C03", "missing predicted/verified RoundChanged world event");
    if (!saw_shown_pred || !saw_shown_ver) return fail_msg("C03", "missing predicted/verified View(() => ...) shown-once events");

    printf("PURR_CONFORMANCE {\"scenario\":\"C03_events_local_verified\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u}\n", pkt.tick);
    return 0;
}

// ---------------------------------------------------------------------------
// C04_refs_queries_inheritance: typed refs (safe after destroy), FindAll, cross-entity, override/base, statics, collections

static int run_c04(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *base_t = purr_view_schema_find_type(s, "C04Base");
    const purr_view_type *derived_t = purr_view_schema_find_type(s, "C04Derived");
    const purr_view_type *coord_t = purr_view_schema_find_type(s, "C04Coordinator");
    const purr_view_type *xform_t = purr_view_schema_find_type(s, "Transform");
    const purr_view_type *statics_t = find_type_like(s, "C04CoordinatorStatics", PURR_VIEW_TYPE_SINGLETON);
    if (!base_t || !derived_t || !coord_t || !xform_t) return fail_msg("C04", "missing C04 types in schema");

    for (int f = 0; f < 40; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        drain_logs(e);
    }

    purr_view_packet pkt;
    if (!open_pkt(e, &pkt) || !pkt.in_match) return fail_msg("C04", "no view packet");

    // Check Coordinator: FindAll count==2, alive & dead ref ticks both > 0, Summary=="n=5", History.count==5
    uint32_t crow = 0, csz = 0;
    const uint8_t *cval = NULL;
    if (!get_first_row(&pkt, coord_t, &crow, &cval, &csz)) return fail_msg("C04", "missing C04Coordinator");
    int32_t found_cnt = 0, alive_ticks = 0, dead_ticks = 0;
    purr_view_str summary = {0};
    purr_view_list history = {0};
    read_i32(coord_t, cval, csz, "FoundCount", &found_cnt);
    read_i32(coord_t, cval, csz, "AliveRefTicks", &alive_ticks);
    read_i32(coord_t, cval, csz, "DeadRefTicks", &dead_ticks);
    read_str(&pkt, coord_t, cval, csz, "Summary", &summary);
    const purr_view_field *f_hist = find_field_ci(coord_t, "History", NULL);
    if (f_hist) purr_view_read_field_list(&pkt, cval, csz, f_hist, &history);

    if (found_cnt != 2) return fail_msg("C04", "FindAll<C04Base>() did not find both base and derived entities");
    if (alive_ticks < 10 || dead_ticks < 5) {
        char buf[128];
        snprintf(buf, sizeof buf, "typed ref lifecycle mismatch: alive=%d, dead=%d", alive_ticks, dead_ticks);
        return fail_msg("C04", buf);
    }
    if (summary.size != 3u || memcmp(summary.data, "n=5", 3u) != 0) return fail_msg("C04", "string Summary mismatch");
    if (history.count != 5u) return fail_msg("C04", "List<int> History count != 5");

    // Check Derived vs Base override/base dispatch: Derived moved 3x as far as plain Base, and OverrideCalls==5, Bonus==10
    uint32_t drow = 0, dsz = 0;
    const uint8_t *dval = NULL;
    if (!get_first_row(&pkt, derived_t, &drow, &dval, &dsz)) return fail_msg("C04", "missing C04Derived");
    int32_t override_calls = 0;
    read_i32(derived_t, dval, dsz, "OverrideCalls", &override_calls);
    if (override_calls != 5) return fail_msg("C04", "C04Derived.OverrideCalls != 5");

    const uint8_t *dbval = NULL, *dxval = NULL;
    uint32_t dbsz = 0, dxsz = 0;
    int32_t bonus = 0;
    purr_float3 dpos = {0};
    if (!get_row_for_entity(&pkt, base_t, drow, &dbval, &dbsz) || !read_i32(base_t, dbval, dbsz, "Bonus", &bonus) || bonus != 10) {
        return fail_msg("C04", "base.Boost(2) cross-entity mutation did not reach Bonus==10");
    }
    if (!get_row_for_entity(&pkt, xform_t, drow, &dxval, &dxsz) || !read_f3(xform_t, dxval, dxsz, "localPosition", &dpos)) {
        return fail_msg("C04", "missing Transform on C04Derived");
    }

    // Find the plain C04Base row (row != drow) and compare X distance (3x ratio)
    purr_view_section bsec;
    float base_x = -1.0f;
    if (purr_view_packet_component(&pkt, base_t->id, &bsec)) {
        for (uint32_t i = 0; i < bsec.count; i++) {
            uint32_t r = 0;
            const uint8_t *unused = NULL;
            if (!purr_view_section_row(&bsec, i, &r, &unused)) continue;
            if (r == drow) continue;
            const uint8_t *bxv = NULL;
            uint32_t bxsz = 0;
            purr_float3 bpos = {0};
            if (get_row_for_entity(&pkt, xform_t, r, &bxv, &bxsz) && read_f3(xform_t, bxv, bxsz, "localPosition", &bpos)) {
                base_x = bpos.x;
            }
        }
    }
    if (base_x <= 0.1f || fabsf(dpos.x - 3.0f * base_x) > 0.05f) {
        char buf[128];
        snprintf(buf, sizeof buf, "override Stride() 3x ratio mismatch: base_x=%.3f derived_x=%.3f", base_x, dpos.x);
        return fail_msg("C04", buf);
    }

    if (statics_t) {
        const uint8_t *sv = NULL;
        uint32_t ssz = 0;
        int32_t stotal = 0;
        if (!get_singleton_val(&pkt, statics_t, &sv, &ssz) || !read_i32(statics_t, sv, ssz, "StaticTotal", &stotal) || stotal != 5) {
            return fail_msg("C04", "StaticTotal singleton != 5");
        }
    }

    printf("PURR_CONFORMANCE {\"scenario\":\"C04_refs_queries_inheritance\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u}\n", pkt.tick);
    return 0;
}

// ---------------------------------------------------------------------------
// C07_arena_multiplayer: 2-peer DemoCSharp session over local PurrLay

static int run_c07(purr_embed *e, const purr_view_schema *s, bool is_host, const char *room_to_join)
{
    const purr_view_type *arena_t = purr_view_schema_find_type(s, "Arena");
    const purr_view_type *player_t = purr_view_schema_find_type(s, "Player");
    const purr_view_type *target_t = purr_view_schema_find_type(s, "Target");
    const purr_view_type *bullet_t = purr_view_schema_find_type(s, "Bullet");
    const purr_view_type *body_t = purr_view_schema_find_type(s, "Box3D.Body");
    const purr_view_type *restart_cmd = find_command_like(s, "Restart");
    if (!arena_t || !player_t || !target_t || !bullet_t || !body_t || !restart_cmd) {
        return fail_msg("C07", "missing DemoCSharp Arena types or Restart command in schema");
    }

    if (is_host) {
        if (!purr_embed_request(e, PURR_REQUEST_OPEN, NULL, PURR_PORT_UNSAID)) {
            return fail_msg("C07", "host failed to open PurrLay room");
        }
    } else {
        if (!room_to_join || !room_to_join[0]) return fail_msg("C07", "joiner missing --room");
        if (!purr_embed_request(e, PURR_REQUEST_JOIN, room_to_join, 0u)) {
            return fail_msg("C07", "joiner failed to request join");
        }
    }

    bool printed_room = false;
    bool saw_two_players = false;
    bool saw_bullet = false;
    bool saw_sway = false;
    bool saw_move = false;
    bool sent_restart = false;
    bool saw_restart_reset = false;
    uint32_t players = 0u;
    uint32_t two_players_tick = 0u;
    uint32_t restart_tick = 0u;
    float target0_start_x = 9999.0f;
    float my_start_x = 9999.0f;
    int32_t my_number = -1;
    purr_view_entity arena_ent = {0};

    purr_view_command_builder cmd = {0};
    const uint64_t deadline = now_us() + 45000000ull; // 45s safety cap

    while (now_us() < deadline) {
        purr_embed_input in = {0};
        purr_embed_status st;
        purr_embed_status_of(e, &st);

        if (is_host && !printed_room && st.room[0] != '\0') {
            printf("ROOM %s\n", st.room);
            fflush(stdout);
            printed_room = true;
        }

        if (saw_two_players && !sent_restart) {
            uint32_t elapsed = st.predicted_tick > two_players_tick ? st.predicted_tick - two_players_tick : 0u;
            if (is_host && elapsed < 25u) {
                set_key(&in, offsetof(purr_keyboard, space)); // Fire bullets straight at Target1
            } else if (!is_host && elapsed < 30u) {
                set_key(&in, offsetof(purr_keyboard, d)); // Joiner moves with D
            }
        }

        purr_embed_frame(e, 1.0f / 60.0f, &in, 800.0f, 600.0f);
        drain_logs(e);

        purr_view_packet pkt;
        if (open_pkt(e, &pkt) && pkt.in_match) {
            purr_view_section psec, tsec, bsec;
            if (arena_ent.birth == 0u) {
                uint32_t arow = 0;
                if (get_first_row(&pkt, arena_t, &arow, NULL, NULL)) {
                    (void)purr_view_packet_entity(&pkt, arow, &arena_ent);
                }
            }
            if (purr_view_packet_component(&pkt, player_t->id, &psec)) {
                players = psec.count;
                if (!saw_two_players && psec.count >= 2u) {
                    saw_two_players = true;
                    two_players_tick = pkt.tick;
                }
                for (uint32_t i = 0; i < psec.count; i++) {
                    uint32_t r = 0;
                    const uint8_t *pv = NULL;
                    purr_view_entity pe;
                    if (!purr_view_section_row(&psec, i, &r, &pv) || !pv || !purr_view_packet_entity(&pkt, r, &pe)) continue;
                    if ((pe.flags & PURR_VIEW_ENTITY_OWNED_BY_ME) != 0u) {
                        const uint8_t *bv = NULL;
                        uint32_t bsz = 0;
                        purr_float3 pos = {0};
                        read_i32(player_t, pv, psec.stride, "Number", &my_number);
                        if (get_row_for_entity(&pkt, body_t, r, &bv, &bsz) && read_f3(body_t, bv, bsz, "position", &pos)) {
                            if (my_start_x > 9000.0f) my_start_x = pos.x;
                            else if (fabsf(pos.x - my_start_x) > 0.3f) saw_move = true;
                        }
                    }
                }
            }
            if (purr_view_packet_component(&pkt, target_t->id, &tsec) && tsec.count > 0u) {
                uint32_t tr = 0;
                const uint8_t *tv_unused = NULL;
                if (purr_view_section_row(&tsec, 0u, &tr, &tv_unused)) {
                    const uint8_t *bv = NULL;
                    uint32_t bsz = 0;
                    purr_float3 pos = {0};
                    if (get_row_for_entity(&pkt, body_t, tr, &bv, &bsz) && read_f3(body_t, bv, bsz, "position", &pos)) {
                        if (target0_start_x > 9000.0f) target0_start_x = pos.x;
                        else if (fabsf(pos.x - target0_start_x) > 0.2f) saw_sway = true;
                    }
                }
            }
            if (purr_view_packet_component(&pkt, bullet_t->id, &bsec) && bsec.count > 0u) {
                saw_bullet = true;
            }
            if (saw_two_players && !sent_restart && pkt.tick >= two_players_tick + 35u) {
                if (is_host && arena_ent.birth != 0u) {
                    const uint8_t *payload = NULL;
                    uint32_t payload_sz = 0u;
                    if (purr_view_cmd_begin(&cmd, s, restart_cmd->id)
                        && purr_view_cmd_finish(&cmd, &payload, &payload_sz)
                        && purr_embed_command(e, restart_cmd->id, arena_ent.birth, arena_ent.lineage, payload, payload_sz)) {
                        sent_restart = true;
                        restart_tick = pkt.tick;
                    }
                } else if (!is_host) {
                    sent_restart = true;
                    restart_tick = pkt.tick;
                }
            }
            if (sent_restart && pkt.tick >= restart_tick + 20u) {
                // Verify Target.Falls incremented on Restart!
                if (purr_view_packet_component(&pkt, target_t->id, &tsec) && tsec.count > 0u) {
                    uint32_t tr = 0;
                    const uint8_t *tv = NULL;
                    int32_t falls = 0;
                    if (purr_view_section_row(&tsec, 0u, &tr, &tv) && tv && read_i32(target_t, tv, tsec.stride, "Falls", &falls) && falls >= 1) {
                        saw_restart_reset = true;
                    }
                }
                // The host stays until the other has seen it and left: the match ends with it
                if (saw_restart_reset && (is_host ? players < 2u : pkt.tick >= restart_tick + 30u)) break;
            }
        }
        sleep_ms(4u);
    }
    purr_view_cmd_free(&cmd);

    purr_embed_status final_st;
    purr_embed_status_of(e, &final_st);

    if (!saw_two_players) return fail_msg("C07", is_host ? "host never saw 2 players" : "joiner never saw 2 players");
    if (!saw_sway) return fail_msg("C07", "targets did not sway");
    if (is_host && !saw_bullet) return fail_msg("C07", "host never saw fired bullet");
    if (!is_host && !saw_move) return fail_msg("C07", "joiner player did not move with keyboard input");
    if (!saw_restart_reset) return fail_msg("C07", "Restart command did not reset arena targets across peers");
    if (final_st.resyncs > 0u) return fail_msg("C07", "unexpected resync during 2-peer session");

    printf("C07_PEER_OK role=%s tick=%u verified=%u sent=%llu recv=%llu\n",
           is_host ? "host" : "join", final_st.predicted_tick, final_st.verified_tick,
           (unsigned long long)final_st.sent_bytes, (unsigned long long)final_st.received_bytes);
    fflush(stdout);
    return 0;
}

// ---------------------------------------------------------------------------
// C08_physics_3d: dynamic/kinematic, compound Part, raycast/overlap, touch enter/exit, joint, layers

static int run_c08(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *crate_t = purr_view_schema_find_type(s, "C08Crate");
    const purr_view_type *mover_t = purr_view_schema_find_type(s, "C08Mover");
    const purr_view_type *dumb_t = purr_view_schema_find_type(s, "C08Dumbbell");
    const purr_view_type *sensor_t = purr_view_schema_find_type(s, "C08Sensor");
    const purr_view_type *bob_t = purr_view_schema_find_type(s, "C08Bob");
    const purr_view_type *ghost_t = purr_view_schema_find_type(s, "C08Ghost");
    const purr_view_type *lander_t = purr_view_schema_find_type(s, "C08Lander");
    const purr_view_type *ov_t = purr_view_schema_find_type(s, "C08OverlapResult");
    const purr_view_type *body_t = purr_view_schema_find_type(s, "Box3D.Body");
    if (!crate_t || !mover_t || !dumb_t || !sensor_t || !bob_t || !ghost_t || !lander_t || !ov_t || !body_t) {
        return fail_msg("C08", "missing C08 Box3D types in schema");
    }

    for (int f = 0; f < 140; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        drain_logs(e);
    }

    purr_view_packet pkt;
    if (!open_pkt(e, &pkt) || !pkt.in_match) return fail_msg("C08", "no view packet");

    uint32_t r = 0, sz = 0, bsz = 0;
    const uint8_t *v = NULL, *bv = NULL;
    purr_float3 pos = {0};

    // 1. Dynamic crate settled on floor at y ~ 0.5, touched floor, raycast hit
    if (!get_first_row(&pkt, crate_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f3(body_t, bv, bsz, "position", &pos)) {
        return fail_msg("C08", "missing C08Crate");
    }
    int32_t crate_touched = 0;
    bool crate_ray = false;
    read_i32(crate_t, v, sz, "SolidTouched", &crate_touched);
    read_bool(crate_t, v, sz, "RayHitFloor", &crate_ray);
    if (fabsf(pos.y - 0.5f) > 0.15f || crate_touched < 1 || !crate_ray) {
        char buf[160];
        snprintf(buf, sizeof buf, "Crate3D check failed: y=%.3f touched=%d ray=%d", pos.y, crate_touched, crate_ray);
        return fail_msg("C08", buf);
    }

    // 2. Kinematic mover moved along +X
    if (!get_first_row(&pkt, mover_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f3(body_t, bv, bsz, "position", &pos) || pos.x < 3.0f) {
        return fail_msg("C08", "Kinematic C08Mover did not advance along +X");
    }

    // 3. Compound body Dumbbell: raycast from y=5 hit upper Part box above y=1.3
    bool upper_hit = false;
    float upper_y = 0.0f;
    if (!get_first_row(&pkt, dumb_t, &r, &v, &sz) || !read_bool(dumb_t, v, sz, "UpperHit", &upper_hit)
        || !read_f32(dumb_t, v, sz, "UpperHitY", &upper_y) || !upper_hit || upper_y < 1.3f) {
        char buf[160];
        snprintf(buf, sizeof buf, "Compound Dumbbell raycast failed: hit=%d y=%.3f", upper_hit, upper_y);
        return fail_msg("C08", buf);
    }

    // 4. Sensor enter & exit
    int32_t entered = 0, exited = 0;
    if (!get_first_row(&pkt, sensor_t, &r, &v, &sz)
        || !read_i32(sensor_t, v, sz, "Entered", &entered) || !read_i32(sensor_t, v, sz, "Exited", &exited)
        || entered < 1 || exited < 1) {
        char buf[160];
        snprintf(buf, sizeof buf, "Sensor3D touch enter/exit failed: entered=%d exited=%d", entered, exited);
        return fail_msg("C08", buf);
    }

    // 5. DistanceJoint pendulum bob swung down and stayed within constraint distance
    float min_y = 100.0f, max_err = 99.0f;
    if (!get_first_row(&pkt, bob_t, &r, &v, &sz)
        || !read_f32(bob_t, v, sz, "MinY", &min_y) || !read_f32(bob_t, v, sz, "MaxDistError", &max_err)
        || min_y > 5.0f || max_err > 0.25f) {
        char buf[160];
        snprintf(buf, sizeof buf, "DistanceJoint3D check failed: minY=%.3f maxErr=%.3f", min_y, max_err);
        return fail_msg("C08", buf);
    }

    // 6. Layers: Ghost (layer 2) fell below floor y < -1.0, Lander (layer 4) landed at y ~ 0.5
    if (!get_first_row(&pkt, ghost_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f3(body_t, bv, bsz, "position", &pos) || pos.y > -1.0f) {
        return fail_msg("C08", "Layer 2 Ghost did not pass through floor");
    }
    if (!get_first_row(&pkt, lander_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f3(body_t, bv, bsz, "position", &pos) || fabsf(pos.y - 0.5f) > 0.15f) {
        return fail_msg("C08", "Layer 4 Lander did not rest on floor");
    }

    // 7. Overlap & layer-filtered raycasts
    int32_t ov_count = 0;
    bool l2_miss = false, l4_hit = false;
    if (!get_first_row(&pkt, ov_t, &r, &v, &sz)
        || !read_i32(ov_t, v, sz, "overlapCount", &ov_count)
        || !read_bool(ov_t, v, sz, "layer2Miss", &l2_miss)
        || !read_bool(ov_t, v, sz, "layer4Hit", &l4_hit)
        || ov_count < 2 || !l2_miss || !l4_hit) {
        return fail_msg("C08", "OverlapSphere or layer-filtered raycast check failed");
    }

    printf("PURR_CONFORMANCE {\"scenario\":\"C08_physics_3d\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u}\n", pkt.tick);
    return 0;
}

// ---------------------------------------------------------------------------
// C09_physics_2d: bodies, polygon, kinematic parity, CharacterBody2D, queries, touch, joint, layers

static int run_c09(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *crate_t = purr_view_schema_find_type(s, "C09Crate");
    const purr_view_type *wedge_t = purr_view_schema_find_type(s, "C09Wedge");
    const purr_view_type *faller_t = purr_view_schema_find_type(s, "C09FreeFaller");
    const purr_view_type *mover_t = purr_view_schema_find_type(s, "C09Mover");
    const purr_view_type *walker_t = purr_view_schema_find_type(s, "C09Walker");
    const purr_view_type *sensor_t = purr_view_schema_find_type(s, "C09Sensor");
    const purr_view_type *bob_t = purr_view_schema_find_type(s, "C09Bob");
    const purr_view_type *ghost_t = purr_view_schema_find_type(s, "C09Ghost");
    const purr_view_type *lander_t = purr_view_schema_find_type(s, "C09Lander");
    const purr_view_type *q_t = purr_view_schema_find_type(s, "C09QueryResult");
    const purr_view_type *body_t = purr_view_schema_find_type(s, "Box2D.Body");
    if (!crate_t || !wedge_t || !faller_t || !mover_t || !walker_t || !sensor_t || !bob_t || !ghost_t || !lander_t || !q_t || !body_t) {
        return fail_msg("C09", "missing C09 Box2D types in schema");
    }

    for (int f = 0; f < 130; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        drain_logs(e);
    }

    purr_view_packet pkt;
    if (!open_pkt(e, &pkt) || !pkt.in_match) return fail_msg("C09", "no view packet");

    uint32_t r = 0, sz = 0, bsz = 0;
    const uint8_t *v = NULL, *bv = NULL;
    purr_float2 pos = {0};

    // 1. Crate settled on floor at y ~ 0.5 + touched
    int32_t touched = 0;
    if (!get_first_row(&pkt, crate_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f2(body_t, bv, bsz, "position", &pos) || !read_i32(crate_t, v, sz, "SolidTouched", &touched)
        || fabsf(pos.y - 0.5f) > 0.15f || touched < 1) {
        return fail_msg("C09", "Crate2D did not settle/touch floor");
    }

    // 2. Convex Polygon Wedge settled on floor + touched
    touched = 0;
    if (!get_first_row(&pkt, wedge_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f2(body_t, bv, bsz, "position", &pos) || !read_i32(wedge_t, v, sz, "SolidTouched", &touched)
        || pos.y < 0.0f || pos.y > 1.2f || touched < 1) {
        return fail_msg("C09", "Polygon Wedge2D did not settle/touch floor");
    }

    // 3. Kinematic parity: FreeFaller at tick 60 (t=1s, y0=20, g=-10 -> y ~ 15.0) & Mover (x0=10, vx=3 -> x ~ 13.0)
    float y60 = 0.0f, x60 = 0.0f;
    if (!get_first_row(&pkt, faller_t, &r, &v, &sz) || !read_f32(faller_t, v, sz, "YAt60", &y60)
        || fabsf(y60 - 15.0f) > 0.5f) {
        char buf[128];
        snprintf(buf, sizeof buf, "2D FreeFaller kinematic parity failed: YAt60=%.3f (expected ~15.0)", y60);
        return fail_msg("C09", buf);
    }
    if (!get_first_row(&pkt, mover_t, &r, &v, &sz) || !read_f32(mover_t, v, sz, "XAt60", &x60)
        || fabsf(x60 - 13.0f) > 0.25f) {
        char buf[128];
        snprintf(buf, sizeof buf, "2D Mover kinematic parity failed: XAt60=%.3f (expected ~13.0)", x60);
        return fail_msg("C09", buf);
    }

    // 4. CharacterBody2D MoveAndSlide advanced X and detected floor contact
    int32_t wticks = 0, floor_ticks = 0;
    if (!get_first_row(&pkt, walker_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f2(body_t, bv, bsz, "position", &pos) || !read_i32(walker_t, v, sz, "Ticks", &wticks)
        || !read_i32(walker_t, v, sz, "FloorTicks", &floor_ticks)
        || wticks < 60 || floor_ticks < 10 || pos.x <= -5.0f) {
        char buf[192];
        snprintf(buf, sizeof buf, "SimulatedCharacterBody2D MoveAndSlide check failed: wticks=%d floor=%d pos=(%.3f,%.3f)",
                 wticks, floor_ticks, pos.x, pos.y);
        return fail_msg("C09", buf);
    }

    // 5. Sensor2D enter & exit as Mover crossed through (12, 4)
    int32_t entered = 0, exited = 0;
    if (!get_first_row(&pkt, sensor_t, &r, &v, &sz)
        || !read_i32(sensor_t, v, sz, "Entered", &entered) || !read_i32(sensor_t, v, sz, "Exited", &exited)
        || entered < 1 || exited < 1) {
        char buf[128];
        snprintf(buf, sizeof buf, "Sensor2D enter/exit failed: entered=%d exited=%d", entered, exited);
        return fail_msg("C09", buf);
    }

    // 6. 2D DistanceJoint pendulum swung and held constraint
    float min_y = 100.0f, max_err = 99.0f;
    if (!get_first_row(&pkt, bob_t, &r, &v, &sz)
        || !read_f32(bob_t, v, sz, "MinY", &min_y) || !read_f32(bob_t, v, sz, "MaxDistError", &max_err)
        || min_y > 5.0f || max_err > 0.25f) {
        char buf[128];
        snprintf(buf, sizeof buf, "DistanceJoint2D failed: minY=%.3f maxErr=%.3f", min_y, max_err);
        return fail_msg("C09", buf);
    }

    // 7. Collision layers: Ghost fell below floor, Lander rested at y ~ 0.5
    if (!get_first_row(&pkt, ghost_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f2(body_t, bv, bsz, "position", &pos) || pos.y > -1.0f) {
        return fail_msg("C09", "Layer 2 Ghost2D did not pass through floor");
    }
    if (!get_first_row(&pkt, lander_t, &r, &v, &sz) || !get_row_for_entity(&pkt, body_t, r, &bv, &bsz)
        || !read_f2(body_t, bv, bsz, "position", &pos) || fabsf(pos.y - 0.5f) > 0.15f) {
        return fail_msg("C09", "Layer 4 Lander2D did not rest on floor");
    }

    // 8. Queries (Raycast, OverlapPoint, layer-filtered raycasts)
    bool ray_hit = false, l2_miss = false, l4_hit = false;
    float ray_y = 0.0f;
    int32_t ov_count = 0;
    if (!get_first_row(&pkt, q_t, &r, &v, &sz)
        || !read_bool(q_t, v, sz, "rayHit", &ray_hit) || !read_f32(q_t, v, sz, "rayHitY", &ray_y)
        || !read_i32(q_t, v, sz, "overlapCount", &ov_count)
        || !read_bool(q_t, v, sz, "layer2Miss", &l2_miss) || !read_bool(q_t, v, sz, "layer4Hit", &l4_hit)
        || !ray_hit || fabsf(ray_y - 1.0f) > 0.2f || ov_count < 1 || !l2_miss || !l4_hit) {
        return fail_msg("C09", "Box2D queries (Raycast/OverlapPoint/layer mask) failed");
    }

    printf("PURR_CONFORMANCE {\"scenario\":\"C09_physics_2d\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u}\n", pkt.tick);
    return 0;
}

// ---------------------------------------------------------------------------
// C11_frame_perf: repeatable frame-sync benchmark at scale (500 moving + 500 resting entities)

static int run_c11(purr_embed *e, const purr_view_schema *s)
{
    const purr_view_type *xform_t = purr_view_schema_find_type(s, "Transform");
    const purr_view_type *mover_t = purr_view_schema_find_type(s, "C11Mover");
    const purr_view_type *rest_t = purr_view_schema_find_type(s, "C11Resting");
    if (!xform_t || !mover_t || !rest_t) return fail_msg("C11", "missing C11 types in schema");

    // Enable view_want for Transform only (matching PurrRunner's view_want optimization)
    uint32_t words = (s->type_count + 63u) / 64u;
    uint64_t *want = (uint64_t *)calloc(words > 0u ? words : 1u, sizeof(uint64_t));
    if (!want) return fail_msg("C11", "out of memory");
    want[xform_t->id / 64u] |= (1ull << (xform_t->id % 64u));
    want[mover_t->id / 64u] |= (1ull << (mover_t->id % 64u));
    want[rest_t->id / 64u] |= (1ull << (rest_t->id % 64u));
    purr_embed_view_want(e, want, s->type_count, NULL, NULL, 0u);
    free(want);

    purr_view_diff *diff = purr_view_diff_create(s);
    // Warm up 30 frames
    for (int f = 0; f < 30; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        purr_view_packet pkt;
        if (open_pkt(e, &pkt)) purr_view_diff_update(diff, &pkt);
    }

    enum { BENCH_FRAMES = 300 };
    uint64_t times[BENCH_FRAMES];
    uint32_t last_modified = 0u, moving_count = 0u, resting_count = 0u;
    uint32_t last_tick = 0u;

    for (int f = 0; f < BENCH_FRAMES; f++) {
        uint64_t t0 = now_us();
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        purr_view_packet pkt;
        if (open_pkt(e, &pkt)) {
            purr_view_diff_update(diff, &pkt);
            last_tick = pkt.tick;
            purr_view_row_iter it;
            purr_view_row_delta delta;
            uint32_t modified = 0u;
            purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, xform_t->id);
            while (purr_view_diff_rows_next(&it, &delta)) {
                if (delta.change == PURR_VIEW_ROW_MODIFIED) modified++;
            }
            last_modified = modified;
            if (f == BENCH_FRAMES - 1) {
                purr_view_section msec, rsec;
                if (purr_view_packet_component(&pkt, mover_t->id, &msec)) moving_count = msec.count;
                if (purr_view_packet_component(&pkt, rest_t->id, &rsec)) resting_count = rsec.count;
            }
        }
        times[f] = now_us() - t0;
    }
    purr_view_diff_free(diff);

    if (moving_count != 500u || resting_count != 500u) {
        char buf[128];
        snprintf(buf, sizeof buf, "expected 500 moving + 500 resting entities, got %u + %u", moving_count, resting_count);
        return fail_msg("C11", buf);
    }
    if (last_modified != 500u) {
        char buf[128];
        snprintf(buf, sizeof buf, "expected exactly 500 modified Transform rows (resting skipped), got %u", last_modified);
        return fail_msg("C11", buf);
    }

    qsort(times, BENCH_FRAMES, sizeof(uint64_t), cmp_u64);
    uint64_t least_us = times[0];
    uint64_t quarter_us = times[BENCH_FRAMES / 4];
    uint64_t median_us = times[BENCH_FRAMES / 2];

    printf("bench(godot-csharp): %d frames (%u moving, %u resting): least %llu us, quarter %llu us, median %llu us\n",
           BENCH_FRAMES, moving_count, resting_count,
           (unsigned long long)least_us, (unsigned long long)quarter_us, (unsigned long long)median_us);
    printf("PURR_CONFORMANCE {\"scenario\":\"C11_frame_perf\",\"frontend\":\"godot-csharp\",\"pass\":true,\"ticks\":%u,\"metrics\":{\"leastUs\":%llu,\"quarterUs\":%llu,\"medianUs\":%llu,\"moving\":%u,\"resting\":%u}}\n",
           last_tick, (unsigned long long)least_us, (unsigned long long)quarter_us, (unsigned long long)median_us,
           moving_count, resting_count);
    return 0;
}

int main(int argc, char **argv)
{
    const char *scenario = NULL;
    const char *library_dir = NULL;
    const char *relay = NULL;
    const char *room = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) scenario = argv[++i];
        else if (strcmp(argv[i], "--library-dir") == 0 && i + 1 < argc) library_dir = argv[++i];
        else if (strcmp(argv[i], "--relay") == 0 && i + 1 < argc) relay = argv[++i];
        else if (strcmp(argv[i], "--room") == 0 && i + 1 < argc) room = argv[++i];
    }
    if (!scenario || !library_dir) {
        fprintf(stderr, "usage: purr_godot_csharp_embed_host --scenario <C01|C02|C03|C04|C07_host|C07_join|C08|C09|C11> --library-dir <dir> [--relay <url>] [--room <code>]\n");
        return 2;
    }

    char prog[] = "purr_godot_csharp_embed_host";
    char start[] = "--start"; // Each scenario is of the match it starts alone, and opens or leaves from there
    char hosting[] = "--hosting", player[] = "player"; // C07's room is this process's own, on the relay the test runs
    char *e_argv[] = {prog, start, hosting, player};
    purr_embed_desc desc = {0};
    desc.library_dir = library_dir;
    desc.argc = 4;
    desc.argv = e_argv;
    desc.relay = relay;

    purr_embed *e = purr_embed_create(&desc);
    if (!e) {
        drain_logs(NULL);
        return fail_msg(scenario, "purr_embed_create failed");
    }

    uint32_t jsz = 0u;
    const char *json = purr_embed_schema(e, &jsz);
    char err[256] = {0};
    purr_view_schema *s = json ? purr_view_schema_parse(json, jsz, err, sizeof err) : NULL;
    if (!s) {
        fprintf(stderr, "schema error: %s\n", err);
        purr_embed_destroy(e);
        return fail_msg(scenario, "purr_view_schema_parse failed");
    }

    int rc = 2;
    if (strcmp(scenario, "C01") == 0) rc = run_c01(e, s);
    else if (strcmp(scenario, "C02") == 0) rc = run_c02(e, s);
    else if (strcmp(scenario, "C03") == 0) rc = run_c03(e, s);
    else if (strcmp(scenario, "C04") == 0) rc = run_c04(e, s);
    else if (strcmp(scenario, "C07_host") == 0) rc = run_c07(e, s, true, NULL);
    else if (strcmp(scenario, "C07_join") == 0) rc = run_c07(e, s, false, room);
    else if (strcmp(scenario, "C08") == 0) rc = run_c08(e, s);
    else if (strcmp(scenario, "C09") == 0) rc = run_c09(e, s);
    else if (strcmp(scenario, "C11") == 0) rc = run_c11(e, s);
    else fprintf(stderr, "unknown scenario '%s'\n", scenario);

    purr_view_schema_free(s);
    purr_embed_destroy(e);
    return rc;
}
