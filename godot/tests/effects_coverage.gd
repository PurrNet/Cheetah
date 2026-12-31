extends SceneTree
## A call that does something in every place a member of Godot's takes a value: what the member is asked of, and each of its
## arguments. tests/same_answers puts such calls in every place of GDScript, and runs both. A match's nodes it can't run, and
## the Purr a member becomes may name what it's given twice, in another order (`a.direction_to(b)` is `b - a`), or not at all.
## So each member of Godot's own types, of the nodes the lowering knows and of Cheetah's classes is used by itself, alone, for a
## local, and in a condition nothing can be written before, with a call in each place. The Purr has each call once, in GDScript's
## order, or the line is refused. The other hosts have the same (compiler/csharp/Cli/EffectsCoverage.cs, web/tests/effects_coverage.mjs).
##
## Run in a copy of the demo by tests/run.cmake (MODE=effects), headless, with `-- <what godot --dump-extension-api writes>`, and
## `<k>/<n>` after it for one of `n` parts.

const TYPES := ["bool", "int", "float", "String", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", "Rect2", "Rect2i",
	"Transform2D", "Plane", "Quaternion", "AABB", "Basis", "Transform3D", "Color", "StringName", "Array", "Dictionary"]
const SIGNS := ["+", "-", "*", "/", "%", "**", "==", "!=", "<", "<=", ">", ">=", "&", "|", "^", "<<", ">>", "and", "or", "in"]
const ASKED := {"bool": "%s", "int": "%s > 0", "float": "%s > 0.0", "String": "%s != \"\"", "Vector2": "%s.x > 0.0", "Vector3": "%s.x > 0.0", "Quaternion": "%s.x > 0.0", "Color": "%s.r > 0.0"}

var types: Array[String] = []   # What the calls give: t0(), t1(), ...
var without := {}               # Those simulated code has none of: `t3`, or `.w3` where no field may be one
var uses: Array[Dictionary] = []   # {member, code, from, to, refused}
var calls := 100
var through := false


# A call that gives a `type`, and does something: it's found by its number. `through`: one that gives an object, whose
# field of that type is asked
func _call_of(type: String) -> String:
	if not types.has(type):
		types.append(type)
	calls += 1
	return ("of(%d).w%d" % [calls, types.find(type)]) if through else ("t%d(%d)" % [types.find(type), calls])


# `last`: GDScript works out what a method is asked of after its arguments
func _use(member: String, gives: String, code: Callable, alone := true, last := false) -> void:
	if alone:
		_add(member, code, "%s", last)
	if gives == "" or gives == "Variant":
		return
	if not alone:
		_add(member, code, "var kept: " + gives + " = %s", last)
	if ASKED.has(gives):
		_add(member, code, "if number > 1 and " + ASKED[gives] + ": number += 1", last)


func _add(member: String, code: Callable, line: String, last := false) -> void:
	for by: bool in [false, true]:
		through = by
		var from := calls + 1
		var text: String = line % code.call()
		var order := range(from + 1, calls + 1) + [from] if last else range(from, calls + 1)
		uses.append({"member": member, "code": text, "order": order, "refused": ""})


# A type as GDScript says it; "" for one that is none of a value's
static func _type(said: String) -> String:
	if said.begins_with("enum::") or said.begins_with("bitfield::"):
		return "int"
	if said.begins_with("typedarray::"):
		return "Array[%s]" % _type(said.get_slice("::", 1)) if not said.contains(":", ) or not said.get_slice("::", 1).contains(":") else ""
	return "" if said.contains("*") or said.contains(",") or said in ["Callable", "Signal", "RID"] else said


func _call(member: String, on: String, method: Dictionary, gives: String) -> void:
	var takes: Array = method.get("arguments", [])
	if takes.any(func(a: Dictionary) -> bool: return _type(a.type) == ""):
		return
	var least := takes.size()
	while least > 0 and takes[least - 1].has("default_value"):
		least -= 1
	for count in ([takes.size(), least] if least < takes.size() else [least]):
		_use(member, gives, func() -> String:
			var whose := on if on == "" or method.get("is_static", false) else _call_of(on)
			if method.get("is_static", false):
				whose = on
			return (whose + "." if whose != "" else "") + method.name + "(" + ", ".join(takes.slice(0, count).map(func(a: Dictionary) -> String: return _call_of(_type(a.type)))) + ")",
			true, on != "" and not method.get("is_static", false))


func _members(api: Dictionary) -> void:
	for type: Dictionary in api.builtin_classes:
		if not type.name in TYPES:
			continue
		for member: Dictionary in type.get("members", []):
			_use("%s.%s" % [type.name, member.name], _type(member.type), func() -> String: return "%s.%s" % [_call_of(type.name), member.name], false)
		for method: Dictionary in type.get("methods", []):
			_call("%s.%s" % [type.name, method.name], type.name, method, _type(method.get("return_type", "")))
		for made: Dictionary in type.constructors:
			var takes: Array = made.get("arguments", [])
			if not takes.is_empty() and takes.all(func(a: Dictionary) -> bool: return _type(a.type) != ""):
				_use("%s()" % type.name, type.name, func() -> String: return "%s(%s)" % [type.name, ", ".join(takes.map(func(a: Dictionary) -> String: return _call_of(_type(a.type))))], false)
		for sign: Dictionary in type.operators:
			if sign.name in SIGNS and sign.get("right_type", "") != "Variant" and _type(sign.right_type) != "":
				_use("%s %s" % [type.name, sign.name], _type(sign.return_type), func() -> String: return "(%s %s %s)" % [_call_of(type.name), sign.name, _call_of(_type(sign.right_type))], false)
		if type.has("indexing_return_type") and type.name != "Dictionary":
			_use("%s[]" % type.name, _type(type.indexing_return_type), func() -> String: return "%s[%s]" % [_call_of(type.name), _call_of("int")], false)
	for function: Dictionary in api.utility_functions:
		if function.get("is_vararg", false):
			function.arguments = [{"type": "float"}, {"type": "float"}, {"type": "float"}]
		_call(function.name, "", function, _type(function.get("return_type", "")))
	# The nodes and resources the lowering knows by name
	var lowering := ""
	for file in DirAccess.get_files_at("res://addons/purr/build"):
		if file.begins_with("purr_lower"):
			lowering += FileAccess.get_file_as_string("res://addons/purr/build/" + file)
	var singles: Array = api.singletons.map(func(one: Dictionary) -> String: return one.name)
	for type: Dictionary in api.classes:
		if not lowering.contains("\"%s\"" % type.name):
			continue
		var on: String = type.name
		for method: Dictionary in type.get("methods", []):
			if not method.is_virtual:
				if on in singles:
					method.is_static = true
				_call("%s.%s" % [on, method.name], on, method, _type(method.get("return_value", {}).get("type", "")))
		if on in singles:
			continue
		for property: Dictionary in type.get("properties", []):
			var gives := _type(property.type)
			if gives == "" or property.name.contains("/"):
				continue
			_use("%s.%s" % [on, property.name], gives, func() -> String: return "%s.%s" % [_call_of(on), property.name], false)
			_add("%s.%s set" % [on, property.name], func() -> String: return "%s.%s = %s" % [_call_of(on), property.name, _call_of(gives)], "%s")
	# Cheetah's own
	for script: Dictionary in ProjectSettings.get_global_class_list():
		if not script.path.begins_with("res://addons/purr/runtime/") or not lowering.contains(script["class"]):
			continue
		var source: GDScript = load(script.path)
		for method in source.get_script_method_list():
			if method.name.begins_with("_") or method.name.begins_with("@"):
				continue
			var said := {"name": method.name, "is_static": method.flags & METHOD_FLAG_STATIC != 0, "arguments": method.args.map(func(a: Dictionary) -> Dictionary: return {"type": _said(a)})}
			for i in method.default_args.size():
				said.arguments[-1 - i].default_value = ""
			_call("%s.%s" % [script["class"], method.name], script["class"], said, _type(_said(method["return"])))
		for property in source.get_script_property_list():
			if property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE == 0 or property.name.begins_with("_") or _type(_said(property)) == "":
				continue
			var gives := _type(_said(property))
			_use("%s.%s" % [script["class"], property.name], gives, func() -> String: return "%s.%s" % [_call_of(script["class"]), property.name], false)
			_add("%s.%s set" % [script["class"], property.name], func() -> String: return "%s.%s = %s" % [_call_of(script["class"]), property.name, _call_of(gives)], "%s")


static func _said(value: Dictionary) -> String:
	if value.type == TYPE_OBJECT:
		return value["class_name"] if value["class_name"] != "" else "*"
	if value.type == TYPE_NIL:
		return "Variant" if value.usage & PROPERTY_USAGE_NIL_IS_VARIANT != 0 else ""
	if value.type == TYPE_ARRAY and value.hint == PROPERTY_HINT_ARRAY_TYPE and value.hint_string != "":
		return "typedarray::" + value.hint_string
	return type_string(value.type)


# Lowers the uses that aren't refused yet, and marks those that are now. The lowering, or null while some are
func _lowered(some: Array) -> PurrLower:
	var lines: Array = [null]
	var text := PackedStringArray()
	var line := func(code: String, of: Variant = null) -> void:
		text.append(code)
		lines.append(of)
	line.call("class_name Uses")
	line.call("extends SimulatedRigidBody3D")
	line.call("var number: int")
	line.call("var other: Uses")
	line.call("func of(n: int) -> Uses:\n\tnumber += n\n\treturn other")
	lines.append_array([null, null])
	var used := {}
	for use: Dictionary in some:
		if use.refused == "":
			for one in _asks(use.code):
				used[one] = true
	for one: String in used:
		var i := int(one.trim_prefix(".w").trim_prefix("t"))
		if one.begins_with("t"):
			line.call("var of%d: %s" % [i, types[i]], one)
			line.call("func t%d(n: int) -> %s:" % [i, types[i]], one)
			line.call("\tnumber += n", one)
			line.call("\treturn of%d" % i, one)
		elif ClassDB.class_exists(types[i]) or types[i].begins_with("Purr"):
			line.call("@onready var w%d: %s = $Part%d%s" % [i, types[i], i, ".shape" if types[i].contains("Shape") and not types[i].contains("Collision") else ""], one)
		else:
			line.call("var w%d: %s" % [i, types[i]], one)
	for i in some.size():
		if some[i].refused == "":
			line.call("#@simulate")
			line.call("func case_%d(_delta: float) -> void:" % i, some[i])
			line.call("\t" + some[i].code, some[i])
	var lower := PurrLower.new()
	if some[0].has("plain"):
		lower.plain = {"": true, "Uses": true}
	lower.lower([{"path": "res://uses.gd", "text": "\n".join(text) + "\n"}], [], {}, "Test")
	var refused := 0
	var wrong: Array = lower.errors.map(func(e: Dictionary) -> Array: return [e.line, e.code])
	if wrong.is_empty():
		var written := lower.text.split("\n")
		for i in written.size():
			if written[i].strip_edges() == PurrLowerCtx.LOST:
				wrong.append([lower.lines[i].line, "PUR0001"])
	for one: Array in wrong:
		var of: Variant = lines[one[0]] if one[0] < lines.size() else null
		if of is Dictionary and of.refused == "":
			of.refused = one[1]
			refused += 1
		elif of is String and not without.has(of):
			without[of] = one[1]
			refused += 1
	if refused == 0 and not wrong.is_empty():
		printerr("FAIL: the uses of Godot's members don't lower: %s" % [lower.errors.slice(0, 3)])
		quit(1)
		return lower
	return lower if refused == 0 else null


# Godot's own functions that are GDScript's, which its extension API doesn't name
const GDSCRIPTS := ["char", "convert", "is_instance_of", "len", "load", "ord", "preload", "range", "type_exists"]
var unlisted := 0


# The one list of what does nothing (purr_lower_harmless.gd): each name is a member there is, and what isn't on it does something
func _only_listed_is_harmless(api: Dictionary) -> void:
	var there := {}
	for type: Dictionary in api.builtin_classes:
		there["new " + type.name] = true
		for method: Dictionary in type.get("methods", []):
			there["%s.%s" % [type.name, method.name]] = true
	for function: Dictionary in api.utility_functions:
		there["." + function.name] = true
	for function in GDSCRIPTS:
		there["." + function] = true
	var scripts := {}
	for script: Dictionary in ProjectSettings.get_global_class_list():
		if script.path.begins_with("res://addons/purr/runtime/"):
			scripts[script["class"]] = load(script.path)
			var inner: Dictionary = scripts[script["class"]].get_script_constant_map()
			for name in inner:
				if inner[name] is GDScript:
					scripts["%s.%s" % [script["class"], name]] = inner[name]
	for name: String in scripts:
		there["new " + name] = true
		for method: Dictionary in scripts[name].get_script_method_list():
			there["%s.%s" % [name, method.name]] = true
	for name: String in PurrLowerHarmless.names():
		var of := name.get_slice(".", 0)
		if not there.has(name) and not ClassDB.class_has_method(of, name.get_slice(".", 1)) and not ClassDB.class_exists(name.trim_prefix("new ")):
			unlisted += 1
			printerr("FAIL purr_lower_harmless.gd lists `%s`, which is nowhere" % name)
		# One that is given what it may write in: these only read it (and PurrLowerHarmless.has knows of test_move's third)
		if name.get_slice(".", 1) in ["get_path_to", "is_ancestor_of", "is_greater_than", "overlaps_area", "overlaps_body", "cast_motion", "collide_shape", "get_rest_info", "intersect_point",
				"intersect_ray", "intersect_shape", "create", "test_move"] or not ClassDB.class_exists(of):
			continue
		for method in ClassDB.class_get_method_list(of, true):
			if method.name == name.get_slice(".", 1) and method.args.any(func(given: Dictionary) -> bool: return given.type in [TYPE_OBJECT, TYPE_ARRAY, TYPE_DICTIONARY] or given.type >= TYPE_PACKED_BYTE_ARRAY):
				unlisted += 1
				printerr("FAIL purr_lower_harmless.gd lists `%s`, which may write in what it's given" % name)

	# The game's own with a listed name, and members that no list has
	var lower := PurrLower.new()
	lower.lower([{"path": "res://named.gd", "text": """class_name Named
extends SimulatedCharacterBody3D
class Made:
	var a: int = 1
	func _init(by: int) -> void:
		a = by
	func size() -> int:
		return a
var marks: Array[int]
var map: Dictionary[int, int]
var at: Vector3
var made: Made = Made.new(1)
var other: Named
@onready var agent: PurrNavigationAgent3D = $Agent
func get_parent_node_3d() -> int:
	return 1
#@simulate
func listed(_delta: float) -> void:
	absf(1.0)
	Vector3(1, 2, 3)
	marks.size()
	marks.filter(func(x: int) -> bool: return x > 1)
	map.get(1, 2)
	at.dot(at)
	"a".length()
	is_on_floor()
	test_move(global_transform, at)
	other.get_child_count()
	agent.is_target_reached()
	get_viewport().get_camera_3d()
	Input.is_action_pressed("jump")
#@simulate
func others(_delta: float) -> void:
	randi()
	randf_range(1.0, 2.0)
	seed(1)
	made.size()
	Made.new(1)
	marks.push_back(1)
	marks.pop_front()
	marks.shuffle()
	map.get_or_add(1, 2)
	map.erase(1)
	give_ownership(1)
	other.give_ownership(1)
	move_and_slide()
	test_move(global_transform, at, met)
	queue_free()
	get_parent_node_3d()
	other.get_parent_node_3d()
	agent.get_next_path_position()
	push_error("a")
	unknown.size()
"""}], [], {}, "Test")
	var ctx := PurrLowerCtx.new(lower, lower._classes.Named, "system")
	for f: Dictionary in lower._classes.Named.funcs:
		if not f.name in ["listed", "others"]:
			continue
		if f.body.size() < 12:
			unlisted += 1
			printerr("FAIL `%s` has only %d lines" % [f.name, f.body.size()])
		for s: Dictionary in f.body:
			if PurrLowerHarmless.has(ctx, s.e) != (f.name == "listed"):
				unlisted += 1
				printerr("FAIL `%s`, by its name `%s`, counts as %s" % [PurrLowerOrder.text(s.e), PurrLowerHarmless.full_name(ctx, s.e), "doing something" if f.name == "listed" else "harmless"])


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var from := Time.get_ticks_msec()
	_members(JSON.parse_string(FileAccess.get_file_as_string(args[0])))
	if args.size() < 2 or args[1].begins_with("1/"):
		_only_listed_is_harmless(JSON.parse_string(FileAccess.get_file_as_string(args[0])))
	const EACH := 400
	# Under a plain node what a node is asked of its place, and given, is lines of its own (purr_lower_plain.gd): its members once more
	var on_plain: Array[Dictionary] = []
	for use in uses:
		if use.member.get_slice(".", 0) in ["Node", "Node2D", "Node3D"] or use.member.begins_with("Simulated"):
			on_plain.append(use.merged({"plain": true}))
	var batches := []
	for all: Array in [uses, on_plain]:
		for at in range(0, all.size(), EACH):
			batches.append(all.slice(at, at + EACH))
	if args.size() > 1:
		var part := int(args[1].get_slice("/", 0)) - 1
		var parts := int(args[1].get_slice("/", 1))
		batches = range(batches.size()).filter(func(i: int) -> bool: return i % parts == part).map(func(i: int) -> Array: return batches[i])
	uses.clear()
	var failed := unlisted
	for some: Array in batches:
		uses.append_array(some)
		var lower: PurrLower = null
		while lower == null:
			for use: Dictionary in some:
				if use.refused == "" and _asks(use.code).any(func(one: String) -> bool: return without.has(one)):
					use.refused = "-"
			lower = _lowered(some)
		var bodies := {}
		for found in RegEx.create_from_string("(?ms)^system Uses_case_(\\d+)\\b[^\\n]*\\n\\{\\n(.*?)^\\}").search_all(lower.text):
			bodies[int(found.get_string(1))] = found.get_string(2)
		for i in some.size():
			var use: Dictionary = some[i]
			if use.refused != "":
				continue
			var body: String = bodies.get(i, "")
			var own: String = use.code.replace(" and ", " && ").replace(" or ", " || ")
			var after := -1
			for call: int in use.order:
				var came := RegEx.create_from_string("\\bUses_(?:t\\d+|of)\\((?:\\w+, )?%d\\)" % call).search_all(body)
				var wrong := "loses a call" if came.is_empty() else "makes a call more than once" if came.size() > 1 else "makes its calls in another order" if came[0].get_start() < after \
						else "makes a call only sometimes" if _sometimes(body, came[0].get_start()) and not _sometimes(own, own.find("(%d)" % call)) else ""
				if wrong != "":
					failed += 1
					printerr("FAIL %s: `%s` %s:\n%s" % [use.member, _plain(use.code), wrong, body])
					break
				after = came[0].get_start()
	for use in uses:
		if use.refused == "PUR0001":
			failed += 1
			printerr("FAIL %s: `%s` is a lost line" % [use.member, _plain(use.code)])
	var refused := uses.filter(func(use: Dictionary) -> bool: return use.refused != "").size()
	print("%d uses of Godot's members: %d refused, %d wrong, the others with each call once and in order, in %d ms" % [uses.size(), refused, failed, Time.get_ticks_msec() - from])
	quit(1 if failed > 0 else 0)


# Whether what is at `at` is only done for some values of what is beside it, or more than once: after a `?`, `&&`, `||` or
# `??` of the expression it's in, or under an `if` or a loop (tests/same_answers/sometimes.mjs, in GDScript)
static func _sometimes(code: String, at: int) -> bool:
	var deep := 0
	var beside := false   # What is here is another argument, or another line
	for i in range(at - 1, -1, -1):
		var c := code[i]
		if c in ")]" or c == "}" and deep > 0:
			deep += 1
		elif c in "([{":
			var head := code.substr(0, i).strip_edges(false)
			var under: bool = ["if", "while", "for", "foreach"].any(func(word: String) -> bool: return head == word or head.ends_with(" " + word) or head.ends_with("\n" + word))
			if deep > 0:
				deep -= 1
				if deep == 0 and not beside and c == "(" and under:
					return true
				continue
			if c == "(" and (head.ends_with("while") or head.ends_with(" for")) or c == "{" and head.ends_with("else"):
				return true
			beside = false
		elif deep > 0:
			continue
		elif c in ",;}":
			beside = true
			if c == "}":
				deep += 1
		elif not beside and (code.substr(i, 3) in ["&& ", "|| ", "?? "] or code.substr(maxi(i - 1, 0), 3) == " ? " or code.substr(i, 5) == "else "):
			return true
	return false


static func _plain(code: String) -> String:
	return RegEx.create_from_string("\\b(t\\d+|of)\\(\\d+\\)").sub(RegEx.create_from_string("\\.w\\d+").sub(code, ".field", true), "call()", true)


# The functions and fields a use has: `t3`, `.w3`
static func _asks(code: String) -> Array:
	return RegEx.create_from_string("\\bt\\d+(?=\\()|\\.w\\d+").search_all(code).map(func(found: RegExMatch) -> String: return found.get_string())
