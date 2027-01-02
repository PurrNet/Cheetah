## A web export's simulation: Purr's own program in the page (`purr-game.js`, built by `purr unity --web`), as
## `PurrSimulation` is the extension's on desktop, Android and iOS, so `PurrRunner` drives either. The page has the
## program as `Purr.host` (platform/web/purr.js): what's here copies bytes to and from it, and reads them.
class_name PurrWebSimulation
extends Object

# <embed_api abi>
const EMBED_ABI := 75
# </embed_api>
const TEXT_MAX := 32

# Where the fields of purr/embed.h's structs are, in bytes
# <embed_api layouts>
class _InputAt: # purr_embed_input
	const SIZE := 748
	const KEYS := 0
	const MOUSE_X := 16
	const MOUSE_Y := 20
	const WHEEL_X := 24
	const WHEEL_Y := 28
	const MOVED_X := 32
	const MOVED_Y := 36
	const MOUSE_BUTTONS := 40
	const MOUSE_LOCKED := 44
	const GAMEPAD := 45
	const TOUCHSCREEN := 46
	const LEFT_X := 48
	const LEFT_Y := 52
	const RIGHT_X := 56
	const RIGHT_Y := 60
	const LEFT_TRIGGER := 64
	const RIGHT_TRIGGER := 68
	const GAMEPAD_BUTTONS := 72
	const TEXT_COUNT := 76
	const TEXT := 80
	const TOUCH_COUNT := 208
	const TOUCHES := 212
	const KEYS_PRESSED := 724
	const MOUSE_PRESSED := 740
	const GAMEPAD_PRESSED := 744

class _StatusAt: # purr_embed_status
	const SIZE := 480
	const STATE := 0
	const REASON := 4
	const PLAYER := 8
	const PING_MS := 12
	const VERIFIED_TICK := 16
	const PREDICTED_TICK := 20
	const DELAY_TICKS := 24
	const RESYNCS := 28
	const WORLD_RESENDS := 32
	const REPAIRS := 36
	const SENT_BYTES := 40
	const RECEIVED_BYTES := 48
	const SERVER := 56
	const OPEN := 57
	const CONSENSUS := 58
	const ROOM := 60
	const REGION := 124
	const MESSAGE := 188
	const QUIT := 444
	const START_HELD := 445
	const MATCH := 446
	const DISCONNECTS := 448
	const AGAIN_TICKS := 452
	const SENT_RATE := 456
	const RECEIVED_RATE := 460
	const AGAIN_RATE := 464
	const AHEAD_TICKS := 468
	const JOIN_PROGRESS := 472

class _SessionEventAt: # purr_embed_session_event
	const SIZE := 336
	const KIND := 0
	const NUMBER := 4
	const REQUEST := 8
	const OK := 12
	const ROOM := 16
	const TEXT := 80

class _TravelAt: # purr_embed_travel
	const SIZE := 336
	const STATE := 0
	const FIRST := 4
	const KEPT := 8
	const LAST := 12
	const SHOWN := 16
	const TICK_RATE := 20
	const CHECKED := 24
	const DIFFERS := 28
	const UNREADABLE := 32
	const PLAYING := 36
	const OTHER_BUILD := 37
	const BACKGROUND := 38
	const FOLLOWED := 39
	const HASH := 40
	const EXPECTED := 48
	const GOT := 56
	const WHY := 64
	const REFUSED := 192
	const FIELDS_RESET := 320
	const ENTITIES_DROPPED := 324
	const TASKS_DROPPED := 328
	const CAN := 332

class _CheckpointAt: # purr_embed_checkpoint
	const SIZE := 788
	const TICK := 0
	const FIELDS_RESET := 4
	const ENTITIES_DROPPED := 8
	const TASKS_DROPPED := 12
	const CONVERTED := 16
	const REOPEN := 17
	const LOST := 20
	const SAID := 276

class _ProfileTotalsAt: # purr_embed_profile_totals
	const SIZE := 48
	const TICKS := 0
	const TICKS_AGAIN := 4
	const ROLLBACKS := 8
	const SYSTEMS_MS := 16
	const AFTER_MS := 24
	const AGAIN_MS := 32
	const ROLLBACK_MS := 40

class _NetworkAt: # purr_embed_network
	const SIZE := 276
	const ASK := 0
	const SERIAL := 4
	const PORT := 8
	const DATAGRAM := 12
	const SUPPLIED := 16
	const CONNECTED := 17
	const MOVED := 18
	const MIGRATES := 19
	const TEXT := 20
# </embed_api>

# Bytes go into the page as base64 and come out of it as they are, as JavaScriptBridge takes and gives them
const _JS_BRIDGE := """
window.__purrGodot = window.__purrGodot || {
	started: false,
	bytes: function (b64) {
		var text = atob(b64), out = new Uint8Array(text.length);
		for (var i = 0; i < out.length; i++) out[i] = text.charCodeAt(i);
		return out;
	},
	start: function (args, projectKey) {
		var p = window.Purr;
		if (this.started) return 'Purr: close the running Web simulation before opening another.';
		if (!p || !p.start || !p.host) {
			return 'Purr: this page has no purr-game.js, or another version\\'s. Export the project again with the Cheetah plugin enabled, and upload all of its files.';
		}
		p.arguments = args;
		if (p.reopen) p.reopen();
		p.projectKey = projectKey;
		this.started = true;
		p.start().catch(function () {}); // Purr.host.failure() says why
		return '';
	},
	close: function () {
		if (this.started && window.Purr.dispose) window.Purr.dispose();
		this.started = false;
	},
	// `width` bytes at `offset` of each row of the frame's section of `type`, one after another. `at`: a packet's sizes
	// (PurrPacket): its header, an entity, a section's header, and the number of the kind of section
	column: function (type, offset, width, at) {
		var packet = window.Purr.host.view(), v = packet && new DataView(packet.buffer, packet.byteOffset, packet.length);
		var section = v && packet.length >= at[0] ? (at[0] + v.getUint32(36, true) * at[1] + 7) & ~7 : 0;
		for (var left = section && v.getUint32(40, true); left > 0; left--) {
			var rows = section + at[2], count = v.getUint32(section + 8, true), stride = v.getUint32(section + 12, true);
			if (v.getUint32(section, true) === at[3] && v.getUint32(section + 4, true) === type) {
				var from = ((rows + count * 4 + 7) & ~7) + offset, out = new Uint8Array(count * width);
				if (width === stride) out.set(packet.subarray(from, from + out.length));
				else for (var i = 0; i < count; i++) for (var b = 0; b < width; b++) out[i * width + b] = packet[from + i * stride + b];
				return out;
			}
			section = (rows + v.getUint32(section + 16, true) + 7) & ~7;
		}
		return null;
	},
	// `slots`: where each value is in the bytes, how many of them, its length, stride and shape
	native: function (id, b64, slots) {
		var data = this.bytes(b64);
		var ran = window.Purr.host.native(id, slots.map(function (s) {
			return { data: s[1] ? data.subarray(s[0], s[0] + s[1]) : null, count: s[2], stride: s[3], shape: s[4] };
		}));
		return ran === 1 ? data : null;
	}
};
"""

var _running := false
var _error := ""
var _folder := ""
var _bridge_ready := false
var _input := PackedByteArray()
var _schema: PurrSchema = null
var _bone_names := {}   # an animator's controller: its bones' names, as one Array each frame (the extension's anim_bones_of)
var _schema_text := ""
var _watched_names := PackedStringArray()
var _removed_names := PackedStringArray()   # (_watch_removed)
var _wanted_names := PackedStringArray()
var _want_all := true
var _want_dirty := false
var _behind := false         # What the packet is to have changed since the frame's was written
var _authenticates := false
var _failed := false          # The program stopped for a fault, which `_error` says
var _told := PackedByteArray()   # What became of the session that session_next() gives next (purr_embed_session_event)

# What of the match is shown, which the page's program tells (purr/embed_shown.h): what it's asked to read, each
# [what for, the component's or singleton's name, the type's fields, the names of those, where in what says how an entity
# is shown the node is], and the slots whose entity it has said and not taken back, those that stand for a level true
var _follows := false
var _reads: Array[Array] = []
var _held := {}
var _asked: PurrPacket                # The frame's packet, once _shown_field was asked for something of it
var _asked_ids := PackedInt64Array() # ...and its entities' rows, each four numbers with its birth and lineage first


func _init() -> void:
	_input.resize(_InputAt.SIZE)
	_input.fill(0)


func _ensure_bridge() -> bool:
	if _bridge_ready:
		return true
	if not OS.has_feature("web"):
		_error = "Purr: PurrWebSimulation only works in a web export."
		return false
	JavaScriptBridge.eval(_JS_BRIDGE, true)
	_bridge_ready = true
	return true


# A call of the page's program (platform/web/purr.js, `Purr.host`), written as JavaScript: null while none runs
# A bool of the page's is an int here: ask whether it's true, never whether it equals `true` or `false`
func _host(call: String) -> Variant:
	if not _running or not _bridge_ready:
		return null
	return JavaScriptBridge.eval("window.Purr.host." + call, true)


static func _bytes(value: PackedByteArray) -> String:
	if value.is_empty():
		return "new Uint8Array(0)" # Godot's base64 of nothing is an error
	return "window.__purrGodot.bytes('%s')" % Marshalls.raw_to_base64(value)


# The bytes a call gives, none where it gives null
func _bytes_of(call: String) -> PackedByteArray:
	var bytes: Variant = _host(call)
	return bytes if bytes is PackedByteArray else PackedByteArray()


# The text a call gives, "" where it gives null
func _text_of(call: String) -> String:
	return _bytes_of(call).get_string_from_utf8()


# WebAssembly has its own memory: every value goes in one run of bytes, the result's first, and comes back in it.
func native_call(_path: String, id: int, result: int, values: Array) -> Array:
	if not _ensure_bridge() or values.size() > 8:
		return []
	var count := values.size() + 1
	var frame := PackedByteArray()
	frame.resize(count * 4)
	frame.fill(0)
	var offsets := PackedInt32Array()
	var slots := PackedStringArray()
	for i in range(count):
		var value: Variant = values[i - 1] if i else null
		var kind := typeof(value) if i else result
		var offset := i * 4
		var length := -1
		var shape := 0
		match kind:
			TYPE_NIL:
				if i != 0:
					return []
				slots.append("[0,0,0,0,0]")
				continue
			TYPE_FLOAT:
				shape = 5
				if i:
					frame.encode_float(offset, value)
			TYPE_INT, TYPE_BOOL:
				shape = 1 if kind == TYPE_BOOL else 3
				if i:
					frame.encode_s32(offset, int(value))
			TYPE_PACKED_FLOAT32_ARRAY, TYPE_PACKED_INT32_ARRAY:
				if not i:
					return []
				shape = 5 if kind == TYPE_PACKED_FLOAT32_ARRAY else 3
				length = value.size()
				offset = frame.size()
				for j in range(i - 1):
					if is_same(values[j], value):
						offset = offsets[j]
						break
				if offset == frame.size():
					if offset + length * 4 > 64 * 1024 * 1024:
						return []
					frame.append_array(value.to_byte_array())
			_:
				return []
		var stride := 1 if shape == 1 else 4
		slots.append("[%d,%d,%d,%d,%d]" % [offset, stride * absi(length), length, stride, shape])
		if i:
			offsets.append(offset)
	var output: Variant = JavaScriptBridge.eval("window.Purr && window.Purr.host ? window.__purrGodot.native(%d,'%s',[%s]) : null"
			% [id, Marshalls.raw_to_base64(frame), ",".join(slots)], true)
	if not output is PackedByteArray or output.size() != frame.size():
		return []
	for i in range(values.size()):
		var xs: Variant = values[i]
		if xs is PackedFloat32Array or xs is PackedInt32Array:
			var bytes: PackedByteArray = output.slice(offsets[i], offsets[i] + xs.size() * 4)
			xs.clear()
			if xs is PackedFloat32Array:
				xs.append_array(bytes.to_float32_array())
			else:
				xs.append_array(bytes.to_int32_array())
	match result:
		TYPE_FLOAT: return [output.decode_float(0)]
		TYPE_INT: return [output.decode_s32(0)]
		TYPE_BOOL: return [output[0] != 0]
	return [null]


var _standalone := false


func open_workers(_folder_path: String, _path: String) -> bool:
	if _running or not _ensure_bridge():
		return false
	_standalone = JavaScriptBridge.eval("window.Purr && window.Purr.host ? window.Purr.host.workers.create() : 0", true) == 1
	_running = _standalone
	return _running


func workers_frame() -> void:
	_host("workers.frame()")


var _menu_level := 0


func menu_level(level: int) -> void:
	_menu_level = level


# As in the native extension, the opening belongs to a held start, before a frame or another request.
func _menu_opening() -> void:
	if _menu_level <= 0 or _schema == null:
		return
	var current := _bytes_of("status()")
	if current.size() != _StatusAt.SIZE or current[_StatusAt.START_HELD] == 0:
		return
	var kind := _schema.type_named("Godot.Levels.Begin")
	var payload := PackedByteArray()
	payload.resize(4)
	payload.encode_s32(0, _menu_level)
	if kind < 0 or not _ask("opening", "%d, %s" % [kind, _bytes(payload)]):
		_error = "Purr: could not select the opening level. Rebuild the game."
		push_error(_error)


func open(build_folder: String, arguments: PackedStringArray, tick_rate: int, project_key: String) -> bool:
	if _running:
		_error = "Purr: this PurrWebSimulation is already running a game. Call close() first."
		return false
	if not _ensure_bridge():
		return false
	_folder = build_folder
	_error = ""
	_failed = false
	_want_dirty = true # This program has been told nothing yet
	if _menu_level > 0:
		arguments = arguments + PackedStringArray(["--start-held"])
	var js := "window.__purrGodot.start(%s, %s)" % [JSON.stringify(Array(arguments)), JSON.stringify(project_key)]
	var err := str(JavaScriptBridge.eval(js, true))
	if err != "":
		_error = err
		return false
	_running = true
	if tick_rate > 0:
		_host("keep('tick_rate', %d)" % tick_rate)
	_input.fill(0)
	_reset_diff()
	# Preload schema.json bundled into res://.purr-export/ when available while WASM finishes compiling
	var bundled_schema := build_folder.path_join("schema.json")
	if FileAccess.file_exists(bundled_schema):
		_schema_text = FileAccess.get_file_as_string(bundled_schema)
		_schema = PurrSchema.parse(_schema_text)
	return true


func start(build_folder := "res://.purr-export", arguments := PackedStringArray(), tick_rate := 0, project_key := "") -> bool:
	return open(build_folder, arguments, tick_rate, project_key)


func close() -> void:
	if _running and _bridge_ready:
		JavaScriptBridge.eval("window.Purr.host.workers.destroy()" if _standalone else "window.__purrGodot.close()", true)
	_standalone = false
	_running = false
	_schema = null
	_schema_text = ""
	_bone_names.clear()
	_reset_diff()


func stop() -> void:
	close()


func is_running() -> bool:
	return _running


func exported() -> bool:
	return true


func abi() -> int:
	return EMBED_ABI


func last_error() -> String:
	return _error


func dev_console(line: String, mode: int) -> String:
	return _text_of("console(%s, %d)" % [JSON.stringify(line), mode])


func schema() -> String:
	if _running and _bridge_ready:
		var live := _text_of(_work("schema()"))
		if live != "":
			if live != _schema_text:
				_schema_text = live
				_schema = PurrSchema.parse(_schema_text)
				_bone_names.clear()
				_want_dirty = true
				_follows = false
			return _schema_text
	return _schema_text


func frame(seconds: float, width: float, height: float) -> float:
	if not _running or not _bridge_ready:
		return 0.0
	if _want_dirty:
		_push_view_want()
	_behind = false
	_menu_opening()
	var went: Variant = _host("frame(%s, %s, %s, %s)" % [str(seconds), str(width), str(height), _bytes(_input)])
	if not _failed and went != null and not went:
		_failed = true
		_error = "Purr: " + str(_host("failure().message"))
	# Clear one-frame deltas: wheel, mouse movement, text, touch, presses
	for at: int in [_InputAt.WHEEL_X, _InputAt.WHEEL_Y, _InputAt.MOVED_X, _InputAt.MOVED_Y]:
		_input.encode_float(at, 0.0)
	for at: int in [_InputAt.TEXT_COUNT, _InputAt.TOUCH_COUNT, _InputAt.KEYS_PRESSED, _InputAt.KEYS_PRESSED + 4, _InputAt.KEYS_PRESSED + 8,
			_InputAt.KEYS_PRESSED + 12, _InputAt.MOUSE_PRESSED, _InputAt.GAMEPAD_PRESSED]:
		_input.encode_u32(at, 0)
	return 0.0


# purr_embed_status, with the names purr_godot.c's m_status gives its fields
func status() -> Dictionary:
	var s := _bytes_of("status()")
	if s.size() != _StatusAt.SIZE:
		return {}
	return {
		"state": s.decode_u32(_StatusAt.STATE), "reason": s.decode_u32(_StatusAt.REASON), "player": s.decode_u32(_StatusAt.PLAYER),
		"ping_ms": s.decode_u32(_StatusAt.PING_MS), "verified_tick": s.decode_u32(_StatusAt.VERIFIED_TICK),
		"predicted_tick": s.decode_u32(_StatusAt.PREDICTED_TICK), "delay_ticks": s.decode_u32(_StatusAt.DELAY_TICKS),
		"resyncs": s.decode_u32(_StatusAt.RESYNCS), "world_resends": s.decode_u32(_StatusAt.WORLD_RESENDS), "repairs": s.decode_u32(_StatusAt.REPAIRS),
		"sent_bytes": s.decode_u64(_StatusAt.SENT_BYTES), "received_bytes": s.decode_u64(_StatusAt.RECEIVED_BYTES),
		"server": s[_StatusAt.SERVER] != 0, "open": s[_StatusAt.OPEN] != 0, "consensus": s[_StatusAt.CONSENSUS],
		"room": s.slice(_StatusAt.ROOM, _StatusAt.REGION).get_string_from_utf8(),
		"region": s.slice(_StatusAt.REGION, _StatusAt.MESSAGE).get_string_from_utf8(),
		"message": s.slice(_StatusAt.MESSAGE, _StatusAt.QUIT).get_string_from_utf8(),
		"quit": s[_StatusAt.QUIT] != 0, "disconnects": s.decode_u32(_StatusAt.DISCONNECTS), "again_ticks": s.decode_u32(_StatusAt.AGAIN_TICKS),
		"sent_rate": s.decode_u32(_StatusAt.SENT_RATE), "received_rate": s.decode_u32(_StatusAt.RECEIVED_RATE),
		"again_rate": s.decode_u32(_StatusAt.AGAIN_RATE), "ahead_ticks": s.decode_u32(_StatusAt.AHEAD_TICKS),
		"match": s.decode_u16(_StatusAt.MATCH),
		"join_progress": s.decode_float(_StatusAt.JOIN_PROGRESS),
	}


func view() -> PackedByteArray:
	return _bytes_of("view()")


func packet() -> PackedByteArray:
	return view()


func take_log() -> Array:
	return []


## The components that are told of as an entity has none any more (view_step's [29])
func _watch_removed(names: PackedStringArray) -> void:
	_removed_names = names


func view_want(bits: PackedInt64Array) -> bool:
	var had: Variant = _host("viewWant(0, null)" if bits.is_empty()
			else "viewWant(%d, %s)" % [_schema.types.size() if _schema != null else bits.size() * 64, _bytes(bits.to_byte_array())])
	return true if had else false


func configure_view(wanted_names: PackedStringArray, watched_names: PackedStringArray, want_all: bool) -> bool:
	_wanted_names = wanted_names
	_watched_names = watched_names
	_want_all = want_all
	_want_dirty = true
	_follows = false
	if _running and _bridge_ready:
		_push_view_want()
	return true


func authenticates(on: bool) -> void:
	_authenticates = on
	_keep("authenticates", str(int(on)))


func proof_wanted() -> bool:
	return _authenticates and _ask("proof_wanted") == 1


func prove(proof: PackedByteArray) -> void:
	_ask("prove", _bytes(proof))


func prove_failed(message: String) -> void:
	_ask("prove_failed", JSON.stringify(message) if message != "" else "0")


func check_next() -> Array:
	if not _authenticates:
		return []
	var id: Variant = _host("checkNext()")
	return [int(id), _bytes_of("checkProof()")] if id else []


# A check that broke, which the match says in its own words
func check_failed(id: int) -> bool:
	return _ask("check_answer", "%d, 0, 0, 0" % id) == 1


# An account, or a message and no account
func check_answer(id: int, account: String, message: String) -> bool:
	return _ask("check_answer", "%d, 0, 0, %s" % [id, JSON.stringify(message)] if account == "" else "%d, %s, 0" % [id, _bytes(account.to_utf8_buffer())]) == 1


func _push_view_want() -> void:
	if _schema == null:
		return
	# Asked again until the page's program is there
	_want_dirty = not view_want(PackedInt64Array() if _want_all else _wanted_bits())
	_behind = not _want_dirty


# The frame's packet has what was first asked for since it was written, as the extension's at once: written again by the
# first that reads it
func _catch_up() -> void:
	if _behind:
		_behind = false
		_asked = null
		_asked_ids.clear()
		_ask("view_again")


# A column of a component's rows, or with no field the rows whole, from the frame's packet: packed by the page, and
# brought over in one piece
func component_bytes(type: int, field: int) -> PackedByteArray:
	_catch_up()
	var t := _schema.type_at(type) if _schema != null else {}
	if t.get("kind") != "component" or field >= t.fields.size():
		return PackedByteArray()
	var bytes: Variant = null
	if _running and _bridge_ready:
		bytes = JavaScriptBridge.eval("window.__purrGodot.column(%d, %d, %d, [%d, %d, %d, %d])" % [type,
			int(t.fields[field].offset) if field >= 0 else 0, int(t.fields[field].size) if field >= 0 else int(t.size),
			PurrPacket.HEADER, PurrPacket.ENTITY, PurrPacket.SECTION, PurrPacket.COMPONENT], true)
	return bytes if bytes is PackedByteArray else PackedByteArray()


func component_floats(type: int, field: int) -> PackedFloat32Array:
	return component_bytes(type, field).to_float32_array()


func component_int32s(type: int, field: int) -> PackedInt32Array:
	return component_bytes(type, field).to_int32_array()


func component_vec2s(type: int, field: int) -> PackedVector2Array:
	return component_bytes(type, field).to_vector2_array()


func component_vec3s(type: int, field: int) -> PackedVector3Array:
	return component_bytes(type, field).to_vector3_array()


# A bit for each type the packet is to have, by its place
func _wanted_bits() -> PackedInt64Array:
	var type_count := _schema.types.size()
	var bits := PackedInt64Array()
	bits.resize((type_count + 63) >> 6)
	bits.fill(0)
	var names := {}
	for tname in _wanted_names + _watched_names:
		names[tname] = true
	for i in type_count:
		var t: Dictionary = _schema.types[i]
		var tname: String = t.get("name", "")
		# What the runner reads in every game: the classes' statics, the match's clock, and each signal and view sent
		if names.has(tname) or (t.kind == "singleton" and _is_watched_singleton(tname)) \
				or (t.kind == "event" and (tname.begins_with("Godot.Signals.") or tname.begins_with("Godot.Views."))):
			bits[i >> 6] |= 1 << (i & 63)
			var local := int(t.get("local", -1))
			if local >= 0:
				bits[local >> 6] |= 1 << (local & 63)
	return bits


static func _is_watched_singleton(tname: String) -> bool:
	return tname.ends_with("Statics") or tname == "Time.Scale" or tname == "SceneLoads.Scenes"


# What a read is for, and which place the first of the bodies and Transform an entity has is given in view_step
enum { SCENE, SOURCE, PART, SCENE_OF, BODY_3D, BODY_2D, TRANSFORM, WHEEL, KEPT, POSE, FIELDS, STATICS }
const _PLACE := {BODY_3D: 10, BODY_2D: 12, TRANSFORM: 14, WHEEL: 25}
const _READ := 56    # sizeof(purr_step_read), and what the program's step is made of (purr/embed_shown.h)
const _STEP := 64
const _CAME := 64
const _ROWS := 20
const _HEARD := 40


# One purr_step_read, and what this side does with it: the component `tname`, or what one has of this machine's `own`.
# `shows`: the field it shows an entity by, which is -1 for none, and the one with the entity whose scene that's in.
# `parts`: the fields a place is made of. Nothing where the game has no such type or fields
func _read_of(use: int, tname: String, own := false, shows := [], parts := [], placed := 0) -> PackedByteArray:
	var type := _schema.type_named(tname)
	if own and type >= 0:
		type = int(_schema.type_at(type).get("local", -1))
	var t := _schema.type_at(type)
	var fields := {}
	for f: Dictionary in t.get("fields", []):
		fields[StringName(f.name)] = f
	if t.is_empty() or not fields.has_all(shows + parts):
		return PackedByteArray()
	var read := PackedByteArray()
	read.resize(_READ)
	read.encode_u32(0, type)
	read[4] = 1 if shows.is_empty() else 0
	var start := 0
	var node := 0
	if not shows.is_empty():
		node = int(fields[shows[0]].offset)
		var root := int(fields[shows[1]].offset) if shows.size() > 1 else node
		start = mini(node, root)
		read[6] = 1
		read[7] = shows.size() - 1
		read[8] = maxi(node + 4, root + 16 if shows.size() > 1 else 0) - start
		read.encode_u32(12, start)
		read.encode_u32(16, node)
		read.encode_u32(20, root if shows.size() > 1 else 0)
	read.encode_u32(24, placed)
	read.encode_u32(28, parts.size())
	for i in parts.size():
		read.encode_u32(32 + i * 8, int(fields[parts[i]].offset))
		read.encode_u32(36 + i * 8, int(fields[parts[i]].size))
	_reads.append([use, StringName(tname) if use == FIELDS else tname, t.get("fields", []), fields.keys(), node - start,
			use == FIELDS and not own and _removed_names.has(tname)])
	return read


# Tells the program what the runner shows and reads, by the schema and the watched names there are now. An entity is
# shown by the last of its three, and placed by the first of its bodies and Transform. As shown_class and follow in
# extension/purr_godot.c. -1 while the program loads, and 0 where it has no memory for it
func _follow() -> int:
	_reads.clear()
	var reads := PackedByteArray()
	reads.append_array(_read_of(SCENE, "GodotScene", false, [&"scene"]))
	reads.append_array(_read_of(SOURCE, "GodotSource", false, [&"node"]))
	reads.append_array(_read_of(PART, "Godot.ScenePart" if _schema.type_named("Godot.ScenePart") >= 0 else "GodotPart", false, [&"node", &"root"]))   # (GodotPart: a match's code from before it)
	reads.append_array(_read_of(SCENE_OF, "GodotScene"))
	reads.append_array(_read_of(BODY_3D, "Box3D.Body", false, [], [&"position", &"rotation"], 1))
	reads.append_array(_read_of(BODY_2D, "Box2D.Body", false, [], [&"position", &"angle"], 1))
	reads.append_array(_read_of(TRANSFORM, "Transform", false, [], [&"localPosition", &"localRotation", &"localScale"], 1))
	reads.append_array(_read_of(WHEEL, "GodotWheel", true, [], [&"position", &"rotation"]))
	reads.append_array(_read_of(KEPT, "Animator.Kept"))
	reads.append_array(_read_of(POSE, "Animator.Animated", true))
	for tname in _watched_names:
		reads.append_array(_read_of(FIELDS, tname))
		reads.append_array(_read_of(FIELDS, tname, true))
	for t: Dictionary in _schema.types:
		if t.kind == "singleton" and _is_watched_singleton(t.name):
			reads.append_array(_read_of(STATICS, t.name))
			reads.append_array(_read_of(STATICS, t.name, true))
	return _shown_follow(reads)


# The page's two calls (Purr.host), which godot/tests have the extension answer
func _shown_follow(reads: PackedByteArray) -> int:
	var said: Variant = _ask("shown_follow", "%s, 2" % _bytes(reads))
	return said if said != null else -1


func _shown_step() -> PackedByteArray:
	return _bytes_of("shownStep()")


func _shown_let_go(slot: int) -> void:
	_ask("shown_let_go", str(slot))


# The slot's node was freed, and not by the runner: its entity comes again with the next step
func _let_go(slot: int) -> void:
	_held.erase(slot)
	_shown_let_go(slot)


# A page's game is never built again as it plays
func _rebuilt() -> bool:
	return false


# A slot's entity has a node: it doesn't stand for a level
func _node_slot(slot: int) -> int:
	return -1 if _held.get(slot, true) else slot


# As the extension's (its m_view_step says what each of the 31 is): what changed since the last one
func view_step() -> Array:
	var out: Array = []
	out.resize(31)
	out[0] = _running and not _failed
	_asked = null
	_asked_ids.clear()
	if not out[0]:
		return out
	if _schema == null:
		schema()
	var st := status()
	out[1] = false
	out[2] = 0
	out[3] = 0
	out[4] = 0.0
	out[5] = false
	out[6] = int(st.get("player", 0))
	out[7] = bool(st.get("quit", false))
	out[23] = _session_told()
	out[24] = int(st.get("state", 0)) != 0 and not st.get("server", false)
	if _schema == null:
		return out
	if not _follows:
		var said := _follow()
		if said < 0:
			return out
		_follows = said > 0
		if not _follows:
			_error = "Purr: out of memory while updating the view."
			out[0] = false
			return out
	var step := _shown_step()
	if step.is_empty():
		return out
	out[1] = true
	out[2] = step.decode_u32(8)
	out[3] = step.decode_u32(12)
	out[4] = step.decode_float(16)
	out[5] = step.decode_u32(20) != 0
	var pkt := PurrPacket.new() # The texts and lists of what's said
	pkt._bytes = step
	pkt._strings_at = step.decode_u32(52)
	pkt._strings_count = step.decode_u32(56)
	pkt._strings_end = step.size()

	var gone := PackedInt32Array()
	if step.decode_u32(24) != 0:
		for slot: int in _held:
			if not _held[slot]:
				gone.append(slot)
		_held.clear()
	var at := _STEP + step.decode_u32(28) * 4
	var leaving := step.slice(_STEP, at).to_int32_array() # Each still what an event for it is heard by
	for slot in leaving:
		if _node_slot(slot) >= 0:
			gone.append(slot)
	var came_at := at
	at += step.decode_u32(32) * _CAME
	for i in range(came_at, at, _CAME):
		_held[step.decode_u32(i + 16)] = _reads[step.decode_u32(i + 20)][0] == SOURCE and step.decode_s32(i + 40) < -1
	var owners := PackedInt32Array()
	for i in step.decode_u32(36):
		if _node_slot(step.decode_u32(at + i * 8)) >= 0:
			owners.append(step.decode_u32(at + i * 8))
			owners.append(step.decode_s32(at + i * 8 + 4))
	at += step.decode_u32(36) * 8
	var parented := step.slice(at, at + step.decode_u32(40) * 8).to_int32_array()
	at += parented.size() * 4

	var scene_of := {}
	var fields: Array = []
	var statics: Array = []
	var poses: Array = []
	var clips := PackedByteArray()
	var removed: Array = []
	for k in step.decode_u32(44):
		var read := _reads[step.decode_u32(at)]
		var count := step.decode_u32(at + 4)
		var stride := step.decode_u32(at + 8)
		var words := step.decode_u32(at + 12)
		var slots_at := at + _ROWS
		var masks := slots_at + count * 4
		var values := masks + count * words * 4
		var lost_at := values + (count * stride + 3 & ~3)
		at = lost_at + step.decode_u32(at + 16) * 4
		if read[5]:
			removed.append_array([read[1], step.slice(lost_at, at).to_int32_array(), step.slice(slots_at, masks).to_int32_array()])
		match int(read[0]):
			SCENE_OF:
				for i in count:
					scene_of[step.decode_u32(slots_at + i * 4)] = step.decode_s32(values + i * stride + int(read[2][0].offset))
			BODY_3D, BODY_2D, TRANSFORM, WHEEL:
				if count > 0:
					out[_PLACE[read[0]]] = step.slice(slots_at, masks).to_int32_array()
					out[_PLACE[read[0]] + 1] = step.slice(values, values + count * stride).to_float32_array()
			KEPT:   # (more fields than a read of parts has)
				if count > 0:
					var its := {}
					for f: Dictionary in read[2]:
						its[f.name] = int(f.offset)
					var kept := PackedByteArray()
					for i in count:
						for f: Array in [["center", 12], ["axis", 16], ["size", 12], ["moved", 4]]:
							var from: int = values + i * stride + its[f[0]]
							kept.append_array(step.slice(from, from + f[1]))
					out[27] = step.slice(slots_at, masks).to_int32_array()
					out[28] = kept.to_float32_array()
			POSE:
				for i in count:
					_pose(step, values + i * stride, read[2], pkt, step.decode_u32(slots_at + i * 4), poses, clips)
			FIELDS, STATICS:
				for i in count:
					var into := fields if read[0] == FIELDS else statics
					var slot := step.decode_u32(slots_at + i * 4)
					for f in read[2].size():
						if step.decode_u32(masks + (i * words + (f >> 5)) * 4) >> (f & 31) & 1:
							if read[0] == FIELDS:
								into.append(slot)
							into.append(read[1])
							into.append(read[3][f])
							into.append(_schema._field(step, values + i * stride + int(read[2][f].offset), read[2][f], pkt, PurrSchema.WHOLE | PurrSchema.OWN))

	# What came, what has a node by itself before the parts under them; and under what it is
	var spawned := PackedInt64Array()
	var parents := PackedInt32Array()
	for parts in 2:
		for i in range(came_at, came_at + step.decode_u32(32) * _CAME, _CAME):
			var read := _reads[step.decode_u32(i + 20)]
			if (read[0] == PART) != (parts == 1):
				continue
			var slot := step.decode_u32(i + 16)
			var node := step.decode_s32(i + 40 + int(read[4]))
			spawned.append_array(PackedInt64Array([_node_slot(slot), step.decode_u64(i), step.decode_u64(i + 8),
				node if read[0] == SOURCE else -1, node if read[0] == SCENE else scene_of.get(slot, -1) if read[0] == SOURCE else -1,
				node if read[0] == PART else -1, step.decode_s32(i + 28), 0 if _held[slot] else step.decode_s32(i + 32)]))
			if step.decode_s32(i + 24) >= 0:
				parents.append(slot)
				parents.append(_node_slot(step.decode_s32(i + 24)))
	for i in range(0, parented.size(), 2):
		parents.append(parented[i])
		parents.append(_node_slot(parented[i + 1]))

	var heard: Array = []
	for k in step.decode_u32(48):
		var et := _schema.type_at(step.decode_u32(at + 16))
		var ename := str(et.get("name", ""))
		var slot := _node_slot(step.decode_s32(at + 28))
		# One sent to an entity that has no node is heard by those that only read it
		if slot >= 0 or (step.decode_u64(at) == 0 and step.decode_u64(at + 8) == 0) or ename.begins_with("Godot.Views.") \
				or ename.begins_with("PurrShown_") or ename.begins_with("PurrShownVerified_") or ename.begins_with("Changed<"):
			heard.append_array([ename, step.decode_u32(at + 20), step.decode_u32(at + 24), step.decode_u64(at), step.decode_u64(at + 8), slot])
			heard.append(_schema._decode(step, at + _HEARD, et, pkt))
		at += _HEARD + (step.decode_u32(at + 32) + 3 & ~3)
	for slot in leaving:
		_held.erase(slot)

	for said: Array in [[8, gone], [9, spawned], [16, owners], [17, fields], [18, heard], [20, statics], [21, poses], [22, parents], [29, removed], [30, clips]]:
		if not said[1].is_empty():
			out[said[0]] = said[1]
	return out


# An animated entity's bones by name, and each one's track (Animator.Animated's own fields). The names are one Array for
# all that its controller moves, as the extension gives them. And the clips it shows, as its emit_anim_clips
func _pose(step: PackedByteArray, at: int, fields: Array, pkt: PurrPacket, slot: int, poses: Array, clips: PackedByteArray) -> void:
	var of := {}
	for f: Dictionary in fields:
		of[f.name] = f
	if of.has_all(["shownHash", "shownClips"]) and step.decode_s32(at + int(of.shownHash.offset)) != 0:
		var shown := pkt._entry(step.decode_u32(at + int(of.shownClips.offset)))
		var row := PackedInt32Array([slot, step.decode_s32(at + int(of.shownHash.offset)), shown.size() / 20])
		clips.append_array(row.to_byte_array())
		clips.append_array(shown)
	if not of.has_all(["pose", "boneNames", "shownController"]):
		return
	var tracks := pkt._entry(step.decode_u32(at + int(of.pose.offset)))
	if tracks.is_empty() or tracks.size() % 40 != 0:
		return
	var controller: Variant = _schema._field(step, at + int(of.shownController.offset), of.shownController, pkt)
	if not _bone_names.has(controller):
		_bone_names[controller] = _schema._field(step, at + int(of.boneNames.offset), of.boneNames, pkt)
	poses.append_array([slot, _bone_names[controller], tracks.to_float32_array()])


# One field of what the view shows of an entity's component, one of its local fields too: [value], or [] where the
# entity has none. As the extension's, for a machine's own code that asks one entity: read from the frame's packet, which
# is taken from the page once a frame and only where it's asked for
func _shown_field(birth: int, lineage: int, type: int, field: String) -> Array:
	_catch_up()
	if _asked == null:
		_asked = PurrPacket.new()
		_asked._bytes = view()
	var bytes := _asked._bytes
	if _schema == null or bytes.size() < PurrPacket.HEADER or bytes.decode_u32(4) != PurrPacket.VERSION:
		return []
	var rows_end := PurrPacket.HEADER + bytes.decode_u32(36) * PurrPacket.ENTITY
	if _asked_ids.is_empty():
		_asked_ids = bytes.slice(PurrPacket.HEADER, rows_end).to_int64_array()
	var id := _asked_ids.find(birth)
	while id >= 0 and ((id & 3) != 0 or _asked_ids[id + 1] != lineage):
		id = _asked_ids.find(birth, id + 1)
	if id < 0:
		return []
	var local := int(_schema.type_at(type).get("local", -1))
	var at := PurrPacket._align8(rows_end)
	for s in bytes.decode_u32(40):
		var kind := bytes.decode_u32(at)
		var of := bytes.decode_u32(at + 4)
		var count := bytes.decode_u32(at + 8)
		var rows := at + PurrPacket.SECTION
		if kind == PurrPacket.COMPONENT and of == type or kind == PurrPacket.COMPONENT_LOCAL and of == local:
			for f: Dictionary in _schema.type_at(of).get("fields", []):
				if f.name == field:
					var place := bytes.slice(rows, rows + count * 4).to_int32_array().find(id >> 2)
					return [_schema._field(bytes, PurrPacket._align8(rows + count * 4) + place * bytes.decode_u32(at + 12) + int(f.offset),
							f, _asked, PurrSchema.WHOLE | PurrSchema.OWN)] if place >= 0 else []
		at = PurrPacket._align8(rows + bytes.decode_u32(at + 16))
	return []


# As the extension's, for the editor's Inspector on a game its debugger is in: no change of a web game's match is made there
func _match_fixed() -> String:
	return "the game plays in a browser."


func _change_field(_birth: int, _lineage: int, _type: int, _field: String, _value: Array) -> String:
	return _match_fixed()


# Whether an animated entity is on no screen (animator_looks.gd), which is in this page's own state
func _unseen(birth: int, lineage: int, type: int, offset: int, unseen: bool) -> void:
	_ask("local_field", "%d, %d, %d, %d, %d, %d, %s" % [type, offset, birth & 0xFFFFFFFF, birth >> 32 & 0xFFFFFFFF, lineage & 0xFFFFFFFF, lineage >> 32 & 0xFFFFFFFF,
			_bytes(PackedByteArray([int(unseen)]))])


# The request's number, 0 for one that does nothing
func request(kind: int, text: String, number: int) -> int:
	if not _running or not _bridge_ready:
		_error = "Purr: request() needs a running game. Call open() first."
		return 0
	_menu_opening()
	var asked: Variant = _ask("request", "%d, %s, %d" % [kind, JSON.stringify(text) if text != "" else "0", number])
	if asked:
		return int(asked)
	_error = "Purr: " + _text_of("refused()")
	push_warning(_error)
	return 0


func _session_told() -> bool:
	if _told.is_empty():
		_told = _bytes_of("sessionNext()")
	return not _told.is_empty()


# As the extension's: what became of the session next, its number, its text, the request it answers, whether that went
# well and its room; empty for no more
func session_next() -> Array:
	if not _session_told():
		return []
	var told := _told
	_told = PackedByteArray()
	return [told.decode_u32(_SessionEventAt.KIND), told.decode_u32(_SessionEventAt.NUMBER),
		told.slice(_SessionEventAt.TEXT, _SessionEventAt.SIZE).get_string_from_utf8(), told.decode_u32(_SessionEventAt.REQUEST),
		told[_SessionEventAt.OK] != 0, told.slice(_SessionEventAt.ROOM, _SessionEventAt.TEXT).get_string_from_utf8()]


# Packets between players' machines, as the extension's. The page says why one wasn't sent in the browser's console
func packet_type(type_name: String, shape: String) -> int:
	var type: Variant = _host("packetType(%s, %s)" % [JSON.stringify(type_name), JSON.stringify(shape)])
	if type:
		return int(type)
	_error = "Purr: " + _text_of("refused()")
	return 0


func hear_packets(types: PackedInt32Array) -> bool:
	if _host("hearPackets(%s)" % _bytes(types.to_byte_array())) == 1:
		return true
	_error = "Purr: " + _text_of("refused()")
	return false


func send_packet(type: int, everyone: bool, players: PackedInt32Array, bytes: PackedByteArray) -> bool:
	return _host("sendPacket(%d, %s, %s)" % [type, "null" if everyone else _bytes(players.to_byte_array()), _bytes(bytes)]) == 1


func packet_next() -> Array:
	var next := _bytes_of("packetNext()")
	return [next.decode_u32(0), next.decode_u32(4), next.slice(8)] if next.size() >= 8 else []


func command(type_id: int, birth: int, lineage: int, value: PackedByteArray) -> bool:
	if not _running or not _bridge_ready:
		_error = "Purr: command() needs a running game. Call open() first."
		return false
	var ok: bool = _host("command(%d, %d, %d, %d, %d, %s)" % [type_id, birth & 0xFFFFFFFF, (birth >> 32) & 0xFFFFFFFF,
			lineage & 0xFFFFFFFF, (lineage >> 32) & 0xFFFFFFFF, _bytes(value)]) == 1
	if not ok:
		var named: String = _schema.type_at(type_id).get("name", "") if _schema != null else ""
		_error = "Purr: %s wasn't sent: %s" % ["`%s`" % named if named != "" else "command type %d" % type_id, _text_of("refused()")]
	return ok


func send_command(cmd_name: String, birth: int, lineage: int, values: Array) -> bool:
	if _schema == null:
		schema()
	if _schema == null:
		_error = "Purr: can't send command `%s` yet. The game is still starting." % cmd_name
		return false
	var type_id := _schema.type_named(cmd_name)
	if type_id < 0:
		_error = "Purr: unknown command `%s`." % cmd_name
		return false
	var t := _schema.type_at(type_id)
	var encoded := _schema.encode(t, values)
	if encoded.error != "":
		_error = "Purr: command `%s` %s." % [cmd_name, encoded.error]
		return false
	return command(type_id, birth, lineage, encoded.bytes as PackedByteArray)


## The player's input a script sets, by its name and its fields, as PurrSimulation has it: 0 set, 1 the game is still
## starting, 2 refused, and last_error says why. A field `fields` hasn't keeps its default (the camera's, which the
## game's own Sample fills)
func set_input(input_name: String, fields: Dictionary) -> int:
	if _schema == null:
		schema()
	if _schema == null or not _running or not _bridge_ready:
		return 1
	var place := _schema.input_named(input_name)
	if place < 0:
		var has := _schema.inputs.map(func(one): return str(_schema.type_at(one).get("name", ""))).filter(func(one): return one != "GodotInput")
		if has.size() > 1:
			_error = "Purr: %s isn't an input of this game's, so setting it did nothing. The game's inputs are %s: pass one of those, or build the game again if you just renamed it." % [input_name, ", ".join(has)]
		elif has.size() == 1:
			_error = "Purr: %s isn't this game's input, so setting it did nothing. The game's input is %s: pass that, or build the game again if you just renamed it." % [input_name, has[0]]
		else:
			_error = "Purr: %s isn't in the running game as its input, so setting it did nothing. Take it as a parameter of a simulated function that runs each tick and build the game again." % input_name
		return 2
	var encoded := _schema.encode_named(_schema.type_at(place), fields)
	if encoded.error != "":
		_error = "Purr: input `%s` %s." % [input_name, encoded.error]
		return 2
	if _local_value(place, encoded.bytes):
		return 0
	_error = "Purr: the input %s wasn't set: %s" % [input_name, _text_of("refused()")]
	return 2


## A local singleton's numbers, in its fields' order, as PurrSimulation has it (the camera's and the screen's)
func local_singleton(singleton_name: String, numbers: PackedFloat32Array) -> bool:
	if _schema == null:
		schema()
	if _schema == null or not _running or not _bridge_ready:
		return false
	var type_id := _schema.type_named(singleton_name)
	if type_id < 0:
		return false
	var encoded := _schema.encode_numbers(_schema.type_at(type_id), numbers)
	return not encoded.is_empty() and _local_value(type_id, encoded)


func _local_value(type_id: int, value: PackedByteArray) -> bool:
	return _host("localValue(%d, 0, 0, 0, 0, %s)" % [type_id, _bytes(value)]) == 1


# ---------------------------------------------------------------------------
# Long work on the game's worker threads, as PurrSimulation has it: the match's, or those of
# a page with no match (open_workers).

func _work(call: String) -> String:
	return ("workers." if _standalone else "work.") + call


## The place of the game's worker named `worker_name`, -1 for none
func worker(worker_name: String) -> int:
	if _schema == null:
		schema()
	return _schema.worker_named(worker_name) if _schema != null else -1


## Starts the worker at `place` at `priority` (0 normal, 1 urgent, 2 background) with `values`, one for each of its
## parameters in their order: the work's number, or 0, said, for values that aren't its and a game that didn't take it
func work(place: int, priority: int, values: Array) -> int:
	if not _running or not _bridge_ready or _schema == null:
		_error = "Purr: work() needs a running game. Call open() first, and wait for the page's game to load."
		return 0
	var w := _schema.worker_at(place)
	if w.is_empty() or priority < 0 or priority > 2:
		_error = ("Purr: work() was asked for worker %d at priority %d, and the game has %d workers and priorities 0 to 2. Take the worker's number from worker(name)." % [place, priority, _schema.workers.size()])
		return 0
	var bytes := PackedByteArray()
	var inputs := int(w.get("inputs", -1))
	if inputs >= 0:
		var encoded := _schema.encode(_schema.type_at(inputs), values)
		if encoded.error != "":
			_error = ("Purr: worker `%s` %s." % [w.get("name", ""), encoded.error])
			return 0
		bytes = encoded.bytes
	elif not values.is_empty():
		_error = ("Purr: worker `%s` takes no values, but %d %s passed." % [w.get("name", ""), values.size(), "was" if values.size() == 1 else "were"])
		return 0
	var number := int(_host(_work("start(%d, %d, %s)" % [place, priority, _bytes(bytes)])))
	if number == 0:
		_error = "Purr: worker `%s` wasn't started: %s" % [w.get("name", ""), _text_of(_work("refused()"))]
	return number


## The next work that stopped being pending since this was last asked, each given once: 0 for none
func work_next() -> int:
	var number: Variant = _host(_work("next()"))
	return int(number) if number else 0


## What became of `work` (1 pending, 2 a result, 3 refused, 0 unknown) and, with a result, what the worker returned,
## refused, why: [state, value]. `lists` is what a list it returned is given as (PurrPacket.read_result).
func work_result(work_number: int, lists := -1) -> Array:
	var made: Variant = _host(_work("result(%d).state" % work_number))
	var state := int(made) if made else 0
	if state == 3:
		return [3, _text_of(_work("refused()"))]
	if state != 2:
		return [state, null]
	if _schema == null:
		schema()
	var read := PurrPacket.read_result(_bytes_of(_work("result(%d).bytes" % work_number)), _schema, lists)
	return [2, read[1]] if read[0] else [3, "the running game returned what this addon can't read. Build the game again."]


## Done with `work`: its result is freed, and one still pending is abandoned
func work_end(work_number: int) -> void:
	_host(_work("end(%d)" % work_number))


## Another priority for `work` while it waits for a thread
func work_priority(work_number: int, priority: int) -> void:
	if priority >= 0 and priority <= 2:
		_host(_work("priority(%d, %d)" % [work_number, priority]))


func profile(on: bool) -> void:
	_ask("profile", str(int(on)))


func profile_window(seconds: float) -> PackedByteArray:
	return _bytes_of("profileWindow(%s)" % _number(seconds))


func profile_clear() -> void:
	_ask("profile_clear")


# A call by its name in purr/embed.h, `values` written as JavaScript: null for one the page's program isn't there for
func _ask(called: String, values := "") -> Variant:
	return _host("ask('%s'%s)" % [called, ", " + values if values != "" else ""])


# ...and a setting, which the program has with its first frame where it isn't there yet
func _keep(called: String, values: String) -> void:
	if OS.has_feature("web") and _ensure_bridge(): # Before open() too
		JavaScriptBridge.eval("window.Purr && window.Purr.host && window.Purr.host.keep('%s', %s)" % [called, values], true)


static func _number(value: float) -> String:
	return "NaN" if is_nan(value) else ("Infinity" if value > 0 else "-Infinity") if is_inf(value) else String.num(value)


# purr/embed.h's calls that take and give plain values, passed on as they are
# <embed_api calls>
func player_camera(x: float, y: float, z: float, pitch: float, yaw: float, roll: float, field_of_view: float, aspect: float, near_clip: float, far_clip: float, half_height: float, orthographic: bool) -> void:
	_keep("player_camera", _number(x) + "," + _number(y) + "," + _number(z) + "," + _number(pitch) + "," + _number(yaw) + "," + _number(roll) + "," + _number(field_of_view) + "," + _number(aspect) + "," + _number(near_clip) + "," + _number(far_clip) + "," + _number(half_height) + "," + str(int(orthographic)))


func hears_verified(hears: bool) -> void:
	_keep("hears_verified", str(int(hears)))


func player_at(place: int) -> int:
	return int(_ask("player_at", str(place)))


func travel_keep(seconds: float) -> void:
	_keep("travel_keep", _number(seconds))


func pause(paused: bool) -> bool:
	return _ask("pause", str(int(paused))) == 1


func step_tick() -> bool:
	return _ask("step") == 1


func show_tick(tick: int) -> bool:
	return _ask("show", str(tick)) == 1


func continue_from_here() -> bool:
	return _ask("continue") == 1


func replay_end() -> void:
	_ask("replay_end")


func background(on: bool) -> void:
	_keep("background", str(int(on)))


func desync_check(on: bool) -> void:
	_keep("desync_check", str(int(on)))


func correction_smoothing(scale: float) -> void:
	_keep("correction_smoothing", _number(scale))


func timeout(seconds: int) -> void:
	_keep("timeout", str(seconds))


func late_join(how: int) -> void:
	_keep("late_join", str(how))


func network_says_lost(says: bool) -> void:
	_keep("network_says_lost", str(int(says)))


func network_reliable(serial: int, reliable: bool) -> void:
	_keep("network_reliable", str(serial) + "," + str(int(reliable)))


func network_takes_codes(takes: bool) -> void:
	_keep("network_takes_codes", str(int(takes)))
# </embed_api>


func set_desync_check(on: bool) -> void:
	desync_check(on)


func recording() -> PackedByteArray:
	return _bytes_of("recording()")


func replay(bytes: PackedByteArray) -> bool:
	return not bytes.is_empty() and _ask("replay", _bytes(bytes)) == 1


func save_checkpoint() -> PackedByteArray:
	var saved := _bytes_of("checkpointSave()")
	if saved.is_empty():
		_error = _checkpoint_said()
	return saved


func load_checkpoint(bytes: PackedByteArray) -> bool:
	var loaded: bool = _ask("checkpoint_load", _bytes(bytes)) == 1
	if not loaded:
		_error = _checkpoint_said()
	return loaded


# Why the last one didn't save or load (purr_embed_checkpoint)
func _checkpoint_said() -> String:
	var made := _bytes_of("checkpoint()")
	if made.size() != _CheckpointAt.SIZE:
		return "Purr: " + _text_of("refused()")
	return "Purr: %s." % made.slice(_CheckpointAt.SAID).get_string_from_utf8()


# purr_embed_travel (purr/embed.h), with the names purr_godot.c's m_travel_status gives its fields
func travel_status() -> Dictionary:
	var t := _bytes_of("travel()")
	if t.size() != _TravelAt.SIZE:
		return {}
	var travel := _travel_of(t)
	travel.words = _text_of("words(1)")
	travel.note = _text_of("words(2)")
	return travel


static func _travel_of(t: PackedByteArray) -> Dictionary:
	var state := t.decode_u32(_TravelAt.STATE)
	var playing := t[_TravelAt.PLAYING] != 0
	var hex := func(at: int) -> String: return "%08x%08x" % [t.decode_u32(at + 4), t.decode_u32(at)]
	return {
		"state": state, "first": t.decode_u32(_TravelAt.FIRST), "kept": t.decode_u32(_TravelAt.KEPT), "last": t.decode_u32(_TravelAt.LAST),
		"shown": t.decode_u32(_TravelAt.SHOWN), "tick_rate": t.decode_u32(_TravelAt.TICK_RATE),
		"paused": state == 3 or (state == 4 and not playing), "replaying": state == 4, "playing": playing,
		"checked": t.decode_u32(_TravelAt.CHECKED), "differs": t.decode_u32(_TravelAt.DIFFERS), "unreadable": t.decode_u32(_TravelAt.UNREADABLE),
		"other_build": t[_TravelAt.OTHER_BUILD], "background": t[_TravelAt.BACKGROUND] != 0, "followed": t[_TravelAt.FOLLOWED],
		"hash": hex.call(_TravelAt.HASH), "expected": hex.call(_TravelAt.EXPECTED), "got": hex.call(_TravelAt.GOT),
		"why": t.slice(_TravelAt.WHY, _TravelAt.REFUSED).get_string_from_utf8(), "refused": t.slice(_TravelAt.REFUSED, _TravelAt.FIELDS_RESET).get_string_from_utf8(),
		"fields_reset": t.decode_u32(_TravelAt.FIELDS_RESET), "entities_dropped": t.decode_u32(_TravelAt.ENTITIES_DROPPED),
		"tasks_dropped": t.decode_u32(_TravelAt.TASKS_DROPPED), "can": t.decode_u32(_TravelAt.CAN),
	}


func inspect_packet() -> PackedByteArray:
	return _bytes_of("inspect()")


# Host-supplied UDP network isn't used on Web (browsers use Purr's WebRTC/PurrLay rooms)
func network_supply(_supplied: bool, _datagram: int) -> void:
	pass


func network_of() -> Dictionary:
	return {}


func network_address(_serial: int, _text: String) -> void:
	pass


func network_peer(_serial: int, _peer: int, _connected: bool) -> bool:
	return false


func network_failed(_serial: int, _reason: int, _message: String) -> bool:
	return false


func network_in(_serial: int, _batch: PackedByteArray) -> int:
	return 0


func network_out() -> PackedByteArray:
	return PackedByteArray()


# Input packing into purr_embed_input, as godot/extension/purr_godot.c packs it: the keys and the buttons as Godot numbers
# them, by the place each has in purr/devices.h (tools/keys.mjs has the table)
# <embed_api godotWeb>
const _KEYS := {
	65: 0, 66: 1, 67: 2, 68: 3, 69: 4, 70: 5, 71: 6, 72: 7, 73: 8, 74: 9, 75: 10, 76: 11, 77: 12, 78: 13, 79: 14,
	80: 15, 81: 16, 82: 17, 83: 18, 84: 19, 85: 20, 86: 21, 87: 22, 88: 23, 89: 24, 90: 25, 48: 26, 49: 27, 50: 28,
	51: 29, 52: 30, 53: 31, 54: 32, 55: 33, 56: 34, 57: 35, 32: 36, 4194309: 37, 4194305: 38, 4194306: 39, 4194308: 40,
	4194311: 41, 4194312: 42, 4194317: 43, 4194318: 44, 4194323: 45, 4194324: 46, 4194320: 47, 4194322: 48,
	4194319: 49, 4194321: 50, 4194325: 51, 4194326: 53, 4194328: 55, 4194329: 57, 4194332: 58, 4194333: 59,
	4194334: 60, 4194335: 61, 4194336: 62, 4194337: 63, 4194338: 64, 4194339: 65, 4194340: 66, 4194341: 67,
	4194342: 68, 4194343: 69, 45: 70, 61: 71, 91: 72, 93: 73, 92: 74, 59: 75, 39: 76, 44: 77, 46: 78, 47: 79, 96: 80,
	4194438: 81, 4194439: 82, 4194440: 83, 4194441: 84, 4194442: 85, 4194443: 86, 4194444: 87, 4194445: 88,
	4194446: 89, 4194447: 90, 4194310: 91, 4194437: 92, 4194435: 93, 4194433: 94, 4194434: 95, 4194436: 96,
}
const _KEYS_RIGHT := {
	4194325: 52, 4194326: 54, 4194328: 56,
}
const _MOUSE_BUTTONS: Array[int] = [1, 2, 3, 8, 9]
const _PAD_BUTTONS: Array[int] = [0, 1, 2, 3, 9, 10, 7, 8, 6, 4, 11, 12, 13, 14]
# </embed_api>


# The buttons of `held`, a bit each by Godot's number less `first`
static func _buttons_of(numbers: Array[int], first: int, held: int) -> int:
	var buttons := 0
	for i in numbers.size():
		buttons |= ((held >> (numbers[i] - first)) & 1) << i
	return buttons


func input_key(physical_keycode: int, location: int, held: bool) -> bool:
	var k: int = _KEYS.get(physical_keycode, -1)
	if k < 0:
		return false
	if location == KEY_LOCATION_RIGHT:
		k = _KEYS_RIGHT.get(physical_keycode, k)
	var at := _InputAt.KEYS + (k >> 3)
	var bit := 1 << (k & 7)
	if not held:
		_input[at] &= ~bit & 0xFF
	elif not _input[at] & bit:
		_input[at] |= bit
		_input[_InputAt.KEYS_PRESSED + (k >> 3)] |= bit
	return true


func input_mouse_press(button_index: int) -> void:
	_input.encode_u32(_InputAt.MOUSE_PRESSED, _input.decode_u32(_InputAt.MOUSE_PRESSED) | _buttons_of(_MOUSE_BUTTONS, 0, 1 << button_index))


func input_pad_press(button_index: int) -> void:
	_input.encode_u32(_InputAt.GAMEPAD_PRESSED, _input.decode_u32(_InputAt.GAMEPAD_PRESSED) | _buttons_of(_PAD_BUTTONS, 0, 1 << button_index))


func input_mouse(x: float, y: float, button_mask: int, locked: bool) -> void:
	_input.encode_float(_InputAt.MOUSE_X, x)
	_input.encode_float(_InputAt.MOUSE_Y, y)
	_input.encode_u32(_InputAt.MOUSE_BUTTONS, _buttons_of(_MOUSE_BUTTONS, 1, button_mask))
	_input[_InputAt.MOUSE_LOCKED] = 1 if locked else 0


func input_motion(moved_x: float, moved_y: float, wheel_x: float, wheel_y: float) -> void:
	_input.encode_float(_InputAt.WHEEL_X, _input.decode_float(_InputAt.WHEEL_X) + wheel_x)
	_input.encode_float(_InputAt.WHEEL_Y, _input.decode_float(_InputAt.WHEEL_Y) + wheel_y)
	_input.encode_float(_InputAt.MOVED_X, _input.decode_float(_InputAt.MOVED_X) + moved_x)
	_input.encode_float(_InputAt.MOVED_Y, _input.decode_float(_InputAt.MOVED_Y) + moved_y)


func input_text(unicode: int) -> void:
	if unicode <= 0 or unicode > 0x10FFFF:
		return
	var count := _input.decode_u32(_InputAt.TEXT_COUNT)
	if count < TEXT_MAX:
		_input.encode_u32(_InputAt.TEXT + count * 4, unicode)
		_input.encode_u32(_InputAt.TEXT_COUNT, count + 1)


func input_gamepad(connected: bool, left_x: float, left_y: float, right_x: float, right_y: float,
		left_trigger: float, right_trigger: float, joy_button_mask: int) -> void:
	_input[_InputAt.GAMEPAD] = 1 if connected else 0
	_input.encode_float(_InputAt.LEFT_X, left_x)
	_input.encode_float(_InputAt.LEFT_Y, left_y)
	_input.encode_float(_InputAt.RIGHT_X, right_x)
	_input.encode_float(_InputAt.RIGHT_Y, right_y)
	_input.encode_float(_InputAt.LEFT_TRIGGER, left_trigger)
	_input.encode_float(_InputAt.RIGHT_TRIGGER, right_trigger)
	_input.encode_u32(_InputAt.GAMEPAD_BUTTONS, _buttons_of(_PAD_BUTTONS, 0, joy_button_mask))


func input_axes(left_x: float, left_y: float, right_x := 0.0, right_y := 0.0, left_trigger := 0.0, right_trigger := 0.0) -> void:
	input_gamepad(true, left_x, left_y, right_x, right_y, left_trigger, right_trigger, 0)


func _reset_diff() -> void:
	_follows = false
	_asked = null
	_reads.clear()
	_held.clear()
