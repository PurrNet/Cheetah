## The project's own Resource classes in simulated GDScript (docs/pages/scriptable-objects.md): `class_name RigBlade extends
## Resource` is a `data` type in the match, each file of it (.tres) a row, and a field that holds one is that row's number. Simulated
## code reads its exported variables and calls its functions, and changes neither: the files are the same on every machine.
##
## A class is declared where a simulated script names it, and written where simulated code uses it: one that only this machine's
## code has (`var _item: ItemData`) stays Godot's own, whatever it has in it.
@tool
class_name PurrLowerResources
extends RefCounted

const CODE := "PGD0208"
const KINDS := ["tres", "res"]
## What a list hands on to a place that says which Resource a path is to give (`shop.append(load(path))`): which of a call's values
const _TAKES := {"append": 0, "push_back": 0, "push_front": 0, "insert": 1, "has": 0, "find": 0, "erase": 0, "count": 0, "fill": 0}

var lower: PurrLower
var types := {}      # a class's name: its script, parsed (PurrGDParser.resource_class), with `held`: {a variable's name: its type, as the lowering names it}
var refused := {}    # ...of one the match can't have: why
var rows: PurrBuildResources   # the project's files, as the build found them
var found := {}      # the classes that code loads by paths worked out as the game runs
var loads := []      # the files it loads by their paths, as PurrBuildResources.missing has them
var _used := {}      # the classes that simulated code uses
var _wanted := {}    # "<Class>.<function>": the function, of those it calls
var _consts := {}    # "<Class>.<NAME>": the constant, of those it reads
var _names := {}     # the names of the classes' functions
var _shapes := []    # the types of the variables, by the number PurrBuildResources has for each
var _paths := {}     # a file's path: the class it is of


func _init(l: PurrLower) -> void:
	lower = l


# ---------------------------------------------------------------------------
# The classes

## Declares those that simulated scripts name, themselves or by a file (`load("res://sword.tres")`), and those that these hold
func declare(scripts: Array) -> void:
	var all := {}   # name: its script
	for s: Dictionary in lower.resource_scripts:
		all[s.header.name] = s
	if all.is_empty():
		return
	var words := RegEx.create_from_string("\\w+")
	var files := RegEx.create_from_string("[\"'](res://[^\"'\\n]+\\.(?:tres|res))[\"']")
	var left: Array = scripts.map(func(s: Dictionary) -> String: return s.text)
	while not left.is_empty():
		var text: String = left.pop_back()
		var named := {}
		for word in words.search_all(text):
			named[word.get_string()] = true
		for file in files.search_all(text):
			named[_class_of(file.get_string(1))] = true
		for name: String in named:
			if all.has(name) and not types.has(name) and not refused.has(name):
				if _declare(all[name], all):
					left.append(all[name].text)
	lower.shared_types = lower.shared_types.duplicate()   # (the build's own, which it keeps)
	for name: String in types:
		lower.shared_types[name] = {"fields": {}, "members": {}}
	var more := true
	while more:   # a value may name a constant of another's
		more = false
		for name: String in types:
			more = _infer(name) or more
	for name: String in types:
		for k: Dictionary in types[name].consts:
			lower._classes[name].statics.erase(k.name)
		_declare_fields(name)


func _infer(name: String) -> bool:
	return lower._infer_types({"name": name, "consts": types[name].consts, "fields": types[name].fields, "statics": []})


func _declare(s: Dictionary, all: Dictionary) -> bool:
	var name: String = s.header.name
	if s.header.extends != "Resource":
		refused[name] = "it extends `%s`, and the match has the Resources whose class extends `Resource` itself. Put what both have in one class, with an enum that says which kind each is" % s.header.extends
		return false
	if not name.is_valid_ascii_identifier() or PurrLower._reserved_class(name):
		refused[name] = "its name is one the match can't have. Rename the class, for example to `Game%s`" % name
		return false
	var c := PurrGDParser.new().resource_class(s.text, s.path, lower._tokens)
	if not c.errors.is_empty():
		refused[name] = "its script can't be read (%s, line %d)" % [s.path.get_file(), c.errors[0].line]
		return false
	types[name] = c
	c.name = name
	c.held = {}
	PurrLower._escape_locals(c, s.text)
	var consts := {}
	for k: Dictionary in c.consts:
		consts[k.name] = k
	for f: Dictionary in c.funcs:
		f["cls"] = name
		_names[f.name] = true
		if not f.static:   # `damage_at(level)` is a function that is handed the Resource
			f["shown"] = f.params
			f.params = [{"name": "self__", "type": name, "line": f.line, "col": 1}] + f.params
	# (as a .purr file's component is one: with nothing of a node's)
	lower._classes[name] = PurrLower._class_with({"name": name, "file": s.path, "line": c.line, "base": "SimulatedComponent", "fields": {}, "local_fields": {},
		"chain": [name], "purr": true, "resource": true, "consts": consts, "enums": lower._register_enums(c), "funcs": c.funcs})
	return true


func _declare_fields(name: String) -> void:
	var c: Dictionary = types[name]
	for f: Dictionary in c.fields:
		if c.problems.has(f.name):
			continue
		if not f.export:
			c.problems[f.name] = "isn't exported, so its files don't have it. Write `@export` before it"
			continue
		var type := lower._ctx_type(f.type, name)
		if _holds(type):
			c.held[f.name] = type
			lower.shared_types[name].fields[f.name] = type
		elif f.type.begins_with("Dictionary"):
			c.problems[f.name] = "is a Dictionary, which the match can't read of a Resource. Use an Array, or one for the keys and one for the values"
		elif f.type in ["Array", ""]:
			c.problems[f.name] = "has no type that says what is in it. Write one, such as `Array[int]`"
		elif why(f.type) != "":
			c.problems[f.name] = "is a `%s`, which the match can't have: %s" % [f.type, why(f.type)]
		else:
			c.problems[f.name] = "is a `%s`, which is for this machine's code: read it in a view or `_process`" % f.type


# Whether a row can have a value of the type
func _holds(type: String) -> bool:
	if type.begins_with("Array["):
		var one: String = PurrLower.parse_generic(type)[1]
		return not one.begins_with("Array[") and _holds(one)
	return PurrLower.TYPES.has(type) or type == "PackedScene" or type.begins_with("Enum:") or types.has(type)


## Whether a type is one of the project's Resources
func is_one(type: String) -> bool:
	return types.has(type)


## Simulated code has something of this type
func use(type: String) -> void:
	if types.has(type):
		_used[type] = true


## Why the match can't have a type that names a Resource of the project's, "" where nothing says so
func why(gd_type: String) -> String:
	for name: String in refused:
		if RegEx.create_from_string("\\b%s\\b" % name).search(gd_type) != null:
			return refused[name]
	return ""


# The class a file is of, "" for none there
func _class_of(path: String) -> String:
	if not _paths.has(path):
		_paths[path] = lower.resource_reader.call(path) if lower.resource_reader.is_valid() else ""
	return _paths[path]


# ---------------------------------------------------------------------------
# What simulated code does with one

## `load(...)` and `preload(...)`: a file's row, or the row of a path worked out as the game runs. [] for a scene's
func load_of(ctx: RefCounted, e: Dictionary) -> Array:
	if e.args.size() != 1:
		return []
	if e.args[0].k == "str":
		var path: String = e.args[0].text
		if not path.get_extension() in KINDS:
			return []
		var type := _class_of(path)
		if type == "" and path.begins_with("res://"):
			ctx.err(e, CODE, "There's no %s to load. Save the Resource there, or name one the project has (keep the file's upper and lower case)." % path)
		elif not types.has(type):
			ctx.err(e, CODE, "%s is a `%s`, which %s" % [path, type, "the match can't have: %s." % refused[type] if refused.has(type)
				else "is for this machine's code. Simulated code reads Resources of the project's own classes: `class_name Weapon` and `extends Resource`."])
		else:
			use(type)
			loads.append({"path": path, "of": type, "made": "%s(\"%s\")" % [e.callee.id, path], "file": lower._file, "line": e.line})
			return ["%s.%s" % [type, PurrLowerScene.name_of(path, "Row_", ".tres")], type]
		return ["", ""]
	if e.has("resource"):
		var path: Array = ctx.expr(e.args[0])
		if path[0] == "":
			return ["", ""]
		if path[1] != "String":
			ctx.err(e, CODE, "`%s` takes the path of a file, such as `\"res://weapons/%%s.tres\" %% id`. This gives %s." % [e.callee.id, ctx._type_said(path[1])])
			return ["", ""]
		use(e.resource)
		found[e.resource] = true
		return ["GodotResources.%s(%s)" % [e.resource, path[0]], e.resource]
	if _ends(e.args[0]).get_extension() in KINDS:
		ctx.err(e, CODE, "Say which Resource this loads, by the type of what it's kept in: `var weapon: Weapon = load(path)`, or `load(path) as Weapon`.")
		return ["", ""]
	return []


# What a text worked out as the game runs is known to end with
static func _ends(e: Dictionary) -> String:
	match e.k:
		"str": return e.text
		"paren": return _ends(e.e)
		"binary": return _ends(e.l) if e.op == "%" else _ends(e.r) if e.op == "+" else ""
	return ""


## `e` where a value of `type` goes: a `load(path)` in it gives one of those
func wanted(e: Variant, type: String) -> Variant:
	if types.is_empty() or not e is Dictionary:
		return e
	var one := type
	if type.begins_with("Array[") and e.k == "array":
		one = PurrLower.parse_generic(type)[1]
		return e.merged({"items": e.items.map(func(i: Dictionary) -> Dictionary: return wanted(i, one))}, true) if types.has(one) else e
	if not types.has(type):
		return e
	match e.k:
		"paren":
			return e.merged({"e": wanted(e.e, type)}, true)
		"ternary":
			return e.merged({"a": wanted(e.a, type), "b": wanted(e.b, type)}, true)
		"call":
			if e.callee.k == "name" and e.callee.id == "load" and e.args.size() == 1 and e.args[0].k != "str":
				return e.merged({"resource": type}, true)
	return e


static func _loads(e: Dictionary) -> bool:
	return e.k == "paren" and _loads(e.e) or e.k == "call" and e.callee.k == "name" and e.callee.id == "load"


## The two sides of a comparison, where one says what the other loads
func beside(ctx: RefCounted, e: Dictionary) -> Dictionary:
	if types.is_empty() or _loads(e.l) == _loads(e.r):
		return e
	var by := "l" if _loads(e.r) else "r"
	var type: String = ctx._quietly(e[by])[1]
	var at := "r" if by == "l" else "l"
	return e.merged({at: wanted(e[at], type)}, true) if types.has(type) else e


## A call's values, where a list or a dictionary's method says what one of them loads
func taken(ctx: RefCounted, e: Dictionary) -> Dictionary:
	if types.is_empty() or e.callee.k != "attr" or not _TAKES.has(e.callee.name) or not e.args.any(_loads):
		return e
	var of := PurrLower.parse_generic(ctx._quietly(e.callee.obj)[1])
	var i: int = _TAKES[e.callee.name]
	if of.size() != 2 or i >= e.args.size():
		return e
	var args: Array = e.args.duplicate()
	args[i] = wanted(args[i], of[1])
	return e.merged({"args": args}, true)


## A call of a function of a Resource's class: on one (`weapon.damage_at(1)`), by the class (`Weapon.strongest(shop)`), or in
## another of its functions. [] for any other call
func call_of(ctx: RefCounted, e: Dictionary) -> Array:
	if types.is_empty():
		return []
	var callee: Dictionary = e.callee
	var name: String = callee.id if callee.k == "name" else callee.name
	var own: String = ctx.info.name if ctx.info.has("resource") else ""
	var on_self: bool = callee.k == "name" or callee.obj.k == "name" and callee.obj.id == "self"
	if on_self:
		if own == "":
			return []
		var f := _func(own, name)
		if f.is_empty():
			if callee.k == "attr" or ClassDB.class_has_method("Resource", name):
				return _no_function(ctx, e, own, name)
			return []
		return _called(ctx, e, own, f, {} if f.static else {"text": "self__", "type": own})
	if callee.obj.k == "name" and not ctx.locals.has(callee.obj.id) and types.has(callee.obj.id):
		var cls: String = callee.obj.id
		if name == "new":
			ctx.err(e, CODE, "Simulated code can't make a `%s`: the match has those that are saved. Save it as a .tres file and load it by its path, `load(\"res://%s.tres\")`, or keep what changes in fields of your own." % [cls, cls.to_snake_case()])
			return ["", ""]
		var f := _func(cls, name)
		if f.is_empty() or not f.static:
			return _no_function(ctx, e, cls, name)
		return _called(ctx, e, cls, f, {})
	var changes: bool = name in PurrLower.MUTATING_METHODS
	if changes:
		var of := _within(ctx, callee.obj)
		if of != "":
			return _read_only(ctx, e, of, ctx._gd_text(callee.obj))
	if not _names.has(name):
		return []
	var type: String = ctx._quietly(callee.obj)[1]
	if not types.has(type):
		return []
	var f := _func(type, name)
	if f.is_empty():
		return _no_function(ctx, e, type, name)
	if f.static:
		return _called(ctx, e, type, f, {})
	var on: Array = ctx.expr(callee.obj)
	return _called(ctx, e, type, f, {"text": on[0], "type": type}) if on[0] != "" else ["", ""]


## A call on one that none of its functions is, once what it's called on is worked out
func no_call(ctx: RefCounted, e: Dictionary, type: String, name: String) -> Array:
	return _no_function(ctx, e, type, name) if types.has(type) else []


func _no_function(ctx: RefCounted, e: Dictionary, cls: String, name: String) -> Array:
	ctx.err(e, CODE, "`%s` has no function `%s` that simulated code can call. It calls the ones the class's own script has%s." % [cls, name,
		", and a Resource never changes in the match" if name in ["duplicate", "duplicate_deep", "emit_changed", "set", "take_over_path"] else ""])
	return ["", ""]


func _func(cls: String, name: String) -> Dictionary:
	for f: Dictionary in types[cls].funcs:
		if f.name == name:
			return f
	return {}


func _called(ctx: RefCounted, e: Dictionary, cls: String, f: Dictionary, on: Dictionary) -> Array:
	if f.has("problem"):
		ctx.err(e, CODE, "Simulated code can't call `%s.%s`: %s (%s, line %d)." % [cls, f.name, str(f.problem.message).trim_suffix("."), types[cls].file.get_file(), f.problem.line])
		return ["", ""]
	if not ctx._takes(e, f.merged({"params": f.get("shown", f.params)}, true)):
		return ["", ""]
	_wanted["%s.%s" % [cls, f.name]] = f
	use(cls)
	if f.static:
		return ctx._helper_call(e, f, cls)
	return ctx._helper_call(e.merged({"on": true, "args": [ctx._raw(e, on.text, on.type)] + e.args}, true), f, cls)


## A variable of one: `weapon.damage`, where `o` is what `weapon` is. [] where that's no Resource
func attr(ctx: RefCounted, e: Dictionary, o: Array, name: String, target: bool) -> Array:
	if not types.has(o[1]):
		return []
	var c: Dictionary = types[o[1]]
	if target:
		return _read_only(ctx, e, o[1], ctx._gd_text(e))
	if c.held.has(name):
		use(o[1])
		return ["%s.%s" % [o[0], name], c.held[name]]
	for f: Dictionary in c.funcs:
		if f.get("property", "") == name:
			return _called(ctx, e.merged({"args": []}), o[1], f, {"text": o[0], "type": o[1]})
	if lower._classes[o[1]].consts.has(name):
		return ctx._const(o[1], name)
	ctx.err(e, CODE, "`%s` of `%s` %s." % [name, o[1], str(c.problems[name]).trim_suffix(".")] if c.problems.has(name)
		else "`%s` has no exported variable `%s`, so simulated code can't read it." % [o[1], name], name)
	return ["", ""]


## A name in a function of a Resource's: `damage`, `self`. [] for what is none of the Resource's
func own(ctx: RefCounted, e: Dictionary, target: bool) -> Array:
	if not ctx.info.has("resource"):
		return []
	var cls: String = ctx.info.name
	if e.id == "self":
		return ["self__", cls]
	var c: Dictionary = types[cls]
	if c.held.has(e.id) or c.problems.has(e.id) or c.funcs.any(func(f: Dictionary) -> bool: return f.get("property", "") == e.id):
		return attr(ctx, e, ["self__", cls], e.id, target)
	return []


## Whether a line would change something of a Resource's, which is said
func sets(ctx: RefCounted, target: Dictionary) -> bool:
	if types.is_empty() or not target.k in ["attr", "index"]:
		return false
	var of := _within(ctx, target.obj)
	if of == "":
		return false
	_read_only(ctx, target, of, ctx._gd_text(target))
	return true


# The Resource that a place is in, by its class: `weapon.upgrades`, `weapon`. "" for none
func _within(ctx: RefCounted, e: Dictionary) -> String:
	while true:
		var type: String = ctx._quietly(e)[1]
		if types.has(type):
			return type
		if not e.k in ["attr", "index", "paren"]:
			return ""
		if e.k == "attr" and type == "":
			return ""
		e = e.e if e.k == "paren" else e.obj
	return ""


func _read_only(ctx: RefCounted, e: Dictionary, cls: String, said: String) -> Array:
	ctx.err(e, CODE, "`%s` is a `%s`'s, which is the same file for every player, so the match only reads it. Keep what changes in a field of your own: `var bonus := 0`." % [said, cls])
	return ["", ""]


## A constant of one's class that simulated code reads
func reads_const(cls: String, k: Dictionary) -> void:
	if types.has(cls) and not lower.is_loaded_const(k):
		_consts["%s.%s" % [cls, k.name]] = k


# ---------------------------------------------------------------------------
# What is written

## The functions simulated code calls, and what those call, with the constants they read
func emit_functions() -> void:
	var done := {}
	while done.size() < _wanted.size() + _consts.size():
		for key: String in _wanted.keys() + _consts.keys():
			if done.has(key):
				continue
			done[key] = true
			var info: Dictionary = lower._classes[key.get_slice(".", 0)]
			lower._file = info.file
			lower._cur_class = info.name
			if _consts.has(key):
				lower._consts({"name": info.name, "file": info.file, "consts": [_consts[key]]})
			else:
				lower._helper(info, _wanted[key])
	lower._cur_class = ""
	lower._file = ""


## The types, and the project's files, which may hold scenes that the match has then
func emit() -> void:
	if _used.is_empty():
		return
	var left := _used.keys()
	while not left.is_empty():   # ...with those that one holds
		for type: String in types[left.pop_back()].held.values():
			var one: String = PurrLower.parse_generic(type)[1] if type.begins_with("Array[") else type
			if types.has(one) and not _used.has(one):
				_used[one] = true
				left.append(one)
	var said := []
	for name: String in types:
		if not _used.has(name):
			continue
		var c: Dictionary = types[name]
		var fields := []
		lower._emit("\ndata %s\n{" % name, c.file, c.line)
		for f: Dictionary in c.fields:
			if c.held.has(f.name):
				lower._emit("    %s %s;" % [lower.purr_of_ctx(c.held[f.name]), PurrLower.word(f.name)], c.file, f.line)
				fields.append({"name": f.name, "said": PurrLower.word(f.name), "shape": _shapes.size()})
				_shapes.append(c.held[f.name])
		lower._emit("}", c.file, c.line)
		said.append({"name": name, "file": c.file, "fields": fields})
	if lower.resource_finder.is_valid():
		rows = lower.resource_finder.call(said, _literal)
		rows.find()


# A variable's value in a file, "" for what the type starts with
func _literal(value: Variant, shape: int) -> String:
	return _said(value, _shapes[shape])


func _said(value: Variant, type: String) -> String:
	if type.begins_with("Array["):
		var one: String = PurrLower.parse_generic(type)[1]
		var items := PackedStringArray()
		for v in value:
			items.append(_said(v, one))
		return "[%s]" % ", ".join(items)
	if type == "PackedScene":
		return str(lower.scene_of(value.resource_path)) if value is PackedScene and value.resource_path != "" else "-1"
	if type.begins_with("Enum:"):
		return "%s(%d)" % [lower.purr_of_ctx(type), value]
	if types.has(type):
		return rows_of(value)
	return PurrLower._value(str(value) if value is StringName else value)


## The row that a scene's node, or another file, has in a field: "default" for none
func rows_of(value: Variant) -> String:
	return rows.row(value as Resource) if rows != null else "default"


## Lets go of what holds the lowering, and of the project's files
func let_go() -> void:
	lower = null
	if rows != null:
		rows.let_go()
