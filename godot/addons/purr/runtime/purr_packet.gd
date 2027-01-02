## A frame's view packet (purr/embed_game.h), read by the game's schema: each entity with its components' values as
## Godot's (float3 a Vector3, quaternion a Quaternion), keyed by the schema's names. Read once a frame by PurrRunner.
class_name PurrPacket
extends RefCounted

# The packet's numbers (engine/include/purr/embed_game.h)
# <embed_api packet>
const MAGIC := 0x56444954
const VERSION := 6
const HEADER := 48
const ENTITY := 32
const SECTION := 24
const EVENT := 40
const EVENT_AGAIN := 4
const NONE := 0xFFFFFFFF
const AGAIN := 2147483648
const BYTES := 512
const TYPES := 32
const SENT := 0
const NO_MATCH := 1
const TOO_BIG := 2
const TOO_OFTEN := 3
const TOO_MANY := 4
const NO_RELAY := 5
const IN_MATCH := 1
const ENTITY_OWNED_BY_ME := 1
const ENTITY_OWNED := 2
const ENTITY_LOCAL := 4
const EVENT_PREDICTED := 1
const EVENT_VERIFIED := 2
# A section's kind (purr_packet_kind)
const COMPONENT := 1
const SINGLETON := 2
const COMPONENT_LOCAL := 3
const SINGLETON_LOCAL := 4
const STRINGS := 5
const EVENTS := 6
# An event's flags: heard as this machine ran the tick, and once the server confirmed it
const HEARD_PREDICTED := 1
const HEARD_VERIFIED := 2
# </embed_api>

## The tick shown and the one the server confirmed, and how far the frame is between two ticks
var tick: int
var verified_tick: int
var alpha: float
var in_match: bool
var _lazy_sim: Object = null
var _lazy_schema: PurrSchema = null
var _materialized := true
var _entities: Array[Dictionary] = []
var _singletons: Dictionary = {}
var _events: Array[Dictionary] = []
var _bytes := PackedByteArray()   # The packet itself, whose text and lists are read when a value's are
var _strings_count := -1          # How many of them it has (-1: not looked for yet), and where they are
var _strings_at := 0
var _strings_end := 0
## [{birth, lineage, flags, prefab, parent, components: {name: {field: value}}}]
var entities: Array[Dictionary]:
	get:
		_materialize()
		return _entities
	set(value):
		_materialized = true
		_entities = value
## {name: {field: value}}
var singletons: Dictionary:
	get:
		_materialize()
		return _singletons
	set(value):
		_materialized = true
		_singletons = value
## The match's events this machine heard since the last packet, in the order heard:
## [{name, flags, tick, birth, lineage (the entity it was sent to; zeros: the world), fields: {field: value}}]
var events: Array[Dictionary]:
	get:
		_materialize()
		return _events
	set(value):
		_materialized = true
		_events = value
## Why the packet couldn't be read, "" when it was
var error := ""


## Updates header fields cheaply from the C view-step diff without decoding full entity Dictionaries until accessed.
func _set_header(sim: Object, sc: PurrSchema, p_tick: int, p_verified: int, p_alpha: float, p_in_match: bool) -> void:
	tick = p_tick
	verified_tick = p_verified
	alpha = p_alpha
	in_match = p_in_match
	error = ""
	_lazy_sim = sim
	_lazy_schema = sc
	_materialized = false


func _materialize() -> void:
	if _materialized:
		return
	_materialized = true
	_entities = []
	_singletons = {}
	_events = []
	if _lazy_sim != null and _lazy_schema != null and _lazy_sim.is_running():
		var full := read(_lazy_sim.view(), _lazy_schema)
		_entities = full._entities
		_singletons = full._singletons
		_events = full._events
		error = full.error


static func read(bytes: PackedByteArray, schema: PurrSchema) -> PurrPacket:
	var p := new()
	p._bytes = bytes
	if bytes.is_empty():
		return p
	if bytes.size() < HEADER or bytes.decode_u32(0) != MAGIC:
		p.error = "Purr: the game sent invalid view data. Build the game again."
		return p
	if bytes.decode_u32(4) != VERSION:
		p.error = "Purr: the game sends view data version %d, and this addon reads %d. Update the addon and build the game again." % [bytes.decode_u32(4), VERSION]
		return p
	p.in_match = (bytes.decode_u32(20) & 1) != 0
	p.tick = bytes.decode_u32(24)
	p.verified_tick = bytes.decode_u32(28)
	p.alpha = bytes.decode_float(32)
	var count := bytes.decode_u32(36)
	var sections := bytes.decode_u32(40)
	if HEADER + count * ENTITY > bytes.size():
		p.error = "Purr: the view data is too short for its %d entities. Build the game again." % count
		return p
	var into := p._entities   # Not by `entities`, which looks each time whether they are read yet
	into.resize(count)
	for i in count:
		var at := HEADER + i * ENTITY
		into[i] = {
			"birth": bytes.decode_u64(at), "lineage": bytes.decode_u64(at + 8), "flags": bytes.decode_u32(at + 16),
			"prefab": bytes.decode_u32(at + 20), "parent": bytes.decode_u32(at + 24), "components": {},
		}
	var at := _align8(HEADER + count * ENTITY)
	for s in sections:
		if at + SECTION > bytes.size():
			p.error = "Purr: the view data ends inside section %d. Build the game again." % s
			return p
		var kind := bytes.decode_u32(at)
		var type := bytes.decode_u32(at + 4)
		var n := bytes.decode_u32(at + 8)
		var stride := bytes.decode_u32(at + 12)
		var size := bytes.decode_u32(at + 16)
		var body := at + SECTION
		var t: Dictionary = schema.type_at(type)
		if kind >= COMPONENT and kind <= SINGLETON_LOCAL and not t.is_empty():
			var name: String = _owner_name(schema, t, kind)
			var rows := kind == COMPONENT or kind == COMPONENT_LOCAL
			var values := _align8(body + n * 4) if rows else body
			if not rows:
				var value := schema._decode(bytes, values, t, p, PurrSchema.WHOLE | PurrSchema.OWN)
				if p.singletons.has(name):
					p.singletons[name].merge(value, true)
				else:
					p.singletons[name] = value
			else:
				for r in n:
					var row := bytes.decode_u32(body + r * 4)
					if row < count:
						var components: Dictionary = into[row].components
						var value := schema._decode(bytes, values + r * stride, t, p, PurrSchema.WHOLE | PurrSchema.OWN)
						if components.has(name):
							components[name].merge(value, true)
						else:
							components[name] = value
		elif kind == EVENTS:
			var r := body
			for i in n:
				if r + EVENT > body + size:
					p.error = "Purr: the view data ends inside event %d. Build the game again." % i
					return p
				var record := bytes.decode_u32(r)
				var et: Dictionary = schema.type_at(bytes.decode_u32(r + 4))
				if not et.is_empty():
					p.events.append({"name": et.get("name", ""), "flags": bytes.decode_u32(r + 8),
						"tick": bytes.decode_u32(r + 12), "birth": bytes.decode_u64(r + 16),
						"lineage": bytes.decode_u64(r + 24), "fields": schema._decode(bytes, r + EVENT, et, p)})
				if record < EVENT:
					p.error = "Purr: the view data has an event of only %d bytes. Build the game again." % record
					return p
				r += record
		at = _align8(body + size)
	return p


## What a worker returned (PurrWebSimulation.work_result): its result's packet has one singleton, of the worker's
## result type, whose `value` it is. [whether it could be read, the value]: text a String, a map a Dictionary, and each
## list in it a packed array where Godot has one of its elements. A list that is the value itself is an Array instead
## where `lists` is 0 or a Variant type (of that type), and one of bools is bytes otherwise; so is any where it is -2.
static func read_result(bytes: PackedByteArray, schema: PurrSchema, lists := -1) -> Array:
	if schema == null or bytes.size() < HEADER or bytes.decode_u32(0) != MAGIC or bytes.decode_u32(4) != VERSION:
		return [false, null]
	var p := new()
	p._bytes = bytes
	var at := _align8(HEADER + bytes.decode_u32(36) * ENTITY)
	for s in bytes.decode_u32(40):
		if at + SECTION > bytes.size():
			return [false, null]
		var t: Dictionary = schema.type_at(bytes.decode_u32(at + 4)) if bytes.decode_u32(at) == SINGLETON else {}
		if t.get("kind", "") == "work":
			for f: Dictionary in t.get("fields", []):
				if f.name == "value" and at + SECTION + int(f.offset) + int(f.size) <= bytes.size():
					return [true, _result(bytes, at + SECTION + int(f.offset), f, p, schema, lists)]
		at = _align8(at + SECTION + bytes.decode_u32(at + 16))
	return [false, null]


static func _result(bytes: PackedByteArray, at: int, f: Dictionary, packet: PurrPacket, schema: PurrSchema, lists: int) -> Variant:
	var plain := schema._is_plain_list(f)
	if lists >= 0 and plain:
		var made: Array = schema._field(bytes, at, f, packet, PurrSchema.ARRAYS)
		return Array(made, lists, &"", null) if lists > 0 else made
	return schema._field(bytes, at, f, packet, PurrSchema.WHOLE | (PurrSchema.BOOLS if plain or lists == -2 else 0))


# What `handle` names in the packet's STRINGS, which it has after the values with one: looked for once, by the first
func _entry(handle: int) -> PackedByteArray:
	if handle <= 0:
		return PackedByteArray()
	if _strings_count < 0:
		_find_strings()
	if handle > _strings_count:
		return PackedByteArray()
	var at := _strings_at + (handle - 1) * 8
	var start := _strings_at + _strings_count * 8 + _bytes.decode_u32(at)
	var end := start + _bytes.decode_u32(at + 4)
	return _bytes.slice(start, end) if end <= _strings_end else PackedByteArray()


func _find_strings() -> void:
	_strings_count = 0
	var at := _align8(HEADER + _bytes.decode_u32(36) * ENTITY)
	for i in _bytes.decode_u32(40):
		if at + SECTION > _bytes.size():
			return
		var size := _bytes.decode_u32(at + 16)
		if _bytes.decode_u32(at) == STRINGS:
			var count := _bytes.decode_u32(at + 8)
			if count * 8 <= size and at + SECTION + size <= _bytes.size():
				_strings_count = count
				_strings_at = at + SECTION
				_strings_end = _strings_at + size
			return
		at = _align8(at + SECTION + size)


## A section of local fields names the component or singleton they're of
static func _owner_name(schema: PurrSchema, t: Dictionary, kind: int) -> String:
	if kind == COMPONENT_LOCAL or kind == SINGLETON_LOCAL:
		return schema.local_owner(t.get("name", ""))
	return t.get("name", "")


static func _align8(n: int) -> int:
	return (n + 7) & ~7
