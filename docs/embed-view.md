# Embed View Reader & Command Encoder

Engine-agnostic C17 library (`platform/include/purr/embed_view.h`, `platform/src/embed_view.c`) for native hosts (Godot, Unreal, C/C++/Rust) reading `purr_embed_view` packets, parsing `purr_embed_schema` JSON, diffing entity/component rows, and encoding `purr_embed_command` payloads with zero heap allocations per frame.

## Usage

```c
#include "purr/embed.h"
#include "purr/embed_view.h"

// Once per build / hot-reload layout:
uint32_t schema_size = 0;
const char *schema_json = purr_embed_schema(e, &schema_size);
purr_view_schema *schema = purr_view_schema_parse(schema_json, schema_size, err, sizeof err);
const purr_view_type *pos_t = purr_view_schema_find_type(schema, "Transform");
const purr_view_field *pos_f = purr_view_type_find_field(pos_t, "position", NULL);
purr_view_diff *diff = purr_view_diff_create(schema);
purr_view_command_builder cmd = {0};

// Each frame (zero heap allocations in steady state):
uint32_t pkt_size = 0;
const uint8_t *raw = purr_embed_view(e, &pkt_size);
purr_view_packet pkt;
if (purr_view_diff_open(diff, &pkt, raw, pkt_size, err, sizeof err)) {
    purr_view_diff_update(diff, &pkt);
    purr_view_row_iter it;
    purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, pos_t->id);
    purr_view_row_delta row;
    while (purr_view_diff_rows_next(&it, &row)) {
        if (row.change != PURR_VIEW_ROW_REMOVED) {
            purr_float3 p;
            purr_view_read_float3(row.value, row.stride, pos_f->offset, &p);
        }
    }
    purr_view_event_iter eit;
    purr_view_event_iter_begin(&eit, &pkt);
    purr_view_event ev;
    while (purr_view_event_iter_next(&eit, &ev)) { /* dispatch ev */ }
}

// Sending a typed command (defaults + overrides + UTF-8/list tail). A value of the program's own language, whatever it
// holds, is written by its shape instead: Writing a value, below.
const uint8_t *payload = NULL;
uint32_t payload_size = 0;
if (purr_view_cmd_begin_named(&cmd, schema, "Rename")
    && purr_view_cmd_set_cstr(&cmd, "name", "hero")
    && purr_view_cmd_finish(&cmd, &payload, &payload_size)) {
    purr_embed_command(e, cmd.type->id, 0, 0, payload, payload_size);
}

purr_view_cmd_free(&cmd);
purr_view_diff_free(diff);
purr_view_schema_free(schema);
```

## Rooms

A match opened with no port, and one joined by a code, is in a Consensus room: no player hosts it, and it goes on when any of
them leaves. For a match on the machine of the player who opens it, put `--hosting player` in `purr_embed_desc.argv`.
`purr_embed_consensus_refusal` says why a game can't have Consensus rooms.

- **In what you release**, rooms need a project's key and a registered build, below.
- **While you develop**, leave `project_key` out and call `purr_embed_consensus_registers(e, true)` once the embed is made.
  Its rooms are for testing, last an hour, and need nothing registered. Never do this in a release.

## The player's camera

Every input carries the camera of the player it's from. A replay shows the match through their eyes with it, and
simulated code reads it with `PurrPlayerCamera.Of(player)`. Say yours before each frame, or both have none:

```c
purr_embed_player_camera(e, x, y, z,                 // Where it is, in your engine's own axes, in metres
                         pitch, yaw, roll,           // Degrees, in YXZ order, of a turn that looks along +z with +y up
                         fov, width / height,        // The vertical field of view in degrees, and the screen's shape
                         near_clip, far_clip, 0.0f,  // Its planes in metres; the last is half an orthographic view's height
                         false);                     // Whether it's orthographic
purr_embed_frame(e, seconds, &input, width, height);
```

A replay is shown in Unity's world: metres, y up, z forward, left-handed. If your engine's is another, say which in the
game's settings, or its replays are mirrored, on their side or the wrong size:

| Setting | Say it when |
|---|---|
| `rightHanded = true;` | Your z goes the other way, as in Godot, Three.js and OpenGL |
| `yDown = true;` | Your y goes down, as on a screen |
| `zUp = true;` | Your z is up and your x forward, as in Unreal |
| `meter = 100;` | A metre is this many of your units |

## Building what you ship

Link the game to a PurrNet project (free, on purrnet.dev) and build the release with its public key:

```sh
# The publisher token, from the project's Relay page. Keep it out of the game and the repository.
export PURR_CONSENSUS_PUBLISHER_TOKEN=pcp_...
purr unity game -o build --release --project pk_pub_...   # A native engine; --web, --android, --ios or --linux for another system
purr web game -o src/game --release --project pk_pub_...  # A page of your own, without @purrnet/vite
```

This registers the build, which Consensus rooms of a project need, and sends purrnet.dev the simulation and the assets it
reads, never the engine's own code or art. With that file a match can be played again and its result checked. Without a
token nothing is built. If purrnet.dev can't be reached or refuses, the build is there, and purr says why and exits with 1.

Give the running game the same key: `purr_embed_desc.project_key`, or `projectKey` in `Simulation.load`.
Rebuild with `--project` after any change to the simulation, since that is another build. For a build made earlier, use
`purr register build --project pk_pub_... --platform windows --replay game`.

## API Surface

| Area | Types & entry points |
|---|---|
| Schema | `purr_view_schema_parse`, `purr_view_schema_free`, `purr_view_schema_type`, `purr_view_schema_find_type`, `purr_view_schema_find_type_kind`, `purr_view_schema_find_command`, `purr_view_schema_find_worker`, `purr_view_schema_find_event`, `purr_view_schema_find_enum`, `purr_view_schema_find_prefab`, `purr_view_schema_find_scene`, `purr_view_type_find_field`, `purr_view_enum_value`, `purr_view_enum_name` |
| Packet | `purr_view_packet_open`, `purr_view_packet_entity`, `purr_view_packet_entity_component_mask`, `purr_view_section_iter_*`, `purr_view_packet_find_section`, `purr_view_packet_component`, `purr_view_packet_component_local`, `purr_view_packet_singleton`, `purr_view_packet_singleton_local`, `purr_view_packet_strings`, `purr_view_packet_events`, `purr_view_section_row`, `purr_view_section_value_for_entity`, `purr_view_section_singleton_value`, `purr_view_event_iter_*` |
| Values | `purr_view_read_{bool,u8,i8,i16,u16,i32,u32,i64,u64,f32,f64,float2,float3,float4,quaternion,int2,int3,int4,color,entity}`, `purr_view_packet_string_entry`, `purr_view_read_{string,list}`, `purr_view_read_field_{string,list}`, `purr_view_list_at` |
| Frame diff | `purr_view_diff_{create,set_schema,reset,free,open,update,packet,spawned,gone,prev_row,find_entity,entity_changed,section,rows_begin,rows_next,singleton_changed}` |
| Shapes | `purr_view_shape` (`purr_view_field.shape`, `purr_view_schema.shapes`): what a value is and holds |
| Writing a value | `purr_view_write_{begin,field,next,next_field,nothing,bool,int,float,text,entity,lanes,bytes,items,pairs,struct,packed,packed_bytes,refuse,missing}` |
| Commands and a worker's inputs | `purr_view_cmd_{begin,begin_named,finish,free,value,add_entry}`, `purr_view_cmd_set_{bool,u8,i32,u32,i64,u64,f32,f64,float2,float3,float4,quaternion,int2,int3,int4,color,entity,enum,enum_name,string,cstr,list,bytes}` (and `*_at` by field index) |

## Writing a value

A command's values, a worker's inputs and the player's input, given as an engine's own values, nested as they come. The
engine walks what it was handed and says each part; the writer knows what is wanted next and where it goes
(`godot/extension/purr_godot.c`'s `give`, `unreal/native/purr_unreal.c`'s `put`):

```c
purr_view_writer w;
purr_view_cmd_begin_named(&cmd, schema, "Buy");
purr_view_write_begin(&w, &cmd, "command `Buy`", label, NULL); // `label`: what this engine calls a value of a shape
purr_view_write_field(&w, 0);
purr_view_write_items(&w, 2);                                  // A list of two, which ends with its second
purr_view_write_int(&w, 3);
purr_view_write_int(&w, 4);
if (!purr_view_cmd_finish(&cmd, &payload, &payload_size)) say(w.why);
```

A call is false once something is wrong, and so is each after it. `why` is one sentence, the same in every engine, with
where in the value it is:

- "command `Buy` takes a Vector3 for `stops[1].at`, not a String"
- "command `Buy` takes an int from 0 to 255 for `slots[2]`, not 300"
- "command `Buy` was given no `stops[0].at`: a `Stop` needs each of its fields"
- "command `Buy` was given text for `said` that isn't UTF-8"
- "command `Buy` takes a `Grid2<byte>` for `cells`, which can't be given from here. Take a list, and fill the grid from it, in its place"

The web and GDScript on it write in their own language, by the same shapes and with the same sentences (`values.ts`,
`purr_schema.gd`). Unity and Unreal's reflected fields have
typed codecs.

## Rules

- `purr_view_schema_parse` uses `engine/include/purr/json.h` (`purr_json`), resets thread-local scratch on exit, validates ABI/hex/field bounds/indices, and stores strings and descriptors in a single arena freed by `purr_view_schema_free`.
- `purr_view_schema_find_type` returns the component rather than its same-named `placement`; use `purr_view_schema_find_type_kind` to query a `placement` directly.
- An enum in the schema says the bytes one of its values takes (`"size"`, `purr_view_enum.size`: 1, 2 or 4, as `: byte` or `: ushort` keeps it). A field says its own, but a map's keys and values and a set's are packed at their type's size, which its name alone doesn't say.
- `per_entity` is true for `component`, `placement`, and a component's `local` fields type (and respects an explicit `"perEntity"` JSON boolean if present).
- `purr_view_packet_open` validates magic (`TIDV`), version (`PURR_PACKET_VERSION`), declared size, entity table/parent bounds, every section header/payload/row index, every `STRINGS` entry range, and every `EVENTS` record header and target row. Malformed or truncated input returns `false` with no out-of-bounds read.
- Parent and component row checks accumulate failures so the compiler can check several references together. Only an invalid table needs a second pass to identify the first bad row for the error message.
- All value readers check `offset + size <= value_size` without overflow and read via `memcpy`, so unaligned buffers are safe under UBSan.
- `purr_view_diff` double-buffers packet bytes and generation-stamps its lookup/mark arrays, performing zero heap allocations per frame once warmed up.
- For the same game and entity count, equal entity bytes let the differ reuse row
  identities and the entity lookup table. If just flags or parents change, the ordinary comparison
  still detects the same row order. Both paths skip the departure scan and byte-identical component
  sections without handles. A reset preserves generation counters so an old section cannot reappear.
- Rows keep their order from a packet to the next but for the few that came, left or changed
  archetype, so an entity's previous row is looked for just after the last one found (`ROWS_AHEAD` places), and a
  component's row as far on as the last one was. A table of all the previous rows is made only for a row that isn't
  there, and not for an entity whose `birth` is after all of the previous packet's, which wasn't in it. Rows in their old order
  with their old bytes are passed `ROWS_BLOCK` at a time. `purr_perf_view_diff` times it.
- What a packet says is the last one's, by its stamps, isn't read again: `purr_view_diff_open` doesn't check
  its rows, `purr_view_diff_update` doesn't copy it into a buffer that has it nor compare the entities, and a component's
  iterator is done at once. A stamp is one writer's, so a differ is given one writer's packets (`purr_embed_view`'s, or
  `purr_embed_view_verified`'s); one that starts to read another's is reset first. `purr_view_section.stamp` is a
  section's own, for a host that keeps something worked out from one.
- When `purr_view_diff` has a schema, a row of a type that holds `STRINGS` handles is compared by what they name and not by their numbers, wherever they are: in a list, a map's keys and values, a set, a struct, a fixed array, or one of these in another. Which hold any is the shape's own (`handles`), and a field with none is compared by its bytes.
- If `game_hash` changes between frames (hot reload), `purr_view_diff` retires all previous entities and reports all current rows as `PURR_VIEW_ROW_ADDED` without comparing mismatched layouts.
- `purr_view_command_builder` initializes each command from its schema `defaults` (or zeros), rejects non-command types, mismatched field kinds/sizes, and invalid UTF-8, omits the tail when no non-empty strings or lists are written, and emits `{u32 count, {u32 offset, u32 length}[], bytes}` (8-byte aligned entries) otherwise. It begins a worker's inputs too (a type of kind `work`, `"<worker>.inputs"`, which `"workers"` in the schema names with its result's).

- **An event for later**: one whose entity the program can't show yet, as its level is loading, is asked for
  again by its place among the packet's (`purr_embed_hear_again`), each frame until it can. The next packet has it first,
  with its text and lists and its entity's place then, and `PURR_VIEW_EVENT_AGAIN` beside how it was heard: only what
  shows its entity hears it, as what hears every entity's has. The game keeps those records in the store it heard them
  in, and lets the rest go with the text after them (`purr_packet_heard`), so nothing is kept where none is asked
  for. Those of a match that ended go with it. Unity and Unreal
  load levels in the background; Godot changes scenes at once, and the web has none.
- `purr_view_writer` makes nothing once warmed up: the containers it has begun are in one buffer of the builder's, the
  innermost last, each added after the value as its last item is said. Values nest up to `PURR_VIEW_WRITE_DEPTH` (32).

## Not built

- Writing a grid. The `purr_view_cmd_set_*` setters take plain values, strings and plain lists: what nests goes through a
  `purr_view_writer`.

## Tests

- `purr_godot_csharp_crowd` times the native reader and the runner separately over 240 frames of 10,000 moving position and velocity pairs. It also checks that a retained query sees the latest positions and only the spawner takes a node slot.
- `purr_platform_embed_view` (`platform/tests/embed_view.c`):
  - `embed_view_schema_from_real_game`
  - `embed_view_packet_real_game_and_events`
  - `embed_view_command_builder_real_game`
  - `embed_view_all_types_and_command_defaults`
  - `embed_view_diff_entities_and_changed_rows`
  - `embed_view_diff_finds_what_a_walk_finds` (600 packets of entities that come, leave, move and come back in
    random places: every row, arrival, departure and changed component row beside an exhaustive search's)
  - `embed_view_diff_stable_entity_table_and_transitions`
  - `embed_view_reference_bounds`
  - `embed_view_malformed_and_truncated_safety`
- `purr_platform_embed_shapes` (`platform/tests/embed_shapes.c`): every kind of value read and written, nested, and each
  refusal's sentence.
- `purr_platform_embed_crowd`'s `embed_crowd_frames`: every packet of a match read by its stamps and, by a second differ,
  without any gives the same rows changed.
- `purr_platform_embed_held` (`platform/tests/embed_held.c`): text in maps, sets, lists of lists, structs and arrays that
  changes at the same handle is another row, and the same text at another handle isn't.
