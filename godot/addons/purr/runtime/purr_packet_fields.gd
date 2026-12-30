# A packet's fields as bytes and back (purr_packets.gd). An object's go in the order of their names, each as few bytes as it
# needs with nothing between them. The bytes that come are another player's, so nothing in them is believed: a length past
# what is left ends the reading.
extends RefCounted

const DEEPEST := 16
const NOT_FINITE := "has a number that is NaN or infinite"
const HOLDS := "Use numbers, bools, text, vectors, colors, nodes of the match, and arrays, dictionaries and objects of your own classes with those. A field whose name starts with `_` isn't sent."


class _Checks:
	static func name_of(script: Script) -> String:
		if script == null:
			return "null"
		return script.get_global_name() if script.get_global_name() != "" else script.resource_path

	# An object that is no longer there, which `== null` says a null is too
	static func freed(value: Variant) -> bool:
		return typeof(value) == TYPE_OBJECT and not is_instance_valid(value) and str(value) == "<Freed Object>"

	# Of numbers as Godot writes them, in 4 bytes or in 8
	static func all_finite(bytes: PackedByteArray, wide: bool) -> bool:
		if wide:
			for value in bytes.to_float64_array():
				if not is_finite(value):
					return false
		else:
			for value in bytes.to_float32_array():
				if not is_finite(value):
					return false
		return true

	# Whether this Godot was built with double precision, which its vectors then have
	static func wide() -> bool:
		return var_to_bytes(Vector2()).size() > 12


class _Out:
	var stream := StreamPeerBuffer.new()
	var wrong := ""   # What is in it that no packet holds, after its class's name
	var depth := 0
	var runner: Node

	func start() -> void:
		stream.clear()
		wrong = ""
		depth = 0

	# A number from 0 in few bytes: 7 bits in each, the last without its top bit
	func count(value: int) -> void:
		while value & ~0x7f:
			stream.put_u8(value & 0x7f | 0x80)
			value = value >> 7 & 0x01ffffffffffffff
		stream.put_u8(value)

	func bytes(value: PackedByteArray) -> void:
		count(value.size())
		if not value.is_empty():
			stream.put_data(value)

	func refuse(why: String) -> void:
		if wrong == "":
			wrong = why

	# Whether it may go another level into a list or an object: one that holds itself has no end
	func deeper() -> bool:
		depth += 1
		if depth > DEEPEST:
			refuse("is nested more than %d levels deep" % DEEPEST)
		return depth <= DEEPEST


class _In:
	var stream := StreamPeerBuffer.new()
	var wrong := false
	var depth := 0
	var runner: Node

	func start(bytes_: PackedByteArray) -> void:
		stream.data_array = bytes_   # (which goes back to its first byte)
		wrong = false
		depth = 0

	# Everything was read as it was written
	func whole() -> bool:
		return not wrong and stream.get_available_bytes() == 0

	func has(size: int) -> bool:
		if size < 0 or size > stream.get_available_bytes():
			wrong = true
		return not wrong

	func count() -> int:
		var value := 0
		var shift := 0
		while shift < 64 and has(1):
			var part := stream.get_u8()
			value |= (part & 0x7f) << shift
			if part < 0x80:
				return value
			shift += 7
		wrong = true
		return 0

	# How many of `each` bytes at least a list has: no more than are left
	func length(each: int) -> int:
		var value := count()
		if value < 0 or value > stream.get_available_bytes() / each:
			wrong = true
		return 0 if wrong else value

	func data(size: int) -> PackedByteArray:
		return stream.get_data(size)[1] if size > 0 and has(size) else PackedByteArray()

	func deeper() -> bool:
		depth += 1
		if depth > DEEPEST:
			wrong = true
		return not wrong


# What writes a field's value and reads it back. `shape`: what it is, in the words every machine has for it
class _Codec:
	var shape := ""

	func write(_out: _Out, _value: Variant) -> void:
		pass

	func read(_in: _In) -> Variant:
		return null


class _Bool extends _Codec:
	func _init() -> void:
		shape = "bool"

	func write(out: _Out, value: Variant) -> void:
		out.stream.put_u8(1 if value else 0)

	func read(from: _In) -> Variant:
		return from.has(1) and from.stream.get_u8() != 0


# A small one takes few bytes, below 0 too
class _Int extends _Codec:
	func _init() -> void:
		shape = "int"

	func write(out: _Out, value: Variant) -> void:
		var number: int = value
		out.count(number << 1 ^ number >> 63)

	func read(from: _In) -> Variant:
		var number := from.count()
		return number >> 1 & 0x7fffffffffffffff ^ -(number & 1)


class _Float extends _Codec:
	func _init() -> void:
		shape = "float"

	func write(out: _Out, value: Variant) -> void:
		if not is_finite(value):
			out.refuse(NOT_FINITE)
		out.stream.put_double(value)

	func read(from: _In) -> Variant:
		var value := from.stream.get_double() if from.has(8) else 0.0
		if not is_finite(value):
			from.wrong = true
		return value


# A String, a StringName or a NodePath
class _Text extends _Codec:
	var type: int

	func _init(type_: int) -> void:
		type = type_
		shape = type_string(type)

	func write(out: _Out, value: Variant) -> void:
		out.bytes(str(value).to_utf8_buffer())

	func read(from: _In) -> Variant:
		return type_convert(from.data(from.length(1)).get_string_from_utf8(), type)


# A vector, a transform, a color...: as Godot writes it (var_to_bytes) without the word that says what it is
class _Fixed extends _Codec:
	var type: int
	var head: PackedByteArray
	var size: int
	var whole_numbers: bool

	func _init(type_: int) -> void:
		type = type_
		var none := var_to_bytes(type_convert(null, type))
		head = none.slice(0, 4)
		size = none.size() - 4
		whole_numbers = type in [TYPE_VECTOR2I, TYPE_VECTOR3I, TYPE_VECTOR4I, TYPE_RECT2I]
		shape = "%s:%d" % [type_string(type), size]

	func write(out: _Out, value: Variant) -> void:
		var bytes := var_to_bytes(value).slice(4)
		if not whole_numbers and not _Checks.all_finite(bytes, type != TYPE_COLOR and _Checks.wide()):
			out.refuse(NOT_FINITE)
		out.stream.put_data(bytes)

	func read(from: _In) -> Variant:
		var bytes := from.data(size)
		if from.wrong or not whole_numbers and not _Checks.all_finite(bytes, type != TYPE_COLOR and _Checks.wide()):
			from.wrong = true
			return type_convert(null, type)
		return bytes_to_var(head + bytes)


# A packed array of numbers, vectors or colors
class _Packed extends _Codec:
	var type: int
	var head: PackedByteArray
	var each: int
	var whole_numbers: bool

	func _init(type_: int) -> void:
		type = type_
		var one: Variant = type_convert([], type)
		one.resize(1)
		var bytes := var_to_bytes(one)
		head = bytes.slice(0, 4)
		each = 1 if type == TYPE_PACKED_BYTE_ARRAY else bytes.size() - 8
		whole_numbers = type in [TYPE_PACKED_BYTE_ARRAY, TYPE_PACKED_INT32_ARRAY, TYPE_PACKED_INT64_ARRAY]
		shape = "[%s:%d]" % [type_string(type), each]

	func wide() -> bool:
		return type == TYPE_PACKED_FLOAT64_ARRAY or type in [TYPE_PACKED_VECTOR2_ARRAY, TYPE_PACKED_VECTOR3_ARRAY, TYPE_PACKED_VECTOR4_ARRAY] and _Checks.wide()

	func write(out: _Out, value: Variant) -> void:
		if type == TYPE_PACKED_BYTE_ARRAY:
			out.bytes(value)
			return
		out.count(value.size())
		var bytes := var_to_bytes(value).slice(8)
		if not whole_numbers and not _Checks.all_finite(bytes, wide()):
			out.refuse(NOT_FINITE)
		if not bytes.is_empty():
			out.stream.put_data(bytes)

	func read(from: _In) -> Variant:
		var length := from.length(each)
		var bytes := from.data(length * each)
		if type == TYPE_PACKED_BYTE_ARRAY:
			return bytes
		if from.wrong or not whole_numbers and not _Checks.all_finite(bytes, wide()):
			from.wrong = true
			return type_convert([], type)
		var said := PackedByteArray([0, 0, 0, 0])
		said.encode_u32(0, length)
		return bytes_to_var(head + said + bytes)


class _Texts extends _Codec:
	var text := _Text.new(TYPE_STRING)

	func _init() -> void:
		shape = "[String]"

	func write(out: _Out, value: Variant) -> void:
		out.count(value.size())
		for one: String in value:
			text.write(out, one)

	func read(from: _In) -> Variant:
		var all := PackedStringArray()
		for i in from.length(1):
			all.append(text.read(from))
		return all


class _Plain:
	# What writes and reads one of Godot's own types, null for the others
	static func of(type: int) -> _Codec:
		match type:
			TYPE_BOOL: return _Bool.new()
			TYPE_INT: return _Int.new()
			TYPE_FLOAT: return _Float.new()
			TYPE_STRING, TYPE_STRING_NAME, TYPE_NODE_PATH: return _Text.new(type)
			TYPE_PACKED_STRING_ARRAY: return _Texts.new()
		if type >= TYPE_VECTOR2 and type <= TYPE_COLOR:
			return _Fixed.new(type)
		if type >= TYPE_PACKED_BYTE_ARRAY and type < TYPE_MAX:
			return _Packed.new(type)
		return null


class _List extends _Codec:
	var of: _Codec
	var like: Array   # An empty one of the same type

	func _init(like_: Array, of_: _Codec) -> void:
		like = like_
		of = of_
		shape = "[%s]" % of.shape

	func write(out: _Out, value: Variant) -> void:
		out.count(value.size())
		if out.deeper():
			for one: Variant in value:
				of.write(out, one)
		out.depth -= 1

	func read(from: _In) -> Variant:
		var all := like.duplicate()
		var length := from.length(1)
		if from.deeper():
			for i in length:
				all.append(of.read(from))
				if from.wrong:
					break
		from.depth -= 1
		return all


class _Map extends _Codec:
	var key: _Codec
	var of: _Codec
	var like: Dictionary

	func _init(like_: Dictionary, key_: _Codec, of_: _Codec) -> void:
		like = like_
		key = key_
		of = of_
		shape = "map<%s,%s>" % [key.shape, of.shape]

	func write(out: _Out, value: Variant) -> void:
		out.count(value.size())
		if out.deeper():
			for one: Variant in value:
				key.write(out, one)
				of.write(out, value[one])
		out.depth -= 1

	func read(from: _In) -> Variant:
		var all := like.duplicate()
		var length := from.length(2)
		if from.deeper():
			for i in length:
				var name: Variant = key.read(from)
				var value: Variant = of.read(from)
				if from.wrong:
					break
				all[name] = value
		from.depth -= 1
		return all


# A node of the match: its entity. Who hears it gets the node that shows that entity there, null where none does or it's of
# another class
class _NodeCodec extends _Codec:
	var native: StringName
	var source: Script

	func _init(native_: StringName, script_: Script) -> void:
		native = native_
		source = script_
		shape = "entity"

	func write(out: _Out, value: Variant) -> void:
		var entity := {}
		if is_instance_valid(value):
			entity = out.runner._entity_of_node(value)
			if entity.is_empty():
				out.refuse("has the node %s, which isn't in the match" % value.name)
		elif _Checks.freed(value):
			out.refuse("has a node that was freed")
		out.count(int(entity.get("birth", 0)))
		out.count(int(entity.get("lineage", 0)))

	func read(from: _In) -> Variant:
		var birth := from.count()
		var lineage := from.count()
		if from.wrong or birth == 0 and lineage == 0:
			return null
		var node: Node = from.runner._node_of_ids(birth, lineage)
		if node == null or not node.is_class(native) or source != null and not is_instance_of(node, source):
			return null
		return node


# A value whose type nothing says (`var data`, an Array's): which it is goes before it
class _Any extends _Codec:
	func _init() -> void:
		shape = "any"

	func write(out: _Out, value: Variant) -> void:
		var type := typeof(value)
		if type == TYPE_OBJECT and value == null and not _Checks.freed(value):
			type = TYPE_NIL
		var codec := _Plain.of(type)
		if codec == null and type == TYPE_OBJECT:
			if not is_instance_valid(value) or value is Node:
				codec = _NodeCodec.new(&"Node", null)
			else:
				out.refuse("has an object (%s) in a field or a list that doesn't say its class: declare it, as in `var slot: Slot` or `Array[Slot]`" % value)
		elif codec == null and type != TYPE_NIL and type != TYPE_ARRAY and type != TYPE_DICTIONARY:
			out.refuse("has a %s, which a packet can't hold" % type_string(type))
		out.stream.put_u8(type)
		if codec != null:
			codec.write(out, value)
		elif type == TYPE_ARRAY:   # (which keeps a type that is one of Godot's own: `Array[int]`)
			var of: int = value.get_typed_builtin()
			out.stream.put_u8(0 if of == TYPE_OBJECT else of)
			_List.new([], self).write(out, value)
		elif type == TYPE_DICTIONARY:
			_Map.new({}, self, self).write(out, value)

	func read(from: _In) -> Variant:
		var type := from.stream.get_u8() if from.has(1) else TYPE_NIL
		var codec := _Plain.of(type)
		if codec != null:
			return codec.read(from)
		match type:
			TYPE_NIL:
				return null
			TYPE_OBJECT:
				return _NodeCodec.new(&"Node", null).read(from)
			TYPE_ARRAY:
				var of := from.stream.get_u8() if from.has(1) else TYPE_NIL
				var all: Array = _List.new([], self).read(from)
				if of == TYPE_NIL:
					return all
				if of < TYPE_MAX and of != TYPE_OBJECT and all.all(func(one: Variant) -> bool: return typeof(one) == of):
					return Array(all, of, &"", null)
			TYPE_DICTIONARY:
				return _Map.new({}, self, self).read(from)
		from.wrong = true
		return null


# An object of a class of the game's, or the packet itself: its fields
class _Record extends _Codec:
	var source: Script
	var name := ""
	var fields: Array[StringName] = []
	var codecs: Array[_Codec] = []
	var _like := {}   # What dict_to_inst makes one from: `new` would run its `_init`, which may need arguments

	# Which class it is. "", or why it can't be
	func of(script_: Script, one: Object) -> String:
		source = script_
		name = _Checks.name_of(source)
		if name != "":
			_like = {"@path": source.resource_path, "@subpath": NodePath()}
			return ""
		# A class in another script: only one of it says where it is
		if one == null:
			for method in source.get_script_method_list():
				if method.name == "_init" and method.args.size() > method.default_args.size():
					name = "a class whose _init needs arguments"
					return "it is inside another script. Give each argument a default (`func _init(sequence := 0)`), or move the class to its own file with a class_name."
			one = source.new()
		var said := inst_to_dict(one)
		if not said.has("@path"):
			name = "a script made as the game runs"
			return "it isn't in a file. Save it as a script with a class_name."
		_like = {"@path": said["@path"], "@subpath": said["@subpath"]}
		name = "%s::%s" % [said["@path"], said["@subpath"]]
		return ""

	func made() -> Object:
		return dict_to_inst(_like)

	func write_fields(out: _Out, value: Object) -> void:
		if out.deeper():
			for i in fields.size():
				codecs[i].write(out, value.get(fields[i]))
		out.depth -= 1

	func read_fields(from: _In, into: Object) -> void:
		if from.deeper():
			for i in fields.size():
				var value: Variant = codecs[i].read(from)
				if from.wrong:
					break
				into.set(fields[i], value)
		from.depth -= 1

	func write(out: _Out, value: Variant) -> void:
		out.stream.put_u8(1 if is_instance_valid(value) else 0)
		if not is_instance_valid(value):
			return
		if value.get_script() != source:
			out.refuse("has a %s where it says %s, so the fields only that has would be lost" % [_Checks.name_of(value.get_script()), name])
			return
		write_fields(out, value)

	func read(from: _In) -> Variant:
		if not from.has(1) or from.stream.get_u8() == 0:
			return null
		var value := made()
		read_fields(from, value)
		return value


# One of a class that holds itself, inside it
class _Again extends _Codec:
	var of: WeakRef   # (its own, which would else be kept by itself)

	func _init(of_: _Record) -> void:
		of = weakref(of_)
		shape = "^" + of_.name

	func write(out: _Out, value: Variant) -> void:
		of.get_ref().write(out, value)

	func read(from: _In) -> Variant:
		return of.get_ref().read(from)


# What writes and reads each field of a class. Last, as it names the classes above and none of them names it: Godot 4.5 may
# crash as it quits on classes that name each other in a circle
class _Kinds:
	# What writes and reads a value of a type as a field says it, or a text: why nothing does. `value`: what the field starts
	# with. `making`: the classes it is inside of
	static func codec_of(type: int, native: StringName, script: Script, value: Variant, making: Dictionary, where: String) -> Variant:
		var known := _Plain.of(type)
		if known != null:
			return known
		match type:
			TYPE_NIL:
				return _Any.new()
			TYPE_ARRAY:
				var like: Array = value.duplicate() if value is Array else []
				like.clear()
				var item := codec_of(like.get_typed_builtin(), like.get_typed_class_name(), like.get_typed_script(), null, making, where + "'s items")
				return item if item is String else _List.new(like, item)
			TYPE_DICTIONARY:
				var like: Dictionary = value.duplicate() if value is Dictionary else {}
				like.clear()
				var key := codec_of(like.get_typed_key_builtin(), like.get_typed_key_class_name(), like.get_typed_key_script(), null, making, where + "'s keys")
				if key is String:
					return key
				var item := codec_of(like.get_typed_value_builtin(), like.get_typed_value_class_name(), like.get_typed_value_script(), null, making, where + "'s values")
				return item if item is String else _Map.new(like, key, item)
			TYPE_OBJECT:
				return codec_of_class(native, script, value, making, where)
		return "%s is a %s, which a packet can't hold. %s" % [where, type_string(type), HOLDS]

	static func codec_of_class(native: StringName, script: Script, value: Variant, making: Dictionary, where: String) -> Variant:
		if script == null and not ClassDB.class_exists(native):   # A script's class_name
			for one in ProjectSettings.get_global_class_list():
				if one["class"] == native:
					script = load(one.path)
			if script == null:
				return "%s is a %s, whose script can't be loaded." % [where, native]
		if script != null:
			native = script.get_instance_base_type()
		if ClassDB.is_parent_class(native, &"Node"):
			return _NodeCodec.new(native, script)
		if script == null and is_instance_valid(value):   # (a class in another script says only what Godot's class it extends)
			script = value.get_script()
		if script == null and native == &"RefCounted":
			return "%s doesn't say which class it is, as that has no class_name. Give the class one, or the field a value to start with: `var slot := Slot.new()`." % where
		if not (script is GDScript) or native != &"RefCounted":
			return "%s is a %s, which a packet can't hold. %s" % [where, _Checks.name_of(script) if script else String(native),
				"Send its resource_path, or a number that says which it is." if ClassDB.is_parent_class(native, &"Resource") else HOLDS]
		if making.has(script):
			return _Again.new(making[script])
		var made := _Record.new()
		making[script] = made
		var why := made.of(script, value if is_instance_valid(value) and value.get_script() == script else null)
		if why == "":
			why = fields_of(made, making, where)
		elif why != "":
			why = "%s: %s" % [where, why]
		making.erase(script)
		return why if why != "" else made

	# Every `var` of a class, those of the classes above too, by name. "", or which can't be sent
	static func fields_of(record: _Record, making: Dictionary, where: String) -> String:
		var named := {}
		for p in record.source.get_script_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and not p.name.begins_with("_"):
				named[p.name] = p
		var names := named.keys()
		names.sort()
		var shapes := PackedStringArray()
		var fresh := record.made()
		for field: String in names:
			var p: Dictionary = named[field]
			var made_ := codec_of(p.type, p.class_name, null, fresh.get(field), making, "%s.%s" % [where, field])
			if made_ is String:
				return made_
			record.fields.append(StringName(field))
			record.codecs.append(made_)
			shapes.append("%s:%s" % [field, made_.shape])
		record.shape = "{%s}" % ",".join(shapes)
		return ""
