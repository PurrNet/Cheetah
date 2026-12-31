## The game's schema (purr_embed_schema's JSON, purr/embed_game.h): its types as its C lays them out, which are the
## view packet's and the commands'. Turns a value's bytes into a Dictionary of Godot values by the field names, and
## back for a command.
class_name PurrSchema
extends RefCounted

var game := ""
var tick_rate := 0
var hash := ""
var types: Array = []:
	set(value):
		types = value
		_index_types()
var shapes: Array = []    # what each kind of value is and holds, as the compiler says it (purr_embed_shape): a field's `shape` is its place here
var enums: Array = []     # [{name, members, values}]
var prefabs: Array = []
var commands: Array = []
var workers: Array = []   # [{name, inputs, result}]: the types of what a worker takes and returns (-1: none)
var inputs: Array = []    # the places of the player's inputs, each of which a script may set
var _workers := {}        # name: the worker's place
var _index := {}   # name: the type's place
var _accumulates := {}   # an input's name: its fields that add up between two ticks
var _owners := {}  # a local-fields type's place: the name of the type whose local fields they are


## Where purr writes the script of each component of the project's .purr files, which a node has: a file for each, named
## as the match names it, where its class can only be DuelPlayer: Duel.Player.gd, and in C#, whose files Godot wants named
## as their classes, Duel/DuelPlayer.cs
const NODES := "res://purr.generated"


## The component of a .purr file whose script is at `path`, by its name in the match: "" for any other script
static func node_component(path: String) -> String:
	if not path.begins_with(NODES + "/"):
		return ""
	var file := path.trim_prefix(NODES + "/").trim_suffix("." + path.get_extension())
	var space := file.get_base_dir()
	return file if space == "" else space + "." + file.get_file().trim_prefix(space.replace(".", ""))


## The name a script's class has in the match
static func class_of(script: Script) -> String:
	var component := node_component(script.resource_path)
	if component != "":
		return component
	var name := script.get_global_name()
	return name if name != "" else class_of_file(script.resource_path)


## ...of one with no class_name: its file's
static func class_of_file(path: String) -> String:
	var out := ""
	for part in path.get_file().get_basename().replace("-", "_").split("_", false):
		out += part.substr(0, 1).to_upper() + part.substr(1)
	return out


static func parse(text: String) -> PurrSchema:
	var json = JSON.parse_string(text)
	if typeof(json) != TYPE_DICTIONARY:
		return null
	var s := new()
	s.game = json.get("game", "")
	s.tick_rate = int(json.get("tickRate", 0))
	s.hash = json.get("hash", "")
	s.shapes = json.get("shapes", [])
	s.types = json.get("types", [])
	s.enums = json.get("enums", [])
	s.prefabs = json.get("prefabs", [])
	s.commands = json.get("commands", [])
	s.workers = json.get("workers", [])
	s.inputs = json.get("inputs", []).map(func(place): return int(place))
	for i in s.workers.size():
		s._workers[s.workers[i].get("name", "")] = i
	return s


func _index_types() -> void:
	_index = {}
	_accumulates = {}
	_owners = {}
	for i in types.size():
		var t: Dictionary = types[i]
		_index[t.get("name", "")] = i
		var local := int(t.get("local", -1))
		if local >= 0:
			_owners[local] = t.get("name", "")


func type_at(place: int) -> Dictionary:
	return types[place] if place >= 0 and place < types.size() else {}


## The classes the match keeps as one struct, a C# game's states: each family's as {tag, classes}, the field that says
## which class a value is of, 0 for none, and the classes' names by that number, from 1 on
func families() -> Array:
	var out := []
	for t: Dictionary in types:
		for f: Dictionary in t.get("fields", []):
			var place := int(f.get("kinds", -1))
			if place < 0 or place >= enums.size():
				continue
			var classes := PackedStringArray()
			for i in enums[place].members.size():
				var number := int(enums[place]["values"][i])
				if number > classes.size():
					classes.resize(number)
				if number > 0:
					classes[number - 1] = enums[place].members[i]
			out.append({tag = f.name, classes = classes})
	return out


## The place of the type named `name`, -1 for none
func type_named(name: String) -> int:
	return _index.get(name, -1)


## The place of the player's input named `name`, -1 for none
func input_named(name: String) -> int:
	for place: int in inputs:
		if type_at(place).get("name", "") == name:
			return place
	return -1


## The fields of the input named `name` that add up between two ticks (`#@accumulate`), by their names
func accumulates(name: String) -> PackedStringArray:
	if not _accumulates.has(name):
		var out := PackedStringArray()
		for f: Dictionary in type_at(input_named(name)).get("fields", []):
			if f.get("accumulate", false):
				out.append(f.name)
		_accumulates[name] = out
	return _accumulates[name]


## The place of the worker named `name`, -1 for none
func worker_named(name: String) -> int:
	return _workers.get(name, -1)


func worker_at(place: int) -> Dictionary:
	return workers[place] if place >= 0 and place < workers.size() else {}


func local_owner(name: String) -> String:
	return _owners.get(_index.get(name, -1), name)


## How the lists of a value are given: an Array each, or where Godot has a packed array of what one holds, that (WHOLE).
## A list of bools is an Array still, as its bytes say nothing of what they are, but for who knows (BOOLS). OWN: only
## a field that is itself a list, not one within a struct or a map, which is how a node's fields are given. As the
## extension's decode_field_variant has them (extension/purr_godot.c), whose values these are.
enum { ARRAYS = 0, WHOLE = 1, BOOLS = 2, OWN = 4 }


## A value of the type `t` at `at` in `bytes`, as {field: value}. Text, lists and maps are in the packet the value came
## in, and without it are the bytes that say where.
func decode(bytes: PackedByteArray, at: int, t: Dictionary) -> Dictionary:
	return _decode(bytes, at, t, null)


# PurrPacket already references this script. Keep the reverse link free of script dependencies.
func _decode(bytes: PackedByteArray, at: int, t: Dictionary, packet: RefCounted, lists := ARRAYS, depth := 0) -> Dictionary:
	var out := {}
	for f: Dictionary in t.get("fields", []):
		out[f.name] = _field(bytes, at + int(f.offset), f, packet, lists, depth)
	return out


## A command's bytes, or a worker's values', from what this machine's code passed, in its fields' order: its declared
## defaults, then each value written over its field, then what text, lists and maps hold (how many entries, each
## one's place and size, their bytes: purr_view_cmd_finish's layout, purr/embed_view.h). "" in `error` when every
## value fit; else what it takes, where and what it was given, after whose value it is, in the words the extension has
## (purr_view_writer). A node is its entity: {birth, lineage}, or null for none.
func encode(t: Dictionary, values: Array) -> Dictionary:
	var bytes := _at_defaults(t)
	var fields: Array = t.get("fields", [])
	if values.size() != fields.size():
		var names := []
		for f in fields:
			_code_of(f)
			names.append("%s: %s" % [f.name, _label(f)])
		return {"error": "takes %d value%s (%s), but %d %s passed" % [fields.size(), "" if fields.size() == 1 else "s",
			", ".join(names) if not names.is_empty() else "none", values.size(), "was" if values.size() == 1 else "were"]}
	var entries: Array = []
	var command: bool = t.get("kind", "") == "command"
	for i in fields.size():
		var f: Dictionary = fields[i]
		# A command's text and lists are there, if empty ones
		var why := _unlike(f, null) if command and values[i] == null and _is_apart(f) and f.code != OPTIONAL \
			else _put(bytes, int(f.offset), f, values[i], entries, 0)
		if not why.is_empty():
			return {"error": _said(f, why)}
	if not entries.is_empty():
		var table := PackedByteArray()
		table.resize(4 + entries.size() * 8)
		table.encode_u32(0, entries.size())
		var tail := PackedByteArray()
		for i in entries.size():
			while tail.size() % 8 != 0:
				tail.append(0)
			table.encode_u32(4 + i * 8, tail.size())
			table.encode_u32(8 + i * 8, entries[i].size())
			tail.append_array(entries[i])
		bytes.append_array(table)
		bytes.append_array(tail)
	return {"bytes": bytes, "error": ""}


## The bytes of a value whose fields are given by name ({field: value}), each other one at its default: {bytes, error},
## as `encode` gives them. For the player's input, which holds no text, lists or maps
func encode_named(t: Dictionary, values: Dictionary) -> Dictionary:
	var bytes := _at_defaults(t)
	for f in t.get("fields", []):
		if not values.has(f.name):
			continue
		var why := _put(bytes, int(f.offset), f, values[f.name], [], 0)
		if not why.is_empty():
			return {"error": _said(f, why)}
	return {"bytes": bytes, "error": ""}


## The bytes of a value made of `numbers`, in its fields' order; none where they aren't as many as it takes
func encode_numbers(t: Dictionary, numbers: PackedFloat32Array) -> PackedByteArray:
	var bytes := _at_defaults(t)
	var next := 0
	for f in t.get("fields", []):
		for k in maxi(int(f.get("dim", 1)), 1):
			if next >= numbers.size():
				return PackedByteArray()
			var at := int(f.offset) + k * 4
			match f.get("kind", ""):
				"float": bytes.encode_float(at, numbers[next])
				"int": bytes.encode_s32(at, int(numbers[next]))
				"bool": bytes.encode_u8(int(f.offset), 1 if numbers[next] != 0.0 else 0)
				_: return PackedByteArray()
			next += 1
	return bytes if next == numbers.size() else PackedByteArray()


## What a script passes for a type's fields, in their order, with nobody as the match has it: a script may write no
## player as a number below 0 (`-1`), and a player's number there is 0
func with_nobody(t: Dictionary, values: Array) -> Array:
	var fields: Array = t.get("fields", [])
	var out := values.duplicate()
	for i in mini(fields.size(), values.size()):
		out[i] = _nobody_in(fields[i], values[i])
	return out


func _nobody_in(f: Dictionary, v) -> Variant:
	match _code_of(f):
		PLAYER:
			return 0 if v is int and v < 0 else v
		LIST, ARRAY, SET:
			return Array(v).map(func(one) -> Variant: return _nobody_in(f.holds, one)) if v is Array and f.holds.code == PLAYER else v
		MAP:
			if v is Dictionary and PLAYER in [f.by.code, f.holds.code]:
				var out := {}
				for k in v:
					out[_nobody_in(f.by, k)] = _nobody_in(f.holds, v[k])
				return out
		STRUCT:
			if v is Dictionary:
				var out: Dictionary = v.duplicate()
				for g: Dictionary in types[int(f.ref)].get("fields", []):
					if out.has(g.name):
						out[g.name] = _nobody_in(g, out[g.name])
				return out
	return v


static func _at_defaults(t: Dictionary) -> PackedByteArray:
	var bytes := PackedByteArray()
	bytes.resize(int(t.get("size", 0)))
	var defaults: String = t.get("defaults", "")
	return defaults.hex_decode() if defaults.length() == bytes.size() * 2 and not bytes.is_empty() else bytes


# What a value is read and written as. Its shape's words are looked at once (_read_shape), as a number is compared faster
# than a word. SHORT: an enum's two bytes. LANES: the vectors and matrices few games keep (_lanes)
enum { OTHER, FLOAT, FLOAT2, FLOAT3, FLOAT4, QUATERNION, COLOR, INT, INT2, INT3, INT4, LONG, DOUBLE, BYTE, SHORT, BOOL,
	PLAYER, CHAR, ENTITY, LOCAL_ENTITY, TEXT, STRUCT, OPTIONAL, LIST, MAP, SET, ARRAY, LANES }
## Those of several numbers: [the type Godot has them as, how many, the type of whole numbers it takes too]
const PARTS := {FLOAT2: [TYPE_VECTOR2, 2, TYPE_VECTOR2I], FLOAT3: [TYPE_VECTOR3, 3, TYPE_VECTOR3I], FLOAT4: [TYPE_VECTOR4, 4, TYPE_VECTOR4I],
	QUATERNION: [TYPE_QUATERNION, 4, TYPE_QUATERNION], COLOR: [TYPE_COLOR, 4, TYPE_COLOR],
	INT2: [TYPE_VECTOR2I, 2, TYPE_VECTOR2I], INT3: [TYPE_VECTOR3I, 3, TYPE_VECTOR3I], INT4: [TYPE_VECTOR4I, 4, TYPE_VECTOR4I]}
## The packed array whose bytes are a list's of them
const PACKED_AS := {FLOAT: TYPE_PACKED_FLOAT32_ARRAY, DOUBLE: TYPE_PACKED_FLOAT64_ARRAY, INT: TYPE_PACKED_INT32_ARRAY,
	LONG: TYPE_PACKED_INT64_ARRAY, BYTE: TYPE_PACKED_BYTE_ARRAY, FLOAT2: TYPE_PACKED_VECTOR2_ARRAY,
	FLOAT3: TYPE_PACKED_VECTOR3_ARRAY, FLOAT4: TYPE_PACKED_VECTOR4_ARRAY, COLOR: TYPE_PACKED_COLOR_ARRAY}
## Godot's rectangles and boxes, structs of packages/godot (rects.purr), and how many numbers each is
const RECTS := {"Godot.Rect2": 4, "Godot.Rect2i": 4, "Godot.AABB": 6}
const NESTED := 32   # How deep a value within a value is read and written
const FITS := []     # What `_put` gives for a value that is what its field takes


# What `f`, a field or a shape itself, is read as (`code`), kept on it with its shape's word (`what`) and what that holds: `holds`, a list's, an
# array's and a map's values, and `by`, a map's keys and what a set has
func _code_of(f: Dictionary) -> int:
	var s: Dictionary = shapes[int(f.shape)] if f.has("shape") else f
	if not s.has("code"):
		_read_shape(s)
	if f.has("shape"):
		for word in ["code", "what", "type", "dim", "ref", "count", "holds", "by"]:
			if s.has(word):
				f[word] = s[word]
	return s.code


func _read_shape(s: Dictionary) -> void:
	var size := int(s.get("size", 0))
	var dim := clampi(int(s.get("dim", 0)), 0, 4)
	var code := OTHER
	match s.get("kind", ""):
		"float": code = [OTHER, FLOAT, FLOAT2, FLOAT3, FLOAT4][dim]
		"int": code = [OTHER, INT, INT2, INT3, INT4][dim]
		"double": code = DOUBLE if dim == 1 else LANES
		"rect", "matrix", "doubleMatrix": code = LANES
		"enum", "prefab": code = BYTE if size == 1 else (SHORT if size == 2 else INT)
		"long", "object": code = LONG
		"byte": code = BYTE
		"bool": code = BOOL
		"char": code = CHAR
		"player": code = PLAYER
		"quaternion": code = QUATERNION
		"color": code = COLOR
		"entity": code = ENTITY
		"localEntity": code = LOCAL_ENTITY
		"text": code = TEXT
		"struct": code = STRUCT
		"optional": code = OPTIONAL
		"list": code = LIST
		"array": code = ARRAY
		"set": code = SET
		"map": code = MAP
	s.what = s.get("kind", "")   # A field's own `kind` is another, shorter list of words
	if code == STRUCT and RECTS.has(s.get("type", "")):   # Godot's own, not a Dictionary
		s.what = s.type
		code = LANES
	s.code = code
	if code == LIST or code == ARRAY or code == SET or code == MAP:
		s.by = shapes[int(s.item)]
		s.holds = shapes[int(s.value)] if code == MAP else s.by
		_code_of(s.by)
		_code_of(s.holds)


# Whether a value of `f` says only where in its packet what it holds is: text, a list, a map or a set, or one with such in it
func _is_apart(f: Dictionary) -> bool:
	var code: int = f.get("code", -1)
	if code < 0:
		code = _code_of(f)
	if code == STRUCT or code == OPTIONAL:
		return types[int(f.ref)].get("fields", []).any(_is_apart)
	return _is_apart(f.holds) if code == ARRAY else (code == TEXT or code == LIST or code == MAP or code == SET)


# Whether `f` is a list of what Godot has a packed array of, or of bools
func _is_plain_list(f: Dictionary) -> bool:
	return (f.code if f.has("code") else _code_of(f)) == LIST and (PACKED_AS.has(f.holds.code) or f.holds.code == BOOL)


# Text's bytes, a list's elements or a map's entries, kept after the values, and its place there, counted from 1, in the
# field that names it. 0, which is how it is given, for none.
func _put_entry(bytes: PackedByteArray, at: int, f: Dictionary, entries: Array, body: PackedByteArray) -> void:
	for k in range(4, int(f.get("size", 4))):
		bytes[at + k] = 0
	if not body.is_empty():
		entries.append(body)
	bytes.encode_u32(at, entries.size() if not body.is_empty() else 0)


# What Godot calls a value of `f`, to who gave another: godot_label's words (extension/purr_godot.c)
static func _label(f: Dictionary) -> String:
	var type: String = f.get("type", "")
	match f.what if f.code == LANES else "":
		"rect", "Godot.Rect2": return "a Rect2"
		"Godot.Rect2i": return "a Rect2i"
		"Godot.AABB": return "an AABB"
		"double": return ["", "a float", "a Vector2", "a Vector3", "a Vector4"][int(f.dim)]
		"matrix", "doubleMatrix": return ["", "", "a Transform2D", "a Basis", "a Projection"][int(f.dim)]
	match f.code:
		FLOAT, DOUBLE: return "a float"
		FLOAT2: return "a Vector2"
		FLOAT3: return "a Vector3"
		FLOAT4: return "a Vector4"
		INT2: return "a Vector2i"
		INT3: return "a Vector3i"
		INT4: return "a Vector4i"
		QUATERNION: return "a Quaternion"
		COLOR: return "a Color"
		BOOL: return "a bool"
		TEXT: return "a String"
		ENTITY: return "a node in the match"
		PLAYER: return "a player's number"
		CHAR: return "a letter's code, an int,"
		STRUCT: return "a Dictionary with the fields of `%s`" % type
		MAP: return "a Dictionary (`%s`)" % type
		LIST, SET, ARRAY: return "an Array (`%s`)" % type
	match f.what:
		"enum": return "an int of the enum `%s`" % type
		"prefab": return "a scene's number (`%s`)" % type
		"int", "long", "byte": return "an int"
	return "a %s" % type


# What `v` is, given where something else was wanted
static func _given(v) -> String:
	match typeof(v):
		TYPE_NIL: return "nothing"
		TYPE_BOOL, TYPE_INT: return str(v)
		TYPE_FLOAT: return "the float %s" % str(v)
		TYPE_STRING, TYPE_STRING_NAME: return "the text \"%s\"" % (str(v) if str(v).length() <= 40 else str(v).left(40) + "...")
		TYPE_DICTIONARY: return "a Dictionary"
		TYPE_OBJECT: return "an Object that isn't a node of the match"
	if typeof(v) >= TYPE_ARRAY:
		return "%d value%s" % [v.size(), "" if v.size() == 1 else "s"]
	return "%s %s" % ["an" if type_string(typeof(v))[0] in "AEIO" else "a", type_string(typeof(v))]


# Why a value isn't what `f` takes: [the words before where it is, where within the value given, the words after]
func _unlike(f: Dictionary, v) -> Array:
	if f.code == OTHER:
		return ["takes a %s for " % f.type, "", ", which can't be given from here. Take %s in its place" % (
			"a list, and fill the grid from it," if f.type.begins_with("Grid") else "numbers, vectors, text, entities, or structs and lists of those")]
	return ["takes %s for " % _label(f), "", ", not %s" % _given(v)]


# ...`v` being an int that is out of what it keeps, or no int
func _outside(f: Dictionary, v, least: int, most: int) -> Array:
	if typeof(v) != TYPE_INT:
		return _unlike(f, v)
	return ["takes %s from %d to %d for " % [_label(f), least, most], "", ", not %d" % v]


# ...found in a part of it, `at` there: "[2]", ".name"
static func _within(at: String, why: Array) -> Array:
	return [why[0], at + why[1], why[2]] if not why.is_empty() else why


static func _said(f: Dictionary, why: Array) -> String:
	return "%s`%s%s`%s" % [why[0], f.name, why[1], why[2]]


# One value into its field: FITS, or why it isn't what the field takes. What text, a list and a map hold goes in
# `entries`, and the field says which. The extension takes the same values, and says the same of others
# (purr_view_writer, purr/embed_view.h).
func _put(bytes: PackedByteArray, at: int, f: Dictionary, v, entries: Array, depth: int) -> Array:
	var tv := typeof(v)
	var code: int = f.get("code", -1)
	if code < 0:
		code = _code_of(f)
	match code:
		FLOAT, DOUBLE:
			if tv != TYPE_FLOAT and tv != TYPE_INT:
				return _unlike(f, v)
			if code == FLOAT:
				bytes.encode_float(at, v)
			else:
				bytes.encode_double(at, v)
		FLOAT2, FLOAT3, FLOAT4, QUATERNION, COLOR:
			var parts: Array = PARTS[code]
			if tv != parts[0] and tv != parts[2]:
				return _unlike(f, v)
			for k: int in parts[1]:
				bytes.encode_float(at + k * 4, v[k])
		INT2, INT3, INT4:
			var parts: Array = PARTS[code]
			if tv != parts[0]:
				return _unlike(f, v)
			for k: int in parts[1]:
				bytes.encode_s32(at + k * 4, v[k])
		INT:
			var most := prefabs.size() if f.what == "prefab" else 2147483647
			var least := 0 if f.what == "prefab" else -2147483648
			if v == null and least == 0:
				v = 0   # No prefab
			elif tv != TYPE_INT or v < least or v > most:
				return _outside(f, v, least, most)
			bytes.encode_s32(at, v)
		LONG:
			if tv != TYPE_INT:
				return _unlike(f, v)
			bytes.encode_s64(at, v)
		BYTE:
			if tv != TYPE_INT or v < 0 or v > 255:
				return _outside(f, v, 0, 255)
			bytes.encode_u8(at, v)
		SHORT:
			if tv != TYPE_INT or v < 0 or v > 65535:
				return _outside(f, v, 0, 65535)
			bytes.encode_u16(at, v)
		BOOL:
			if tv != TYPE_BOOL:
				return _unlike(f, v)
			bytes.encode_u8(at, 1 if v else 0)
		PLAYER, CHAR:
			var most := 0xFFFFFFFF if code == PLAYER else 0x10FFFF
			if tv != TYPE_INT or v < 0 or v > most:
				return _outside(f, v, 0, most)
			bytes.encode_u32(at, v)
		ENTITY, LOCAL_ENTITY:
			if v != null and tv != TYPE_DICTIONARY:
				return _unlike(f, v)
			if v != null and (typeof(v.get("birth")) != TYPE_INT or typeof(v.get("lineage")) != TYPE_INT):
				return ["takes %s for " % _label(f), "", ", not a Dictionary without its `birth` and `lineage`"]
			bytes.encode_u64(at, v.birth if v != null else 0)
			bytes.encode_u64(at + 8, v.lineage if v != null else 0)
		TEXT:
			if v != null and tv != TYPE_STRING and tv != TYPE_STRING_NAME:
				return _unlike(f, v)
			_put_entry(bytes, at, f, entries, String(v).to_utf8_buffer() if v != null else PackedByteArray())
		LANES:
			var numbers := _numbers_of(f, v)
			if numbers.is_empty():
				return _unlike(f, v)
			for k in numbers.size():
				if f.what == "double" or f.what == "doubleMatrix":
					bytes.encode_double(at + k * 8, numbers[k])
				elif f.what == "Godot.Rect2i":
					bytes.encode_s32(at + k * 4, numbers[k])
				else:
					bytes.encode_float(at + k * 4, numbers[k])
		OPTIONAL:   # Kept as its value and whether it's there: null, or the value itself
			for k in int(f.size):
				bytes[at + k] = 0
			if v != null:
				var of: Array = types[int(f.ref)].fields
				bytes[at + int(of[1].offset)] = 1
				return _put(bytes, at + int(of[0].offset), of[0], v, entries, depth + 1)
		STRUCT:
			if tv != TYPE_DICTIONARY or depth >= NESTED:
				return _unlike(f, v)
			for g: Dictionary in types[int(f.ref)].get("fields", []):
				if not v.has(g.name):
					return ["was given no ", ".%s" % g.name, ": a `%s` needs each of its fields" % f.type]
				var why := _within(".%s" % g.name, _put(bytes, at + int(g.offset), g, v[g.name], entries, depth + 1))
				if not why.is_empty():
					return why
		ARRAY:
			if tv < TYPE_ARRAY or v.size() != int(f.count):
				return _unlike(f, v)
			return _put_each(bytes, at, f.holds, v, "", entries, depth)
		LIST, MAP, SET:
			var body := PackedByteArray()
			var why := _put_held(body, f, v, entries, depth) if v != null else FITS
			if not why.is_empty():
				return why
			_put_entry(bytes, at, f, entries, body)
		_:
			return _unlike(f, v)
	return FITS


# The numbers of `v` as `f` keeps them, a matrix by its columns; none for a value of another type
static func _numbers_of(f: Dictionary, v) -> Array:
	match f.what:
		"rect", "Godot.Rect2":
			if v is Rect2 or v is Rect2i: return [v.position.x, v.position.y, v.size.x, v.size.y]
		"Godot.Rect2i":
			if v is Rect2i: return [v.position.x, v.position.y, v.size.x, v.size.y]
		"Godot.AABB":
			if v is AABB: return [v.position.x, v.position.y, v.position.z, v.size.x, v.size.y, v.size.z]
		"double":
			var types_of: Array = [[], [], [TYPE_VECTOR2, TYPE_VECTOR2I], [TYPE_VECTOR3, TYPE_VECTOR3I], [TYPE_VECTOR4, TYPE_VECTOR4I]][int(f.dim)]
			if typeof(v) in types_of: return range(int(f.dim)).map(func(k): return v[k])
		"matrix", "doubleMatrix":
			if (int(f.dim) == 2 and v is Transform2D and v.origin == Vector2.ZERO) or (int(f.dim) == 3 and v is Basis) or (int(f.dim) == 4 and v is Projection):
				var out := []
				for column in int(f.dim):
					for row in int(f.dim):
						out.append(v[column][row])
				return out
	return []


# What a list, a map or a set holds, into `body`: its elements side by side, or its entries as the game reads them (how
# many, the keys side by side to a multiple of 8, then a map's values). Empty for none.
func _put_held(body: PackedByteArray, f: Dictionary, v, entries: Array, depth: int) -> Array:
	var tv := typeof(v)
	var holds: Dictionary = f.holds
	if depth >= NESTED or ((tv != TYPE_DICTIONARY) if f.code == MAP else (tv < TYPE_ARRAY)):
		return _unlike(f, v)
	if v.is_empty():
		return FITS
	if f.code == LIST:
		var each := int(holds.size)
		if PACKED_AS.get(holds.code) == tv and holds.what != "prefab":   # The same bytes: one copy, and no walk
			var whole: PackedByteArray = v if tv == TYPE_PACKED_BYTE_ARRAY else v.to_byte_array()
			if whole.size() == v.size() * each:   # A Godot of double precision keeps a vector's parts as doubles
				body.append_array(whole)
				return FITS
		body.resize(v.size() * each)
		body.fill(0)
		return _put_each(body, 0, holds, v, "", entries, depth)
	var keys: Array = v.keys() if f.code == MAP else Array(v)
	var keys_size := (keys.size() * int(f.by.size) + 7) & ~7
	body.resize(8 + keys_size + (keys.size() * int(holds.size) if f.code == MAP else 0))
	body.fill(0)
	body.encode_u32(0, keys.size())
	var why := _put_each(body, 8, f.by, keys, "'s key" if f.code == MAP else "", entries, depth)
	return why if not why.is_empty() or f.code == SET else _put_each(body, 8 + keys_size, holds, v.values(), "'s value", entries, depth)


func _put_each(body: PackedByteArray, at: int, f: Dictionary, values, which: String, entries: Array, depth: int) -> Array:
	var each := int(f.size)
	for i in values.size():
		var why := _put(body, at + i * each, f, values[i], entries, depth + 1)
		if not why.is_empty():
			return _within("[%d]%s" % [i, which], why)
	return FITS


# The vectors and matrices few games keep, whose doubles are Godot's own floats: its vectors have no others
static func _lanes(bytes: PackedByteArray, at: int, f: Dictionary) -> Variant:
	var n := []
	if RECTS.has(f.what):
		for k in RECTS[f.what]:
			n.append(bytes.decode_s32(at + k * 4) if f.what == "Godot.Rect2i" else bytes.decode_float(at + k * 4))
		match f.what:
			"Godot.Rect2": return Rect2(n[0], n[1], n[2], n[3])
			"Godot.Rect2i": return Rect2i(n[0], n[1], n[2], n[3])
		return AABB(Vector3(n[0], n[1], n[2]), Vector3(n[3], n[4], n[5]))
	var wide: bool = f.what == "double" or f.what == "doubleMatrix"
	var dim := int(f.dim)
	for k in (4 if f.what == "rect" else dim if f.what == "double" else dim * dim):
		n.append(bytes.decode_double(at + k * 8) if wide else bytes.decode_float(at + k * 4))
	if f.what == "rect":
		return Rect2(n[0], n[1], n[2], n[3])
	if f.what == "double":
		return Vector2(n[0], n[1]) if dim == 2 else Vector3(n[0], n[1], n[2]) if dim == 3 else Vector4(n[0], n[1], n[2], n[3])
	match dim:
		2: return Transform2D(Vector2(n[0], n[1]), Vector2(n[2], n[3]), Vector2.ZERO)
		3: return Basis(Vector3(n[0], n[1], n[2]), Vector3(n[3], n[4], n[5]), Vector3(n[6], n[7], n[8]))
	return Projection(Vector4(n[0], n[1], n[2], n[3]), Vector4(n[4], n[5], n[6], n[7]), Vector4(n[8], n[9], n[10], n[11]), Vector4(n[12], n[13], n[14], n[15]))


# The value of `f` at `at` in `bytes`: a packet's, or what one of its lists or maps holds
func _field(bytes: PackedByteArray, at: int, f: Dictionary, packet: RefCounted = null, lists := ARRAYS, depth := 0) -> Variant:
	var code: int = f.get("code", -1)
	if code < 0:
		code = _code_of(f)
	match code:
		FLOAT:
			return bytes.decode_float(at)
		INT:
			return bytes.decode_s32(at)
		BOOL:
			return bytes.decode_u8(at) != 0
		FLOAT3:
			return Vector3(bytes.decode_float(at), bytes.decode_float(at + 4), bytes.decode_float(at + 8))
		QUATERNION:
			return Quaternion(bytes.decode_float(at), bytes.decode_float(at + 4), bytes.decode_float(at + 8), bytes.decode_float(at + 12))
		FLOAT2:
			return Vector2(bytes.decode_float(at), bytes.decode_float(at + 4))
		FLOAT4:
			return Vector4(bytes.decode_float(at), bytes.decode_float(at + 4), bytes.decode_float(at + 8), bytes.decode_float(at + 12))
		COLOR:
			return Color(bytes.decode_float(at), bytes.decode_float(at + 4), bytes.decode_float(at + 8), bytes.decode_float(at + 12))
		ENTITY:
			return {"birth": bytes.decode_u64(at), "lineage": bytes.decode_u64(at + 8)}
		PLAYER, CHAR:
			return bytes.decode_u32(at)
		BYTE:
			return bytes.decode_u8(at)
		SHORT:
			return bytes.decode_u16(at)
		LONG:
			return bytes.decode_s64(at)
		DOUBLE:
			return bytes.decode_double(at)
		INT2:
			return Vector2i(bytes.decode_s32(at), bytes.decode_s32(at + 4))
		INT3:
			return Vector3i(bytes.decode_s32(at), bytes.decode_s32(at + 4), bytes.decode_s32(at + 8))
		INT4:
			return Vector4i(bytes.decode_s32(at), bytes.decode_s32(at + 4), bytes.decode_s32(at + 8), bytes.decode_s32(at + 12))
		LANES:
			return _lanes(bytes, at, f)
		LOCAL_ENTITY:   # This machine's own, which no node of the match is
			return {"birth": bytes.decode_u64(at), "lineage": bytes.decode_u64(at + 8), "local": true}
		STRUCT, OPTIONAL:
			if depth < NESTED:
				return _decode(bytes, at, types[int(f.ref)], packet, ARRAYS if lists & OWN else lists, depth + 1)
		ARRAY:
			return _each(bytes, at, int(f.count) if depth < NESTED else 0, f.holds, packet, ARRAYS if lists & OWN else lists, depth)
		OTHER:   # A grid, a C library's state: what it is, which is no value of anything
			return "<%s: Godot isn't given one>" % f.get("type", "")
		TEXT:
			if packet != null:
				return packet._entry(bytes.decode_u32(at)).get_string_from_utf8()
		LIST, MAP, SET:
			if packet != null:
				var body: PackedByteArray = packet._entry(bytes.decode_u32(at)) if depth < NESTED else PackedByteArray()
				if code == LIST:
					return _list(body, f.holds, packet, lists & ~OWN, depth)
				return _held(body, f, packet, ARRAYS if lists & OWN else lists, depth)
	return bytes.slice(at, at + int(f.get("size", 0)))


# A list's elements, side by side in `body`
func _list(body: PackedByteArray, f: Dictionary, packet: RefCounted, lists: int, depth: int) -> Variant:
	var each := int(f.get("size", 0))
	if each <= 0 or body.size() % each != 0:
		body = PackedByteArray()
	var whole = null   # What Godot makes in one copy
	match f.code:
		FLOAT: whole = body.to_float32_array()
		INT: whole = body.to_int32_array()
		FLOAT2: whole = body.to_vector2_array()
		FLOAT3: whole = body.to_vector3_array()
		FLOAT4: whole = body.to_vector4_array()
		COLOR: whole = body.to_color_array()
		LONG: whole = body.to_int64_array()
		DOUBLE: whole = body.to_float64_array()
		BYTE: whole = body
		BOOL: whole = body if lists & BOOLS else null
	if whole != null:
		return whole if lists & WHOLE else Array(whole)
	@warning_ignore("integer_division")
	return _each(body, 0, body.size() / maxi(each, 1), f, packet, lists, depth)


# A map's entries as a Dictionary, in the order they were added, and a set's as an Array
func _held(body: PackedByteArray, f: Dictionary, packet: RefCounted, lists: int, depth: int) -> Variant:
	var by: Dictionary = f.by
	var holds: Dictionary = f.holds
	var size := int(by.get("size", 0))
	var count := body.decode_u32(0) if body.size() >= 8 and size > 0 else 0
	if count == 0:
		return [] if f.code == SET else {}
	if f.code == SET:
		@warning_ignore("integer_division")
		return _each(body, 8, mini(count, (body.size() - 8) / size), by, packet, lists, depth)
	var out := {}
	var value := int(holds.get("size", 0))
	var values := 8 + ((count * size + 7) & ~7)
	if value > 0 and values <= body.size():
		@warning_ignore("integer_division")
		for i in mini(count, (body.size() - values) / value):
			out[_field(body, 8 + i * size, by, packet, lists, depth + 1)] = _field(body, values + i * value, holds, packet, lists, depth + 1)
	return out


func _each(body: PackedByteArray, at: int, count: int, f: Dictionary, packet: RefCounted, lists: int, depth: int) -> Array:
	var out := []
	out.resize(count)
	var each := int(f.get("size", 0))
	for i in count:
		out[i] = _field(body, at + i * each, f, packet, lists, depth + 1)
	return out
