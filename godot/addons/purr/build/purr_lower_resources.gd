## The project's own Resource classes in simulated GDScript (docs/pages/scriptable-objects.md): `class_name RigBlade extends
## Resource` is a `data` type in the match, each file of it (.tres) a row, and a field that holds one is that row's number. Simulated
## code reads its exported variables and calls its functions, and changes neither: the files are the same on every machine.
##
## A class is declared where a simulated script names it, and written where simulated code uses it: one that only this machine's
## code has (`var _item: ItemData`) stays Godot's own, whatever it has in it.
##
## Classes that extend one another are one type, the one at the root's: a field typed by it holds a file of any of them. A row says
## by a number (`purrClass`) which class it is of, numbered from the root down so that a class and those under it are one range. The
## root's variables keep their names, and another class's has the class's before it (`Sword_edge`). A function that classes under
## one have too is called by a function that asks the number, `Weapon_hit__any`.
@tool
class_name PurrLowerResources
extends RefCounted

const CODE := "PGD0208"
const KINDS := ["tres", "res"]
## What a list hands on to a place that says which Resource a path is to give (`shop.append(load(path))`): which of a call's values
const _TAKES := {"append": 0, "push_back": 0, "push_front": 0, "insert": 1, "has": 0, "find": 0, "erase": 0, "count": 0, "fill": 0}

var lower: PurrLower
## A class's name: its script, parsed (PurrGDParser.resource_class), with, of its own variables and those of the classes it extends,
## `held`: {a variable's name: its type, as the lowering names it}, `said`: {...: its name in the row}, `of`: {...: whose it is}.
## `kin`: the classes of its type, from the root down, itself alone where there are no others. `number`, `last`: its own among them
## and the last one's under it
var types := {}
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
var _any := {}       # "<Class>.<function>__any" of each function that asks which class one is of
var _tests := {}     # "RowIs_<Class>", "RowAs_<Class>": the function, of those that code asks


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
				# ...with those it extends, and those under it: a field that names one may hold a file of any
				for one: String in _under(_root_of(name, all), all):
					if _declare(all[one], all):
						left.append(all[one].text)
	for name: String in types:
		_number(name)
	lower.shared_types = lower.shared_types.duplicate()   # (the build's own, which it keeps)
	for name: String in types:
		lower.shared_types[name] = {"fields": {}, "members": {}}
	var more := true
	while more:   # a value may name a constant of another's
		more = false
		for name: String in types:
			more = _infer(name) or more
	for name: String in types:   # (each after those it extends)
		for k: Dictionary in types[name].consts:
			lower._classes[name].statics.erase(k.name)
		_declare_fields(name)


# The class of the project's that one extends, "" for Resource itself
static func _parent_of(name: String, all: Dictionary) -> String:
	var h: Dictionary = all[name].header
	if h.extends_path == "":
		return h.extends if all.has(h.extends) else ""
	for other: String in all:
		if all[other].path == h.extends_path:
			return other
	return ""


static func _root_of(name: String, all: Dictionary) -> String:
	while _parent_of(name, all) != "":
		name = _parent_of(name, all)
	return name


# A class and those under it, each before the ones that extend it
static func _under(name: String, all: Dictionary) -> Array:
	var out := [name]
	var names := all.keys()
	names.sort()
	for other: String in names:
		if _parent_of(other, all) == name:
			out.append_array(_under(other, all))
	return out


func _number(name: String) -> void:
	var chain: Array = lower._classes[name].chain
	var c: Dictionary = types[name]
	c.kin = types.keys().filter(func(other: String) -> bool: return lower._classes[other].chain[0] == chain[0])
	c.number = c.kin.find(name) + 1
	c.last = c.number
	while c.last < c.kin.size() and is_under(c.kin[c.last], name):
		c.last += 1


func _infer(name: String) -> bool:
	return lower._infer_types({"name": name, "consts": types[name].consts, "fields": types[name].fields, "statics": []})


func _declare(s: Dictionary, all: Dictionary) -> bool:
	var name: String = s.header.name
	var parent := _parent_of(name, all)
	if refused.has(parent):
		refused[name] = "it extends `%s`, which the match can't have: %s" % [parent, refused[parent]]
		return false
	if parent == "" and s.header.extends != "Resource":
		refused[name] = "it extends %s, which has no `class_name`. Give that script one" % (s.header.extends_path if s.header.extends_path != "" else s.header.extends)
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
	for all_of: String in ["held", "said", "of"]:
		c[all_of] = {}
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
	lower._classes[name] = PurrLower._class_with({"name": name, "file": s.path, "line": c.line, "base": "SimulatedComponent", "fields": {}, "local_fields": {}, "parent": parent,
		"chain": (lower._classes[parent].chain if parent != "" else []) + [name], "purr": true, "resource": true, "consts": consts, "enums": lower._register_enums(c), "funcs": c.funcs})
	return true


func _declare_fields(name: String) -> void:
	var c: Dictionary = types[name]
	var parent: String = lower._classes[name].parent
	if parent != "":
		for all_of: String in ["held", "said", "of", "problems"]:
			c[all_of].merge(types[parent][all_of])
		lower.shared_types[name].fields.merge(types[parent].held)
	for f: Dictionary in c.fields:
		if c.problems.has(f.name):
			continue
		if not f.export:
			c.problems[f.name] = "isn't exported, so its files don't have it. Write `@export` before it"
			continue
		var type := lower._ctx_type(f.type, name)
		if _holds(type):
			c.held[f.name] = type
			c.said[f.name] = PurrLower.word(f.name) if parent == "" else "%s_%s" % [name, f.name]
			c.of[f.name] = name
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


## The type of the match's that has a class's rows: the one at the root of those it extends
func data_of(type: String) -> String:
	return lower._classes[type].chain[0]


## Whether one of the project's Resource classes is another, or extends it
func is_under(type: String, of: String) -> bool:
	return types.has(type) and types.has(of) and of in lower._classes[type].chain


## The nearest class that both are of, "" where one is none of these or they have none
func common(a: String, b: String) -> String:
	if not types.has(a) or not types.has(b):
		return ""
	while a != "" and not is_under(b, a):
		a = lower._classes[a].parent
	return a


# `purrClass` of `row` against the numbers of a class and those under it
func _asks(row: String, type: String) -> String:
	var c: Dictionary = types[type]
	return "%s.purrClass == %d" % [row, c.number] if c.number == c.last else "%s.purrClass >= %d && %s.purrClass <= %d" % [row, c.number, row, c.last]


## `held is Sword`, where `held` is a `type`
func is_of(row: String, type: String, asked: String) -> String:
	if is_under(type, asked):
		return ""
	if not is_under(asked, type):
		return "false"
	use(asked)
	_tests["RowIs_" + asked] = "bool RowIs_%s(%s row) { return %s; }" % [asked, data_of(asked), _asks("row", asked)]
	return "RowIs_%s(%s)" % [asked, row]


## `held as Sword`, and one given where a `Sword` goes: none where it's of another class
func as_of(row: String, type: String, asked: String) -> String:
	if is_under(type, asked):
		return row
	use(asked)
	_tests["RowAs_" + asked] = "%s RowAs_%s(%s row) { return %s ? row : default; }" % [data_of(asked), asked, data_of(asked), _asks("row", asked)]
	return "RowAs_%s(%s)" % [asked, row]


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
			return ["%s.%s" % [data_of(type), PurrLowerScene.name_of(path, "Row_", ".tres")], type]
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
		var f := _func(_whose(own, name), name)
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
		if not f.is_empty() and _any.has("%s.%s" % [own, ctx.fname]):   # `Sword.hit(level)`, which the function that asks the class runs
			return _runs(ctx, e, f, {"text": "self__", "type": own})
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
	var f := _func(_whose(type, name), name)
	if f.is_empty():
		var some := _below(type, name)
		if some.size() > 1:
			ctx.err(e, CODE, "`%s` has no function `%s`, and more than one class that extends it does (%s). Say which it is: `(%s as %s).%s(...)`." % [
				type, name, ", ".join(some.map(func(one: String) -> String: return "`%s`" % one)), ctx._gd_text(callee.obj), some[0], name])
			return ["", ""]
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


# A class's function, its own or the nearest it extends that has one
func _func(cls: String, name: String) -> Dictionary:
	while cls != "":
		for f: Dictionary in types[cls].funcs:
			if f.name == name:
				return f
		cls = lower._classes[cls].parent
	return {}


# The classes under one that have a function or a variable of a name which it hasn't, each the nearest to it
func _below(cls: String, name: String) -> Array:
	return types[cls].kin.filter(func(one: String) -> bool:
		if one == cls or not is_under(one, cls) or not _has(one, name):
			return false
		var parent: String = lower._classes[one].parent
		return parent == cls or not _has(parent, name))


# Whether a class or one that it extends has a function or a variable of a name
func _has(cls: String, name: String) -> bool:
	return types[cls].held.has(name) or not _func(cls, name).is_empty() or not _getter(cls, name).is_empty()


# The function that a variable with a getter is, `{}` for one with none
func _getter(cls: String, name: String) -> Dictionary:
	for one: String in lower._classes[cls].chain:
		for f: Dictionary in types[one].funcs:
			if f.get("property", "") == name:
				return f
	return {}


# The class that `held.edge` or `held.cut()` means, where `held` is a `cls`: itself, or where it hasn't one, the one class under it
# that has, as `if held is Sword:` leaves `held` a `Weapon` in Godot too
func _whose(cls: String, name: String) -> String:
	if _has(cls, name) or types[cls].problems.has(name):
		return cls
	var some := _below(cls, name)
	return some[0] if some.size() == 1 else cls


## `super()` and `super.hit()` in a function of one's
func super_of(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	var parent: String = lower._classes[ctx.info.name].parent
	var f := _func(parent, name)
	if f.is_empty() or f.get("abstract", false):
		ctx.err(e, "PGD0081", "No class that `%s` extends has a `%s` that runs. Remove `super`." % [ctx.info.name, name])
		return ["", ""]
	return _runs(ctx, e, f, {} if f.static else {"text": "self__", "type": ctx.info.name})


# A call of a function by what it's called on: `f` where no class under `cls` has its own, else one that asks which class it's of
func _called(ctx: RefCounted, e: Dictionary, cls: String, f: Dictionary, on: Dictionary) -> Array:
	if not is_under(cls, f.cls):
		cls = f.cls
	if f.static or types[cls].kin.size() == 1 or not types[cls].kin.any(func(one: String) -> bool: return one != f.cls and is_under(one, cls) and one != cls and _func(one, f.name).cls == one):
		return _runs(ctx, e, f, on)
	for of: String in lower._classes[f.cls].chain:   # (the first that has one)
		if not _func(of, f.name).is_empty():
			return _runs(ctx, e, _asking(of, _func(of, f.name)), on)
	return ["", ""]


# The function that runs a class's own, each asked before the class it extends
func _asking(cls: String, f: Dictionary) -> Dictionary:
	var name: String = f.name + "__any"
	if _any.has("%s.%s" % [cls, name]):
		return _any["%s.%s" % [cls, name]]
	var gives: bool = not f.ret in ["", "void"]
	var given := ", ".join(f.shown.map(func(p: Dictionary) -> String: return p.name))
	var text := "func %s():\n" % name
	var kin: Array = types[cls].kin.duplicate()
	kin.reverse()
	for one: String in kin:
		if one == cls or not is_under(one, cls) or _func(one, f.name).cls != one:
			continue
		var run := "%s.%s(%s)" % [one, f.name, given]
		text += "\tif self is %s:\n\t\t%s\n" % [one, "return " + run if gives else run + "\n\t\treturn"]
	if not f.get("abstract", false):
		text += "\t%s%s.%s(%s)\n" % ["return " if gives else "", cls, f.name, given]
	elif gives:   # (none is of an abstract class, but `null`)
		text += "\treturn none__\n"
	var parsed := PurrGDParser.new().resource_class(text, types[cls].file, {})
	var body: Array = parsed.funcs[0].body
	_at_line(body, f.line)
	var out := f.merged({"name": name, "body": body}, true)
	out.erase("abstract")
	_any["%s.%s" % [cls, name]] = out
	lower._classes[cls].funcs.append(out)   # (where what a call changes is looked for)
	return out


static func _at_line(code: Variant, line: int) -> void:
	if code is Array:
		for one in code:
			_at_line(one, line)
	elif code is Dictionary:
		if code.has("line"):
			code.line = line
		_at_line(code.values(), line)


func _runs(ctx: RefCounted, e: Dictionary, f: Dictionary, on: Dictionary) -> Array:
	var cls: String = f.cls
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
	if target:
		return _read_only(ctx, e, o[1], ctx._gd_text(e))
	o = [o[0], _whose(o[1], name)]
	var c: Dictionary = types[o[1]]
	if c.held.has(name):
		use(o[1])
		return ["%s.%s" % [o[0], c.said[name]], c.held[name]]
	var some := _below(o[1], name)
	if some.size() > 1:
		ctx.err(e, CODE, "`%s` has no `%s`, and more than one class that extends it does (%s). Say which it is: `(%s as %s).%s`." % [
			o[1], name, ", ".join(some.map(func(one: String) -> String: return "`%s`" % one)), ctx._gd_text(e.obj) if e.has("obj") else "self", some[0], name])
		return ["", ""]
	var getter := _getter(o[1], name)
	if not getter.is_empty():
		return _called(ctx, e.merged({"args": []}), o[1], getter, {"text": o[0], "type": o[1]})
	if lower.declaring(o[1], "consts", name) != "":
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
	if e.id == "none__" and _any.has("%s.%s" % [cls, ctx.fname]):   # (what a call on none gives)
		return ["default", ctx.ret_type]
	if c.held.has(e.id) or c.problems.has(e.id) or not _getter(cls, e.id).is_empty():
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
	for type: String in _used.keys():
		for one: String in types[type].kin:
			_used[one] = true
	var left := _used.keys()
	while not left.is_empty():   # ...with those that one holds
		for type: String in types[left.pop_back()].held.values():
			var one: String = PurrLower.parse_generic(type)[1] if type.begins_with("Array[") else type
			if types.has(one) and not _used.has(one):
				for kin: String in types[one].kin:
					_used[kin] = true
					left.append(kin)
	var said := []
	for name: String in types:
		if not _used.has(name) or data_of(name) != name:
			continue
		var c: Dictionary = types[name]
		lower._emit("\ndata %s\n{" % name, c.file, c.line)
		if c.kin.size() > 1:
			lower._emit("    int purrClass;", c.file, c.line)
		var shape := {}   # a row's field: its number in `_shapes`
		for one: String in c.kin:
			var its: Dictionary = types[one]
			for f: Dictionary in its.fields:
				if its.held.has(f.name):
					lower._emit("    %s %s;" % [lower.purr_of_ctx(its.held[f.name]), its.said[f.name]], its.file, f.line)
					shape[its.said[f.name]] = _shapes.size()
					_shapes.append(its.held[f.name])
			var data := {"name": one, "file": its.file, "fields": its.held.keys().map(func(field: String) -> Dictionary:
				return {"name": field, "said": its.said[field], "of": its.of[field], "shape": shape[its.said[field]]})}
			said.append(data.merged({"row": name, "number": its.number, "last": its.last}) if c.kin.size() > 1 else data)
		lower._emit("}", c.file, c.line)
	for asks: String in _tests:
		lower._emit("\n" + _tests[asks], "", 0)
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
