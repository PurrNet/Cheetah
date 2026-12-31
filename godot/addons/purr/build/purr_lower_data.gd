## A game's own data classes, `class Slot:` in a simulated script: a struct in Purr, `Backpack_Slot`, which the match holds
## as a value. In Godot two names for one are one object, so this reads every function of the game before it is lowered
## and writes it again with nothing left that would show the difference: a local that names an element is that place
## (`var slot := slots[i]` is `slots[i]`), a function of the class is one of the script's that is handed the object
## (`slot.take(1)` is `Slot__take(slot, 1)`), and what would tell a copy from the object is refused with what to write.
##
## A class nothing changes once it's made (`Price`) is a plain value, which any number of places may hold.
@tool
class_name PurrLowerData
extends RefCounted

## The methods that move an array's or a dictionary's elements, or take them out
const MOVES := ["remove_at", "insert", "push_front", "pop_back", "pop_front", "pop_at", "erase", "clear", "sort", "sort_custom",
	"reverse", "shuffle", "assign"]
## ...and those that look for an element by what it is, which for an object is which one it is
const SEARCHES := ["has", "find", "rfind", "count", "erase", "bsearch", "find_key"]
const POPS := ["pop_back", "pop_front", "pop_at"]
const ROUNDS := 60

var lower: PurrLower
var types := {}         # "Backpack_Slot": {name, owner, said (as a script names it), fields: {name: field}, funcs: {name: function}, line, col, file}
var returns := {}       # a worker (`Terrain_build`) that returns one or some: the type (PurrLower._worker)
var _scripts := {}      # class: its script, parsed
var _function_names := {}   # each of their functions, by name
var _facts := {}        # what the rounds found: "changed:<type>", "null:<slot>", "own:<function>#<parameter>"
var _effects := {}      # "<Class>.<function>": {reads, writes, moves, takes: {place: true}}, a place being "Backpack.slots/[]/.reward". `renamed`: those of the writes that an object's function does by a local name
var _copies := {}       # "<function>#<parameter>": {place: true}, those it is handed copies of (`total(slots.filter(...))`)
var _also_at := {}      # "<function>#<parameter>": {place: true}, where the function finds the array it's handed besides (`more(cards)`: "#0/.cards")
var _again := {}        # "<Class>.<function>": the names it sets again
var _more := false     # this round found something new
var _saying := false    # the last round, which says what is wrong and keeps what it wrote
var _mute := 0          # a loop's first time round
var _failed := false    # something was wrong, said or not
var _said := {}

var _cls := ""          # the script whose function is being read
var _data := ""         # ...its data class, for a function of one
var _key := ""          # ...the function, as _effects has it
var _ret := ""          # ...what it returns
var _init_fn := false   # ...one `new` runs
var _scopes: Array = []
var _gone := {}         # the locals that can't be used from here on, by id: {line, why}. By -id, an object's array that a
						# local names (`var tags := slot.tags`) and that isn't there from here on
var _trail := []         # what the function did so far, in its order: [place, whether another is there now, or it is changed]
var _done := false      # nothing after this in the block runs
var _loops: Array = []
var _out: Array = []    # the statements being written
var _rest: Array = []   # those after the one being read, in its block
var _whole := {}        # what that one does, where it is a call alone: `slots.remove_at(0)`
var _at_line := 0       # ...and which it is, counted
var _erasing := false   # ...it only takes some out
var _taking := 0        # ...or the element this local names
var _after: Array = []  # what is written after the statement being read
var _into := {}         # what is being put somewhere goes there: {op, list, to}, the list's place and its own
var _twice: PurrLowerTwice   # what is in two places
var _skip := {}         # a line that is done already: `by[id] = slot`, where `slot` was put there as it was made
var _ids := 0


# ---------------------------------------------------------------------------
# The whole game

## Reads the scripts' data classes and writes their functions, and those that use one, as plain code of structs. False
## where one can't be the match's, which has been said
func prepare(l: PurrLower, scripts: Array, others: Array) -> bool:
	lower = l
	for c in scripts + others:
		_scripts[c.name] = c
		for f in c.funcs:
			_function_names[f.name] = true
	for c in scripts + others:
		for d in c.classes:
			var type := "%s_%s" % [c.name, d.name]
			types[type] = {"name": d.name, "owner": c.name, "said": "%s.%s" % [c.name, d.name], "fields": {}, "funcs": {},
				"line": d.line, "col": d.col, "file": c.file}
	if types.is_empty():
		return true
	var had := lower.errors.size()
	_saying = true
	for c in others:
		lower._file = c.file
		for d in c.classes:
			_err(d, "PGD0123", "A data class goes in a script with simulated state, and `%s` has none of its own. Move `class %s` to the script that keeps them, and name it from here as `ThatScript.%s`." % [c.name, d.name, d.name])
	for c in scripts:
		lower._file = c.file
		for d in c.classes:
			_declare(c, d)
	for c in scripts:   # once every class's `_init` is known
		lower._file = c.file
		for d in c.classes:
			_declare_fields(c, d)
	for c in scripts:   # ...and every class's fields, as one may start with another's object, wherever that is written
		lower._file = c.file
		for d in c.classes:
			_cls = c.name
			for f in d.fields:
				_mark(f, "data:%s_%s.%s" % [c.name, d.name, f.name])
	_check_holding()
	for c in scripts + others:
		lower._file = c.file
		_name_types(c)
	_saying = false
	if lower.errors.size() > had:
		return false
	lower.shared_types = lower.shared_types.duplicate()   # (the build's own, which it keeps)
	for type in types:
		lower.shared_types[type] = {"fields": {}, "members": {}}
		lower.shared_types[type + "?"] = {"fields": {}, "members": {}}
	for i in ROUNDS:
		_more = false
		_round()
		if not _more:
			break
	_saying = true
	_round()
	for c in _scripts.values():
		for f in c.fields + c.get("statics", []):
			_settle(f, "field:%s.%s" % [c.name, f.name])
		for f in c.funcs:
			if f.read:
				for i in f.params.size():
					_settle(f.params[i], "%s.%s#%d" % [c.name, f.name, i])
				if f.has("of") and _facts.has("null:%s.%s" % [c.name, f.name]):
					f.ret = f.of + "?"
	return lower.errors.size() == had


## Each struct's fields, once the scripts' enums and classes are declared. False where one can't be the match's
func settle() -> bool:
	var had := lower.errors.size()
	for type in types:
		var d: Dictionary = types[type]
		lower._file = d.file
		lower._cur_class = d.owner
		for name in d.fields:
			var f: Dictionary = d.fields[name]
			var key := "data:%s.%s" % [type, name]
			if lower._player_types.has(key):
				f.type = PurrLower._apply_player_type(f.type, lower._player_types[key])
			elif f.type == "" and f.value != null:
				var quiet := lower.errors.size()
				var ctx = lower._ctx_of({}, "const")
				ctx.const_class = d.owner
				var t: String = ctx.expr(f.value)[1]
				lower.errors.resize(quiet)
				f.type = t.trim_prefix("Enum:")
			_settle(f, key)
			lower.shared_types[type].fields[name] = lower.field_ctx_type(f, d.owner)
	lower._cur_class = ""
	return lower.errors.size() == had


## The structs, written as the game's enums are
func emit() -> void:
	for type in types:
		var d: Dictionary = types[type]
		lower._file = d.file
		lower._cur_class = d.owner
		lower._emit("\nstruct %s\n{" % type, d.file, d.line)
		for f in d.fields.values():
			var line := lower._field_decl_line({"name": d.owner, "slot": "data:" + type}, f, false)
			if line != "":
				lower._emit(line, d.file, f.line)
		lower._emit("}", d.file, d.line)
	lower._cur_class = ""


## For godot.json: each class's script and its name there, and what holds one, by script and by class ({field: type}),
## which the runner makes the objects of the script's own frame code from (purr_runner.gd, _data_made)
func shown(nobody: PurrLowerNobody) -> Dictionary:
	if types.is_empty() and structs.classes.is_empty() and nobody.held.is_empty() and nobody.signals.is_empty() and nobody.returns.is_empty():
		return {}
	var classes: Dictionary = structs.classes.duplicate()
	var held: Dictionary = structs.held.duplicate()
	for type in types:
		classes[type] = {"path": types[type].file, "name": types[type].name}
		held[type] = _holding(types[type].fields.values())
	for c in _scripts.values():
		var of := _holding(c.fields + c.get("statics", []))
		if not of.is_empty():
			held[c.file] = held.get(c.file, {}).merged(of, true)
	for of: String in nobody.held:
		held[of] = held.get(of, {}).merged(nobody.held[of], true)
	return {"classes": classes, "held": held, "returns": returns.merged(nobody.returns, true), "signals": nobody.signals, "takes": nobody.takes}


## ...and the .purr structs and the components that something of the scripts' holds (object_of)
var structs := {"classes": {}, "held": {}}


## Whether a value of `type` is one the runner has an object for, beside the scripts' data classes: a .purr struct, a class
## in its namespace's file (Combat.purr.gd, `Rules.Stats`), a Resource of the project's, which its row stands for, or a
## SimulatedComponent, which its node's entity does
func object_of(type: String) -> bool:
	if structs.classes.has(type):
		return true
	if lower.resources.is_one(type):
		structs.classes[type] = {"path": lower.resources.types[type].file, "name": "", "resource": lower.resources.data_of(type)}
		return true
	if type.begins_with("Entity:"):
		var c: Dictionary = lower._classes.get(type.trim_prefix("Entity:"), {})
		if c.get("base", "") != "SimulatedComponent":
			return false
		structs.classes[type] = {"path": PurrSchema.NODES.path_join(c.name + ".gd") if c.has("purr") else c.file, "name": ""}
		return true
	if not type.contains(".") or not lower.shared_types.has(type) or not lower.shared_types[type].members.is_empty():
		return false
	structs.classes[type] = {"path": "res://%s.purr.gd" % type.get_slice(".", 0), "name": type.substr(type.find(".") + 1)}
	var held := {}
	for name: String in lower.shared_types[type].fields:
		var of: String = lower.nobody._typed(lower.shared_types[type].fields[name], "data:%s.%s" % [type, name])
		if of != "":
			held[name] = of
	if not held.is_empty():
		structs.held[type] = held
	return true


## Whether a value of this type has an object of a data class in it
func holds(t: String) -> bool:
	return not _held(t.trim_suffix("?")).is_empty()


## A type as a script writes it, for a message
func written(t: String) -> String:
	return _shown(t.trim_suffix("?"))


func _holding(fields: Array) -> Dictionary:
	var out := {}
	for f in fields:
		if holds(f.type):
			out[f.name] = f.type
	return out


## Whether a function changes what it's handed as this parameter for its caller: an object of a class whose objects are
## changed, and not one the function keeps
func by_reference(cls: String, fn: String, i: int, t: String) -> bool:
	return types.has(t.trim_suffix("?")) and _changes(t.trim_suffix("?")) and not _facts.has("own:%s.%s#%d" % [cls, fn, i])


## The arrays that a function finds twice, as a parameter and in an object, or as two parameters: {cls, f: the function, param: that
## parameter's number, object: that of the one that has the object, or of the other array, -1 for a node's own, field: the array's
## name, place: how the function writes it there (written_as), changes and reads: whether it does by the object or the other}
func found_twice() -> Array:
	var out := []
	for slot: String in _also_at:
		var key := slot.get_slice("#", 0)
		var cls := key.get_slice(".", 0)
		for f: Dictionary in _scripts[cls].funcs.filter(func(one: Dictionary) -> bool: return one.name == key.get_slice(".", 1)):
			for path: String in _also_at[slot]:
				var by := func(kind: String, inside: String) -> bool: return _effects.get(key, {}).get(kind, {}).keys().any(func(p: String) -> bool: return _covers(inside, p))
				var in_object := path.contains("/")
				var object := path.get_slice("/", 0).substr(1).to_int() if path.begins_with("#") else -1
				out.append({"cls": cls, "f": f, "param": slot.get_slice("#", 1).to_int(), "object": object, "field": path.substr(path.rfind("/.") + 2) if in_object else f.params[object].name,
					"place": written_as(path, f), "changes": by.call("writes", path + "/[]") and (not in_object or _leaves(key, path.left(path.rfind("/")))),
					"reads": by.call("reads", path) or by.call("writes", path)})
	return out


## How the function `f` writes a place: `box.cards` for "#0/.cards", `held.cards` for "Kid.held/.cards". "" for one in an array
static func written_as(path: String, f: Dictionary) -> String:
	if path == "" or path.contains("["):
		return ""
	var root := path.get_slice("/", 0)
	root = f.params[root.substr(1).to_int()].name if root.begins_with("#") else root.get_slice(".", 1)
	return root + path.substr(path.find("/")).replace("/", "")


# Which fields hold null, for godot.json and Purr: `Backpack_Slot?`
func _settle(at: Dictionary, slot: String) -> void:
	if at.has("of") and _facts.has("null:" + slot):
		at.type = at.of + "?"


func _declare(c: Dictionary, d: Dictionary) -> void:
	var type := "%s_%s" % [c.name, d.name]
	if d.extends != "" and d.extends != "RefCounted":
		if _canon(d.extends, c.name) in types:
			_err(d, "PGD0123", "`%s` extends `%s`, another data class, and the match keeps each as fields of its own. Give `%s` a field that holds one: `var base := %s.new()`." % [d.name, d.extends, d.name, d.extends])
		else:
			_err(d, "PGD0123", "A data class extends `RefCounted` or nothing, and `%s` extends `%s`. Write `class %s:`." % [d.name, d.extends, d.name])
	for f in d.funcs:
		if not f.read:
			_err(f, "PGD0123", "`%s` can't be in a data class: Godot calls it on a node, and a `%s` isn't one. Give it another name." % [f.name, d.name])
			continue
		var of: Dictionary = f.duplicate()
		of["data"] = type
		of["method"] = not f.static and f.name != "_init"
		of["shown"] = f.name
		of.name = "%s__%s" % [d.name, "new" if f.name == "_init" else f.name]
		of.static = true
		if of.method:
			of.params = [{"name": "self__", "type": type, "line": f.line, "col": 1}] + f.params
		elif f.name == "_init":
			of.ret = type
			of["init"] = true
		types[type].funcs["new" if f.name == "_init" else f.name] = of
		c.funcs.append(of)


func _declare_fields(c: Dictionary, d: Dictionary) -> void:
	var type := "%s_%s" % [c.name, d.name]
	_cls = c.name
	for f in d.fields:
		if f.type == "" and f.value != null:
			f.type = _made_type(f.value)
			if f.type == "":
				f.type = PurrLower._packed_array(f.value)
		f.type = _canon(f.type, c.name)
		types[type].fields[f.name] = f


# A data class that holds one of its own kind, itself or through another, would never end
func _check_holding() -> void:
	for type in types:
		var d: Dictionary = types[type]
		for f in d.fields.values():
			var met := {}
			var next := _held(f.type)
			while not next.is_empty():
				var one: String = next.pop_back()
				if one == type:
					lower._file = d.file
					_err(f, "PGD0123", "A `%s` can't hold a `%s`%s: the match keeps the whole of each inside the other. Keep them all in one array and hold a number: `var %s_at := -1`." % [d.name, d.name, "" if f.type == type else " through this `%s`" % _shown(f.type), f.name])
					break
				if not met.has(one):
					met[one] = true
					for of in types[one].fields.values():
						next.append_array(_held(of.type))


# The types a script writes, by the structs' names
func _name_types(c: Dictionary) -> void:
	_cls = c.name
	for s in c.signals:
		for p in s.params:
			var held := _held(_canon(p.type, c.name))
			if not held.is_empty():
				_err(p, "PGD0123", "A signal can't carry a `%s`. Give it the values the handler needs: `signal %s(%s: int)`." % [types[held[0]].name, s.name, p.name])
	for f in c.fields + c.get("statics", []):
		if f.name.begins_with("_"):
			continue
		if f.type == "" and f.value != null:
			var t := _made_type(f.value)
			if not _held(t).is_empty():
				f.type = t
		f.type = _canon(f.type, c.name)
		_mark(f, "field:%s.%s" % [c.name, f.name])
	for f in c.funcs:
		if not f.read:
			continue
		for i in f.params.size():
			var p: Dictionary = f.params[i]
			p.type = _canon(p.type, c.name)
			if not _held(p.type).is_empty():
				p["of"] = p.type
				if types.has(p.type) and p.has("default"):
					_fact("null:%s.%s#%d" % [c.name, f.name, i])
		f.ret = _canon(f.ret, c.name)
		if not _held(f.ret).is_empty():
			f["of"] = f.ret


# A field of a data class's type: null where it starts with none
func _mark(f: Dictionary, slot: String) -> void:
	if _held(f.type).is_empty():
		return
	f["of"] = f.type
	if types.has(f.type) and (f.value == null or f.value.k == "null"):
		_fact("null:" + slot)
		f.value = null
	elif f.value != null:
		f.value = _starts(f.value)


# A field's first value as the struct written out, `Backpack_Slot { item = 3 }`: `Slot.new(3)` where `_init` only sets
# fields to what it's handed
func _starts(e: Dictionary) -> Dictionary:
	if e.k == "array":
		var items := []
		for item in e.items:
			items.append(_starts(item))
		return e.merged({"items": items}, true)
	if e.k != "call" or e.callee.k != "attr" or e.callee.name != "new":
		return e
	var type := _named(e.callee.obj)
	if type == "":
		return e
	var made := {"k": "data_make", "type": type, "fields": [], "line": e.line, "col": e.col}
	var init: Dictionary = types[type].funcs.get("new", {})
	if init.is_empty():
		return made
	var given := {}
	for i in init.params.size():
		given[init.params[i].name] = e.args[i] if i < e.args.size() else init.params[i].get("default")
	for s in init.body:
		var to := ""
		if s.k == "assign" and s.op == "=":
			to = s.target.id if s.target.k == "name" else (s.target.name if s.target.k == "attr" and s.target.obj.k == "name" and s.target.obj.id == "self" else "")
		if s.k == "pass":
			continue
		if not types[type].fields.has(to) or not s.value.k in ["num", "str", "bool", "name", "unary"]:
			_err(e, "PGD0123", "A field can start with a `%s` whose `_init` only sets fields to what it's handed. This one does more: make it in `early_spawned` or `spawned`." % types[type].name)
			return made
		made.fields.append([to, given[s.value.id] if s.value.k == "name" and given.has(s.value.id) else s.value])
	return made


# ---------------------------------------------------------------------------
# Types, by the structs' names

# `Slot`, `Backpack.Slot` and `Array[Slot]` as `Backpack_Slot` and `Array[Backpack_Slot]`; any other type as it is
func _canon(t: String, cls: String) -> String:
	var g := PurrLower.parse_generic(t)
	if g.size() == 2:
		return "Array[%s]" % _canon(g[1], cls)
	if g.size() == 3:
		return "Dictionary[%s, %s]" % [_canon(g[1], cls), _canon(g[2], cls)]
	var from := cls
	var name := t
	if t.count(".") == 1:
		from = t.get_slice(".", 0)
		name = t.get_slice(".", 1)
	for c in _chain(from):
		if types.has("%s_%s" % [c, name]):
			return "%s_%s" % [c, name]
	return t


# A class and those it extends, nearest first
func _chain(cls: String) -> Array:
	var out := []
	while _scripts.has(cls) and not out.has(cls):
		out.append(cls)
		cls = _scripts[cls].extends
	return out


# The data classes a type holds
func _held(t: String) -> Array:
	if types.has(t):
		return [t]
	var g := PurrLower.parse_generic(t)
	return _held(g[-1]) if not g.is_empty() else []


# ...whether any of them is changed after it's made, so which object it is shows
func _changes(t: String) -> bool:
	return _held(t).any(func(type): return _facts.has("changed:" + type))


# A type as a script writes it, for a message
func _shown(t: String) -> String:
	for type in _held(t):
		t = t.replace(type, types[type].name)
	return t


# The data class a field's first value makes, `Slot.new()`; "" for none
func _made_type(e: Dictionary) -> String:
	return _named(e.callee.obj) if e.k == "call" and e.callee.k == "attr" and e.callee.name == "new" else ""


# The data class an expression names, "" for none
func _named(e: Dictionary) -> String:
	var t := ""
	if e.k == "name" and _look(e.id).is_empty():
		t = _canon(e.id, _cls)
	elif e.k == "attr" and e.obj.k == "name" and _look(e.obj.id).is_empty():
		t = _canon("%s.%s" % [e.obj.id, e.name], _cls)
	return t if types.has(t) else ""


# ---------------------------------------------------------------------------
# Rounds over the functions, until they find nothing more

func _fact(what: String) -> void:
	if not _facts.has(what):
		_facts[what] = true
		_more = true
		if what.begins_with("changed:"):   # (what was handed on as a copy, while its class wasn't known as one that's changed, may be the thing itself)
			_copies.clear()


func _err(at: Dictionary, code: String, message: String) -> void:
	_failed = true
	if not _saying or _mute > 0:
		return
	var once := "%s:%d:%d:%s" % [lower._file, at.get("line", 0), at.get("col", 1), code]
	if not _said.has(once):
		_said[once] = true
		lower._error(at.get("line", 0), at.get("col", 1), code, message)


func _round() -> void:
	for type in types:   # what holds one that's changed is changed with it
		for f in types[type].fields.values():
			if _changes(f.type):
				_fact("changed:" + type)
	for c in _scripts.values():
		lower._file = c.file
		for f in c.funcs:
			if f.read:
				_function(c, f)


func _function(c: Dictionary, f: Dictionary) -> void:
	_cls = c.name
	var had := lower.errors.size()
	_data = f.get("data", "")
	_key = "%s.%s" % [c.name, f.name]
	_ret = f.get("of", f.ret)
	_init_fn = f.get("init", false)
	if not _effects.has(_key):
		_effects[_key] = {"reads": {}, "writes": {}, "moves": {}, "takes": {}, "renamed": {}}
		_again[_key] = _set_again(f.body)
	_gone = {}
	_trail = []
	_done = false
	_loops = []
	_scopes = [{}]
	_twice = PurrLowerTwice.new(self)
	for i in f.params.size():
		var p: Dictionary = f.params[i]
		var held := _held(p.type)
		var kind := "plain" if held.is_empty() else ("param" if _changes(p.type) else "copy")
		var b := _bind(p.name, kind, p.get("of", p.type), "%s#%d" % [_key, i])
		b.path = "#%d" % i
		b.copies = _copies.get(b.slot, {}).keys()
		b["also_at"] = _also_at.get(b.slot, {}).keys()
		if i == 0 and f.get("method", false):
			_scopes[0]["self"] = b
	var ahead := []
	if _init_fn:
		var b := _bind("self__", "own", _data, _key + ".self")
		_scopes[0]["self"] = b
		ahead.append({"k": "var", "name": "self__", "type": _data, "value": {"k": "data_make", "type": _data, "fields": [], "line": f.line, "col": 1}, "line": f.line, "col": 1})
	var body := _block(f.body)
	if not _done:
		_twice.ends({})
	if _init_fn and not _done:
		body.append({"k": "return", "value": {"k": "name", "id": "self__", "line": f.line, "col": 1}, "line": f.line, "col": 1})
	if _saying:
		f.body = ahead + body
		var said := lower.errors.slice(had)   # (one of an object in two places is found out at a later line)
		said.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line or a.line == b.line and a.col < b.col)
		lower.errors.resize(had)
		lower.errors.append_array(said)


# A local, a parameter or a loop's variable. `kind`: `own`, an object only this function has; `alias`, another name for
# the place `node`; `param`, the caller's; `copy`, one nothing changes; `shared`, a copy that's read until what it was
# copied from changes; `plain`, no data class's
func _bind(name: String, kind: String, type: String, slot: String) -> Dictionary:
	_ids += 1
	var b := {"id": _ids, "name": name, "kind": kind, "type": type, "slot": slot, "none": false, "node": {}, "path": "@%d" % _ids,
		"via": [], "popped": false, "copies": [], "asks": []}
	_scopes.back()[name] = b
	return b


func _look(name: String) -> Dictionary:
	for i in range(_scopes.size() - 1, -1, -1):
		if _scopes[i].has(name):
			return _scopes[i][name]
	return {}


func _is_null(b: Dictionary) -> bool:
	return b.none or (types.has(b.type) and _facts.has("null:" + b.slot))


# ---------------------------------------------------------------------------
# Places: "Backpack.slots/[2]/.reward"

# Whether what is at `a` may be `b`, or hold it
static func _covers(a: String, b: String) -> bool:
	var x := a.split("/")
	var y := b.split("/")
	if x.size() > y.size():
		return false
	for i in x.size():
		if x[i] != y[i] and not (x[i].begins_with("[") and y[i].begins_with("[") and (x[i] == "[]" or y[i] == "[]")):
			return false
	return true


# Whether one is the other, or holds it
static func _meets(a: String, b: String) -> bool:
	return _covers(a, b) or _covers(b, a)


# Where what a name stands for is: in more than one place for one of `a + b`. The elements, for an array made of them
static func _from(b: Dictionary) -> Array:
	return ([b.path] + b.get("also", [])).filter(func(from: String): return from != "").map(func(from: String): return from + ("/[]" if b.get("whole", false) else ""))


# The places a value is a copy of: none where it is the one there
func _copied(r: Dictionary) -> Array:
	if r.cat in ["shared", "picked"]:
		return _from(r)
	if r.cat == "place" and r.path.begins_with("#"):
		return _scopes[0].values().filter(func(b): return b.path == r.path.get_slice("/", 0)).reduce(func(all, b): return all + b.copies, [])
	return []


func _effect(kind: String, path: String) -> void:
	if path == "" or path.begins_with("@"):
		return
	if not _effects[_key][kind].has(path):
		_effects[_key][kind][path] = true
		_more = true


# What is at `path` is another from here on: the locals that name it, or a part of it, name nothing
func _moved(path: String, line: int) -> void:
	if path == "":
		return
	_effect("moves", path)
	_trail.append([path, true])
	_drop(path, line, "moved")


# ...and what was there is kept elsewhere, where what is done to it doesn't show in a copy
func _taken(path: String, line: int) -> void:
	if path == "":
		return
	_effect("takes", path)
	_drop(path, line, "taken")


func _drop(path: String, line: int, why: String) -> void:
	if why != "moved":
		_unseen(func(to): return _meets(path, to))
	for scope in _scopes:
		for b in scope.values():
			if _gone.has(b.id):
				continue
			if b.has("names") and why != "taken" and _covers(path, b.names.path):
				_gone[-b.id] = {"line": line, "why": why}
			if b.kind == "alias" and why != "taken" and _covers(path, b.path) or b.kind == "shared" and why != "moved" and _from(b).any(func(from): return _meets(path, from)):
				_gone[b.id] = {"line": line, "why": why, "at": _into.get("at", "")}
			elif why == "taken" and b.copies.any(func(from): return _meets(path, from)):
				_lose(b, line, why)


# A local whose object was put somewhere (`low.append(s)`) reads as it is there, until that is changed, or is kept elsewhere
func _unseen(asked: Callable) -> void:
	for id in _gone:
		if id is int and _gone[id].get("to", []).any(asked):
			_gone[id] = _gone[id].merged({"to": []}, true)


# Something in what is at `path` is changed, or, for an array's `slots/[]`, which it has: what was copied from there, or
# from what holds it, isn't as it is in Godot any more
func _changed(path: String, line: int) -> void:
	if path == "":
		return
	_trail.append([path, false])
	_twice.changed(path)
	var deep := path.count("/")
	var inside := func(from: String) -> bool: return from.count("/") < deep and _covers(from, path)
	_unseen(inside)
	for id in _gone:
		if id is int and not _gone[id].get("tests", []).is_empty():
			_gone[id] = _gone[id].merged({"tests": PurrLowerTwice.still(_gone[id].tests, path)}, true)
	for scope in _scopes:
		for b in scope.values():
			if not _gone.has(b.id) and (b.kind == "shared" and _from(b).any(inside) or b.copies.any(inside)):
				_lose(b, line, "changed")
			if b.kind == "alias" and _meets(path, b.path):
				b.touched = _at_line
			if b.get("adding", "") != "" and _covers(b.adding, path) and b.adding.count("/") == deep and not (_taking == b.one if b.has("one") else _erasing):
				b.added = true
			if b.has("reads"):
				b.loose = b.loose or b.reads.any(func(read): return _meets(path, read)) or b.ending and path.ends_with("[]") and _covers(path, b.path)


# A copy is out of date, and with a parameter that is one, the names for what's in it
func _lose(b: Dictionary, line: int, why: String) -> void:
	_gone[b.id] = {"line": line, "why": why}
	if b.kind == "param":
		_drop(b.path, line, why)


# The object at `r` is changed: its class is one whose objects show which they are. `list`: only which ones it has
func _written(r: Dictionary, at: Dictionary, list := false) -> void:
	if r.has("said"):
		_err(at, "PGD0124", r.said)
		return
	if r.cat in ["shared", "picked"] and r.get("bind", {}).has("first"):
		_err(at, "PGD0124", "`%s` may be a copy of the `%s` that is kept, which this would not change. %s" % [r.bind.name, _shown(r.t), r.bind.first])
		return
	if r.cat in ["shared", "picked"]:
		_err(at, "PGD0124", "This changes a copy: what `filter`, `slice`, `duplicate`, `values`, `+`, `pick_random` and `a if ... else b` give is the objects themselves in Godot, and copies in the match. Change one where it is kept: `slots[i].count = 3`.")
		return
	if _init_fn and r.via.size() == 1 and r.path.begins_with("@"):
		return   # `_init` setting what it makes
	for type in r.via:
		_fact("changed:" + type)
	var path: String = r.path + ("/[]" if list and r.path != "" else "")
	_effect("writes", path)
	if r.has("renamed") and _data != "":
		_effect("renamed", path)
	_twice.turn = r.get("loop", {}).get("turn", 0)
	_changed(path, at.get("line", 0))
	_twice.turn = 0


# ---------------------------------------------------------------------------
# Statements

func _block(stmts: Array) -> Array:
	var outer := _out
	_out = []
	_scopes.append({})
	_twice.rests.push_back({"depth": _scopes.size() - 1, "lines": []})
	var asked: int = _twice.asking.size()
	var i := 0
	while i < stmts.size():
		_rest = stmts.slice(i + 1)
		var lines := _always_runs(stmts[i], _rest)
		if not lines.is_empty():
			stmts = lines + _rest
			i = 0
			continue
		_twice.rests.back().lines = _rest
		_statement(stmts[i])
		if not _done:
			_twice.settle()
		i += 1
	_twice.rests.pop_back()
	_twice.asking.resize(asked)
	_scopes.pop_back()
	var out := _out
	_out = outer
	return out


func _statement(s: Dictionary) -> void:
	if is_same(s, _skip) or not _put_back(s).is_empty():
		_out.append({"k": "pass", "line": s.line, "col": s.get("col", 1)})
		return
	_at_line += 1
	_whole = s.e if s.k == "expr" else {}
	_into = {}
	match s.k:
		"var":
			_var(s)
		"assign":
			_assign(s)
		"expr":
			var r := _rw(s.e)
			_out.append(s.merged({"e": r.n}, true))
		"await":
			if _data != "":
				_err(s, "PGD0123", "A data class's function can't await. Await in the script's own function, and call this before or after.")
			_out.append(s.merged({"e": _rw(s.e).n}, true))
			_twice.told()
			_unseen(func(_to): return true)
			for scope in _scopes:   # whatever ran meanwhile may have moved anything
				for b in scope.values():
					if b.kind == "alias" and not b.path.begins_with("@") and not (b.name == "@in" and not b.path.contains("/[")):
						_gone[b.id] = {"line": s.line, "why": "moved"}
					elif b.has("names") and not b.names.path.begins_with("@"):
						_gone[-b.id] = {"line": s.line, "why": "moved"}
					elif not _gone.has(b.id) and (b.kind == "shared" and _from(b).any(func(from): return not from.begins_with("@")) or not b.copies.is_empty()):
						_lose(b, s.line, "changed")
		"if":
			_if(s)
		"while":
			var written := {}
			_twice.rests.push_back({"depth": _scopes.size() - 1, "lines": [s.cond, s.body]})
			_loop(func():
				var c := _truth(s.cond)
				written["s"] = s.merged({"cond": c, "body": _block(s.body)}, true))
			_twice.rests.pop_back()
			_out.append(written.s)
		"for":
			_for(s)
		"match":
			_match(s)
		"return":
			_return(s)
		"break", "continue":
			if not _loops.is_empty():
				_loops.back().ends.append(_gone.duplicate())
				if s.k == "break":
					_loops.back().ends.back().erase(_loops.back().over)
			_done = true
			_out.append(s)
		_:
			_out.append(s)
	_out.append_array(_after)
	_after = []


func _if(s: Dictionary) -> void:
	var ends := []
	var branches := []
	var over := false   # (none of the branches after one that always runs does)
	var asked: int = _twice.asking.size()
	var left := asked   # (those before that left: `if s.count < 3: continue`, whose answer was no for all that comes after)
	for br in s.branches:
		var c := _truth(br[0])
		var known := _known(br[0], c)
		var otherwise := _gone.duplicate()
		_twice.ask(br[0], false)
		branches.append([c, _block(br[1])])
		if not _done and not over and known >= 0:
			ends.append(_gone)
		elif ends.is_empty():
			left += 1
		over = over or known > 0
		_done = false
		_gone = otherwise
		_twice.asking.pop_back()
		_twice.ask(br[0], true)
	var other = null
	if s.else_body != null:
		other = _block(s.else_body)
	if not _done and not over:
		ends.append(_gone)
	_twice.asking.resize(left)
	_out.append(s.merged({"branches": branches, "else_body": other}, true))
	_join(ends)


# What `if slots.has(s):` does where it always does: the lines are then as good as those around it, whose locals they
# share. `rest`: the ones after it. [] for any other line
func _always_runs(s: Dictionary, rest: Array) -> Array:
	if s.k != "if" or _known(s.branches[0][0]) <= 0:
		return []
	var lines: Array = s.branches[0][1]
	var clash := func(line): return line.k in ["return", "break", "continue"] or line.has("name") and _names(rest, line.name)
	return [] if lines.any(clash) else lines


static func _names(lines: Array, name: String) -> bool:
	return lines.any(func(line): return line.get("name", "") == name or PurrLowerOrder.names_in(line).has(name))


# Whether a test, written as `c`, is always (1) or never (-1) true: `slots.has(s)`, where `s` names one of them, and
# `at >= 0`, where `at` is `slots.find(s)`
func _known(e: Dictionary, c := {}) -> int:
	c = _bare(c) if not c.is_empty() else {"k": ""}
	if c.k == "bool":
		return 1 if c.value else -1
	e = _bare(e)
	if e.k == "unary" and e.op in ["not", "!"]:
		return -_known(e.e, c.get("e", {}))
	if e.k == "call" and e.callee.k == "attr" and e.callee.name == "has" and e.args.size() == 1 and e.args[0].k == "name" and _look(e.args[0].id).get("kind", "") == "alias":
		return 0 if _element_named(e.args[0], _quiet(e.callee.obj).n).is_empty() else 1
	if e.k != "binary" or not e.op in [">=", "!=", ">", "<", "=="]:
		return 0
	var l := _bare(e.l)
	if l.k != "name" or _look(l.id).get("which", 0) == 0:
		return 0
	match e.op + _number(e.r, {}):
		">=0", "!=end-1", ">end-1":
			return 1
		"<0", "==end-1":
			return -1
	return 0


func _match(s: Dictionary) -> void:
	var subject: Dictionary = _rw(s.subject).n
	var ends := [_gone.duplicate()]
	var began := _gone
	var branches := []
	for b in s.branches:
		_gone = began.duplicate()
		_scopes.append({})
		for p in b.patterns:
			_pattern_names(p)
		var made: Dictionary = b.merged({"guard": _truth(b.guard) if b.guard != null else null, "body": _block(b.body)}, true)
		_scopes.pop_back()
		branches.append(made)
		if not _done:
			ends.append(_gone)
		_done = false
	_out.append(s.merged({"subject": subject, "branches": branches}, true))
	_join(ends)


func _pattern_names(p: Dictionary) -> void:
	if p.get("k", "") == "bind":
		_bind(p.name, "plain", "", "")
	for item in p.get("items", []):
		_pattern_names(item)


# The ways to here: what one of them lost is lost
func _join(ends: Array) -> void:
	_done = ends.is_empty()
	_gone = {}
	for end in ends:
		for id in end:
			if not _gone.has(id):
				_gone[id] = end[id]
			elif id is int and _gone[id] != end[id] and _gone[id].has("to"):   # (put somewhere by both ways, or by one that lost it)
				var to: Array = end[id].get("to", [])
				_gone[id] = _gone[id].merged({"to": [] if to.is_empty() or _gone[id].to.is_empty() else _gone[id].to + to, "tests": []}, true)
	_twice.keep(PurrLowerTwice.joined(ends))


# A loop's body read twice, the second time with what the first lost. `turn`: which loop it is, where each turn has another
# element. `over`: the local that stands for what it goes over, which a turn after `break` never asks for
func _loop(body: Callable, turn := 0, over := 0) -> void:
	var began := _gone.duplicate()
	var writing := _out
	for again in 2:
		_loops.append({"ends": [], "over": over})
		_mute += 1 - again
		_out = []
		body.call()
		_mute -= 1 - again
		var ends: Array = _loops.pop_back().ends
		ends.append(began.duplicate())
		if not _done:
			ends.append(_gone)
		_join(ends)
		_twice.next(turn)
	_done = false
	_out = writing


func _var(s: Dictionary) -> void:
	s = _made_there(s)
	var want := _canon(s.type, _cls)
	var r := _rw(s.value) if s.value != null else _r({}, want, "null")
	var t: String = want if want != "" else r.t
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	if _held(t).is_empty():
		var b := _bind(s.name, "plain", t, slot)
		if r.cat in ["place", "own"] and r.path.contains("/") and PurrLower.by_reference(t) and not _again[_key].has(s.name):
			# `var tags := slot.tags`: the object's own array, by another name if either changes (PurrLowerAliases)
			b["names"] = r
			b.of = r.n
			_reads(b, r.n)
			var out := _out
			_out = []
			s = s.merged({"steady": _steady(r.n, s, [0]), "keeps": _out, "value": r.n}, true)
			_out = out
			b["line"] = s
			_out.append(s)
			return
		b.asks = r.get("asks", []).map(func(test): return test.duplicate())
		b["finds"] = r.get("of", {})
		b["which"] = r.get("which", 0)
		if PurrLower.by_reference(t) and r.cat != "fresh" and r.path != "" and not _again[_key].has(s.name):
			b.path = r.path   # (`var tags := slot.tags`, or `var it := list` of what the function is handed: a line that changes `it` changes that)
			b.via = r.via
			b["also_at"] = r.get("bind", {}).get("also_at", [])
		_out.append(s if s.value == null else s.merged({"value": r.n}, true))
		return
	if not (_changes(t) or types.has(t) and r.cat in ["place", "own"] and r.path.contains("/") and _sought(_rest, s.name)) or r.cat in ["fresh", "null", "shared", "picked"]:
		var none: bool = r.cat == "null" and types.has(t)
		if none or r.none:
			_fact("null:" + slot)
		var typed: String = t + ("?" if types.has(t) and _facts.has("null:" + slot) else "")
		var value = {"k": "null", "line": s.line, "col": s.col} if none else (r.n if s.value != null else null)
		var kind := "copy" if not _changes(t) else ("shared" if r.cat in ["shared", "picked"] else "own")
		var b := _bind(s.name, kind, t, slot)
		b.popped = r.get("popped", false)
		if kind == "shared" and r.get("whole", false) and _added(_rest, s.name):
			# `var keep := slots.filter(...)`, then `keep.append(s)`: an array of its own, with some that are in two places
			_into = {"op": "=", "list": b.path, "to": b.path, "at": s.name}
			if _twice.put(r, s, _both(r)):
				kind = "own"
				b.kind = "own"
		if kind == "shared":
			b.path = r.path
			b.also = r.get("also", [])
			b.whole = r.get("whole", false)
			b.of = r.get("of", {})
			b.asks = r.get("asks", []).map(func(test): return test.duplicate())
			_reads(b, b.of)
			var made := _made_or_there(s.value)
			if not made.is_empty():
				b["first"] = _first(s.name, made.there, made.fresh)
		elif kind == "own":
			_twice.made(b.path + "/[]")
		_out.append(s.merged({"type": typed, "value": value}, true))
		return
	# Another name for the place: what works out which one is done here, once
	var b := _bind(s.name, "alias", t, slot)
	b.node = _steady(r.n, s, [0])
	if b.node.k == "name" and b.node.id == "self__":
		b.node["named"] = true   # (`var me := self`: its fields are read as any other object's)
	b.none = r.none
	b.path = r.path
	b.via = r.via
	b.of = r.n
	b.asks = r.get("asks", []).map(func(test): return test.duplicate())
	_reads(b, r.n)
	_out.append({"k": "data_alias", "name": s.name, "node": b.node, "line": s.line, "col": s.col})


# Whether lines put more in the array a local has
static func _added(node: Variant, name: String) -> bool:
	if node is Array:
		return node.any(func(one): return _added(one, name))
	if not node is Dictionary:
		return false
	if node.get("k", "") == "call" and node.callee.k == "attr" and node.callee.name in ["append", "push_back", "push_front", "insert", "append_array"] and node.callee.obj.k == "name" and node.callee.obj.id == name:
		return true
	return node.values().any(func(one): return (one is Array or one is Dictionary) and _added(one, name))


# `var slot := by[id] if by.has(id) else Slot.new()`, or `by.get(id, Slot.new())`, whose lines end in `by[id] = slot`: the
# new one is put there first, and `slot` names it there. `s` again for any other
func _made_there(s: Dictionary) -> Dictionary:
	var made := _made_or_there(s.value)
	if made.is_empty():
		return s
	var there: Dictionary = made.there
	var put := -1 if _again[_key].has(s.name) else _put_later(s.name, there, func(line): return _alike(line.target, there))
	if put < 0 or _looks(made.fresh, _root(there)):
		return s
	_mute += 1
	var map: String = _rw(there.obj).t
	_mute -= 1
	if not map.begins_with("Dictionary[") or _held(map).is_empty():
		return s
	var rest := _rest
	var at := {"line": s.line, "col": s.col}
	var none := {"k": "unary", "op": "not", "e": _call_of(there.obj, "has", s, [there.index])}.merged(at)
	_statement({"k": "if", "branches": [[none, [{"k": "assign", "op": "=", "target": there, "value": made.fresh}.merged(at)]]], "else_body": null}.merged(at))
	_rest = rest
	_skip = _rest[put]
	return s.merged({"value": there}, true)


# `by[id] if by.has(id) else Slot.new()`, or `by.get(id, Slot.new())`: {there: `by[id]`, fresh: `Slot.new()`}. {} for any other
func _made_or_there(e: Variant) -> Dictionary:
	if e == null or not e.k in ["ternary", "call"]:
		return {}
	var there := {}
	var fresh := {}
	if e.k == "call":
		if e.callee.k != "attr" or e.callee.name != "get" or e.args.size() != 2:
			return {}
		there = {"k": "index", "obj": e.callee.obj, "index": e.args[0], "line": e.line, "col": e.col}
		fresh = e.args[1]
	else:
		var has: Dictionary = PurrLowerLists.written(e.cond)
		there = e.a
		fresh = e.b
		if has.k == "unary" and has.op in ["!", "not"]:
			has = PurrLowerLists.written(has.e)
			there = e.b
			fresh = e.a
		var asked := [has.callee.obj, has.args[0]] if has.k == "call" and has.callee.k == "attr" and has.callee.name == "has" and has.args.size() == 1 \
			else ([has.r, has.l] if has.k == "binary" and has.op == "in" else [])
		if asked.is_empty() or there.k != "index" or not _alike(there.obj, asked[0]) or not _alike(there.index, asked[1]):
			return {}
	return {"there": there, "fresh": fresh} if _made_type(fresh) != "" and _calm(there) else {}


# How to have what a dictionary has, or a new one put there
func _first(name: String, there: Dictionary, fresh: Dictionary) -> String:
	var at := PurrLowerOrder.text(there)
	return "Put a new one there first, and name it after: `if not %s.has(%s): %s = %s`, then `var %s := %s`." % [PurrLowerOrder.text(there.obj), PurrLowerOrder.text(there.index), at, PurrLowerOrder.text(fresh), name, at]


# Which line after this one puts `name` back where it is, one that `is_there` says does so: -1 for none, or where what is
# between may tell that it was put there already
func _put_later(name: String, there: Dictionary, is_there: Callable) -> int:
	for i in _rest.size():
		var line: Dictionary = _rest[i]
		if line.k == "assign" and line.op == "=" and line.value.k == "name" and line.value.id == name and line.target.k == "index" and is_there.call(line):
			var between := _rest.slice(0, i)
			return -1 if _looks(between, _root(there)) or _sets(between, PurrLowerOrder.names_in(line.target)) else i
	return -1


# Whether lines set one of `names`, themselves or by what they call
func _sets(node: Variant, names: Dictionary, seen := {}) -> bool:
	if node is Array:
		return node.any(func(one): return _sets(one, names, seen))
	if not node is Dictionary:
		return false
	if node.get("k", "") == "assign" and names.has(PurrLowerOrder.own_name(node.target)):
		return true
	return _in_calls(node, seen, func(body): return _sets(body, names, seen)) or node.values().any(func(one): return (one is Array or one is Dictionary) and _sets(one, names, seen))


# Whether a loop's lines set one of `names`, and it goes on after: `slots = []; break` ends it
func _sets_on(body: Array, names: Dictionary) -> bool:
	for s in body:
		if s.k == "if":
			if s.branches.any(func(br): return _sets([br[0]], names) or _sets_on(br[1], names)) or s.else_body != null and _sets_on(s.else_body, names):
				return true
		elif _sets(s, names) and not body.back().k in ["break", "return"]:
			return true
	return false


# Whether lines take something out of the dictionary `root`, themselves or by what they call. `but`: other than by a key
# that comes from one of these names (`by_id.erase(s.id)`). `ends`: what ends the loop they are in, after which it looks no more
func _empties(node: Variant, root: String, but := {}, ends := ["break", "return"], seen := {}) -> bool:
	if node is Array:
		return not (not node.is_empty() and node.back() is Dictionary and node.back().get("k", "") in ends) and node.any(func(one): return _empties(one, root, but, ends, seen))
	if not node is Dictionary:
		return false
	var from := func(e: Variant) -> bool: return PurrLowerOrder.names_in(e).keys().any(func(name): return but.has(name))
	match node.get("k", ""):
		"var":
			if node.value != null and from.call(node.value):
				but[node.name] = true
		"for", "while":
			ends = ends.filter(func(k): return k != "break")
		"call":
			if node.callee.k == "attr" and node.callee.name in ["erase", "clear"] and _root(node.callee.obj) == root:
				return node.callee.name == "clear" or not from.call(node.args)
			var handed: Array = node.args.map(from)
			if _in_calls(node, seen, func(body): return _empties(body, root, _params_of(body, handed), [], seen)):
				return true
	return node.values().any(func(one): return (one is Array or one is Dictionary) and _empties(one, root, but, ends, seen))


# The parameters of the function of these lines that are `handed` one of those asked for
func _params_of(body: Array, handed: Array) -> Dictionary:
	var out := {}
	for c in _scripts.values():
		for f in c.funcs:
			if is_same(f.body, body):
				for i in mini(f.params.size(), handed.size()):
					if handed[i]:
						out[f.params[i].name] = true
	return out


# Whether nothing would be wrong with what `line` reads, which is then as if it was never read
func _would(line: Callable) -> bool:
	var failed := _failed
	var kept := [_gone.duplicate(), _out, _trail.size(), _done]
	_failed = false
	_out = []
	_mute += 1
	line.call()
	_mute -= 1
	var fine := not _failed
	_failed = failed
	_gone = kept[0]
	_out = kept[1]
	_trail.resize(kept[2])
	_done = kept[3]
	return fine


# Whether `asked` is so of the body of a function `node` calls, each once: its script's own of the name, or any script's
func _in_calls(node: Dictionary, seen: Dictionary, asked: Callable) -> bool:
	if node.get("k", "") != "call" or not node.callee.k in ["name", "attr"]:
		return false
	var fn: String = node.callee.id if node.callee.k == "name" else node.callee.name
	var own := _functions(_cls, fn) if node.callee.k == "name" or node.callee.obj.k == "name" and node.callee.obj.id == "self" else []
	var once: String = fn if own.is_empty() else "%s.%s" % [own[0][0], fn]
	if seen.has(once):
		return false
	seen[once] = true
	if own.is_empty():
		for c in _scripts:
			for f in _scripts[c].funcs:
				if fn in [f.name, f.get("shown", "")]:
					own.append([c, f])
	var inside := _cls
	return own.any(func(one):
		_cls = one[0]
		var so: bool = asked.call(one[1].body)
		_cls = inside
		return so)


# The field or the local a place is in: `by` of `self.by[id]`
static func _root(e: Dictionary) -> String:
	while e.k in ["attr", "index", "data_get", "data_some", "paren"]:
		if e.k == "attr" and e.obj.k == "name" and e.obj.id == "self":
			return e.name
		e = e.e if e.k in ["data_some", "paren"] else e.obj
	return e.get("id", "")


# Whether lines may look at what `root` holds, themselves, by another name of it or by what they call, or may not all run
func _looks(node: Variant, root: String, inside := false, seen := {}) -> bool:
	if node is Array:
		return node.any(func(one): return _looks(one, root, inside, seen))
	if not node is Dictionary:
		return false
	match node.get("k", ""):
		"await":
			return true
		"return", "break", "continue":
			if not inside:
				return true
		"name":
			if node.id == root:
				return true
			var b := {} if inside else _look(node.id)
			var of := _look(root)
			var held: Array = [of.path] if not of.is_empty() else _chain(_cls).map(func(c): return "%s.%s" % [c, root])
			return not b.is_empty() and held.any(func(path): return (_from(b) + b.copies + ([b.names.path] if b.has("names") else [])).any(func(from): return _covers(from, path) or _held(b.type) != [] and b.type.begins_with("Dictionary[") and _meets(from, path)))
		"attr":
			if node.name == root:
				return true
		"call":
			if not node.callee.k in ["name", "attr"] or node.callee.get("id", node.callee.get("name", "")) in ["call", "callv", "call_deferred", "emit", "emit_signal"] \
					or _in_calls(node, seen, func(body): return _looks(body, root, true, seen)):
				return true
	return node.values().any(func(one): return (one is Array or one is Dictionary) and _looks(one, root, inside, seen))


# `slots[i] = slot`, where `slot` names what is there: the local, {} for any other line
func _put_back(s: Dictionary) -> Dictionary:
	if s.k != "assign" or s.op != "=" or s.value.k != "name" or not s.target.k in ["attr", "index"] or not _calm(s.target):
		return {}
	var b := _look(s.value.id)
	if b.is_empty() or b.kind != "alias" and not b.has("names") or _gone.has(b.id) or _gone.has(-b.id) or b.loose:
		return {}
	_mute += 1
	var kept := _gone.duplicate()
	var there: Dictionary = _rw(s.target, true).n
	_gone = kept
	_mute -= 1
	var of: Dictionary = b.of
	if there.k == "index" and of.k in ["index", "data_get"]:
		var at := _number(there.index, there.obj)
		return b if at != "" and at == _number(of.index, of.obj) and _alike(there.obj, of.obj) else {}
	return b if _alike(there, of) else {}


# A place that reads the same from here on: an index worked out is kept in a local of its own
func _steady(e: Dictionary, s: Dictionary, count: Array) -> Dictionary:
	match e.k:
		"attr", "data_some":
			var key := "obj" if e.k == "attr" else "e"
			return e.merged({key: _steady(e[key], s, count)}, true)
		"index", "data_get":
			var of := _steady(e.obj, s, count)
			var index: Dictionary = e.index
			if index.k == "num" and index.text.begins_with("-") or index.k == "unary" and index.op == "-" and index.e.k == "num":
				index = {"k": "binary", "op": "-", "l": _call_of(of, "size", e), "r": {"k": "num", "text": index.text.substr(1) if index.k == "num" else index.e.text,
					"is_float": false, "line": e.line, "col": e.col}, "line": e.line, "col": e.col}
			if not index.k in ["num", "str"]:
				index = _keep(index, s, count)
			return e.merged({"obj": of, "index": index}, true)
		"call":   # a node a function gave
			return _keep(e, s, count)
		"name":   # ...or one a local names, which may name another later
			if _look(e.id).get("kind", "") == "plain" and _again[_key].has(e.id):
				return _keep(e, s, count)
	return e


# The names a function sets after it declares them
static func _set_again(at: Variant, out := {}) -> Dictionary:
	if at is Array:
		for one in at:
			_set_again(one, out)
	elif at is Dictionary:
		if at.get("k", "") == "assign" and at.target.k == "name":
			out[at.target.id] = true
		for one in at.values():
			if one is Array or one is Dictionary:
				_set_again(one, out)
	return out


func _keep(value: Dictionary, s: Dictionary, count: Array) -> Dictionary:
	var name := "%s__at%d_%d" % [s.name.trim_prefix("@"), s.line, count[0]]
	count[0] += 1
	_out.append({"k": "var", "name": name, "type": "", "value": value, "inferred": true, "line": s.line, "col": s.col})
	return {"k": "name", "id": name, "line": s.line, "col": s.col}


static func _call_of(obj: Dictionary, name: String, at: Dictionary, args := []) -> Dictionary:
	return {"k": "call", "callee": {"k": "attr", "obj": obj, "name": name, "line": at.line, "col": at.col}, "args": args, "line": at.line, "col": at.col}


# Whether a place is written `self.at.x`, not `at.x`: Godot reads all of `at` first then (PurrLowerCtx._one_part)
static func _of_self(e: Dictionary) -> bool:
	while e.k in ["attr", "index", "paren"]:
		e = e.e if e.k == "paren" else e.obj
	return e.k == "name" and e.id == "self"


func _assign(s: Dictionary) -> void:
	var since := _trail.size()
	var v := _rw(s.value)
	if s.target.k == "name":
		var b := _look(s.target.id)
		if not b.is_empty() and b.kind != "plain":
			_assign_local(s, b, v)
			return
		if not b.is_empty():
			_twice.stepping = s.op[0] if s.op in ["+=", "-="] and s.value.k == "num" and not s.value.text.begins_with("-") and s.value.text.to_float() > 0.0 else ""
			_changed(b.path, s.line)
			b.erase("turn")
			b.erase("finds")
			b.erase("which")
	var t := _rw(s.target, true)
	if _trail.size() > since and t.path.contains("/"):
		_check_target(s, t.path.left(t.path.rfind("/")), since)
	if _held(t.t).is_empty():
		_written(t, s)
		_twice.stepping = ""
		if PurrLower.by_reference(t.t):
			_moved(t.path, s.line)   # (`slot.tags = []`: what named the old one)
		_out.append(s.merged({"target": t.n, "value": v.n}.merged({"of_self": true} if _of_self(s.target) else {}), true))
		return
	var element: bool = t.path.ends_with("]")
	if (v.cat == "null" or v.none) and types.has(t.t) and not element:
		_fact("null:" + t.slot)
	if v.cat == "null" and element:
		_err(s.value, "PGD0124", "An element can't be null in the match. Take it out (`remove_at`, or `erase(key)` of a dictionary), or keep a `var used := false` in `%s`." % _shown(t.t))
	_into = {"op": "=", "list": t.path, "to": t.path, "at": PurrLowerOrder.text(s.target)}
	var itself := _of_itself(v, t.n)
	if not itself:
		_take_out(t.n, s, false)
	else:
		_take_out_asked(t.n, s, v.get("asks", []))
	var value: Dictionary = _kept(v, s) if itself else _stored(v, s.value, t.none)
	_twice.made(t.path + "/[]")
	_twice.replaced(t.n, t.path, v, itself)
	_written(t, s)
	_moved(t.path, s.line)
	_out.append(s.merged({"target": t.n, "value": value}, true))


# A local given another object
func _assign_local(s: Dictionary, b: Dictionary, v: Dictionary) -> void:
	if v.cat == "null" and types.has(b.type) or v.none:
		_fact("null:" + b.slot)
	var put := _put_later(b.name, b.of, func(line): return _put_back(line).get("id", 0) == b.id) if b.kind == "alias" and v.cat == "fresh" else -1
	if put >= 0:
		# `slot = Slot.new()`, whose lines end in `by[id] = slot`: it is put there first, and still names what is there
		_skip = _rest[put]
		_gone[b.id] = {"line": s.line, "why": "moved"}
		_assign(_skip.merged({"value": s.value, "line": s.line, "col": s.col}, true))
		_gone.erase(b.id)
		return
	if b.kind == "alias" and b.of.k in ["index", "data_get"] and v.cat == "fresh" and _rest.any(func(line): return line.k == "assign" and _put_back(line).get("id", 0) == b.id):
		_err(s, "PGD0124", "`%s` names one `%s`, and the lines after this one may look for the new one before it is put there. %s" % [b.name, _shown(b.type), _first(b.name, b.of, s.value)])
		return
	if b.kind == "alias" or (b.kind in ["param", "shared"] and _changes(b.type)):
		_err(s, "PGD0124", "`%s` names one `%s`, so it can't name another later. Keep which one it is instead: `var best := -1`, then `best = i`, and `slots[best]` where you use it." % [b.name, _shown(b.type)])
		return
	var on: Dictionary = s.target.merged({"id": b.get("as", s.target.id)}, true)
	_into = {"op": "=", "list": b.path, "to": b.path, "at": b.name}
	var itself := _of_itself(v, on)
	if not itself:
		_take_out(on, s, false)
	var value: Dictionary = _kept(v, s) if itself else _stored(v, s.value, _is_null(b))
	_twice.made(b.path + "/[]")
	_twice.replaced(on, b.path, v, itself)
	_drop(b.path, s.line, "moved")
	_gone.erase(b.id)
	_out.append(s.merged({"target": on, "value": value}, true))


# `how`: `copy`, over a copy of what it is over, whose elements the loop only reads; `each`, over `slots` for
# `slots.duplicate()`, whose lines take out none but the one they are at: the next one is then where that was
func _for(s: Dictionary, how := "") -> void:
	var iter: Dictionary = s.iter
	var values := {}
	var made: String = iter.callee.name if iter.k == "call" and iter.callee.k == "attr" and iter.args.is_empty() else ""
	if how != "copy" and made in ["values", "duplicate"]:
		values = _rw(iter.callee.obj)
		if not values.cat in ["place", "own"] or not values.t.begins_with("Dictionary[" if made == "values" else "Array[") or not _changes(values.t) and (made == "values" or _held(values.t).is_empty() or not _sought(s.body, s.name)):
			values = {}
		elif made == "duplicate" and how == "":
			_for(s, "each" if _would(func(): _for(s, "each")) else "copy")
			return
	var r: Dictionary = values if not values.is_empty() else _rw(iter)
	var g := PurrLower.parse_generic(r.t)
	var elem: String = "" if g.is_empty() else (g[1] if g.size() == 2 or values.is_empty() else g[2])
	var type := _canon(s.type, _cls)
	if type != "":
		elem = type
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	# (One whose lines put another array there goes on over the one it began with: a copy, which PurrLowerCtx._looped_over keeps)
	var by_place: bool = how != "copy" and r.cat in ["place", "own"] and (_changes(elem) or not _held(elem).is_empty() and _sought(s.body, s.name)) \
			and (how == "each" or not (r.n.k in ["name", "attr"] and _sets_on(s.body, {_root(r.n): true})))
	# (`values()` is an array of its own, which still has what the loop takes out of the dictionary)
	if by_place and made == "values" and not values.is_empty() and _empties(s.body, _root(r.n)):
		if _would(func(): _for(s, "copy")):
			_for(s, "copy")
			return
		var other := _empties(s.body, _root(r.n), {s.name: true})
		if other:
			_err(s, "PGD0125", "This loop changes what it goes over and may take another out of `%s` than `%s`, which Godot still gets to and the match no longer has. Take it out after the loop." % [PurrLowerOrder.text(iter.callee.obj), s.name])
	var at := "%s__at%d" % [s.name.trim_prefix("@"), s.line]
	var before := [_gone.duplicate(), _out.size(), _trail.size()]
	var list: Dictionary = _steady(r.n, s, [100]) if by_place else r.n
	var written := {}
	if by_place:
		_effect("reads", r.path + "/[]")
	_scopes.append({})
	var all := _bind("@all", "shared", "", "")   # what is looped over, where it is a copy: a turn of the loop may change it
	all.path = ""
	all.also = [r.path + "/[]"] if not by_place and _changes(elem) and r.cat in ["place", "own"] else _copied(r)
	var over := _bind("@in", "alias", "", "")   # ...and where it is, which one may move
	over.path = r.path if r.cat in ["place", "own"] else ""
	over["loose"] = true
	over["touched"] = 0
	var on := [true]   # (whether every turn of it finds it there)
	_ids += 1
	var turn := _ids
	_twice.rests.push_back({"depth": _scopes.size() - 2, "lines": s.body})
	all["adding"] = r.path + "/[]" if by_place and not values.is_empty() else ""
	all["added"] = false
	if how == "each":
		all["one"] = -1
	_loop(func():
		_scopes.append({})
		on[0] = on[0] and not _gone.has(over.id)
		if by_place:
			var b := _bind(s.name, "alias", elem, slot)
			var key := {"k": "name", "id": at, "line": s.line, "col": s.col}
			b.node = {"k": "index", "obj": list, "index": key, "line": s.line, "col": s.col}
			b.path = r.path + "/[]"
			b.via = r.via
			_reads(b, r.n)
			b.loose = true
			b["list"] = list
			b["turn"] = turn
			if how == "each":
				b["back"] = key
				all.one = b.id
			if _gone.has(all.id):
				_gone[b.id] = _gone[all.id]
			var body := [{"k": "data_alias", "name": s.name, "node": b.node, "line": s.line, "col": s.col}] + _block(s.body)
			written["s"] = {"k": "for", "name": at, "type": "", "iter": _call_of(list, "keys", s) if all.added else list, "body": body, "line": s.line, "col": s.col} if g.size() == 3 \
				else {"k": "for_place", "name": at, "list": list, "body": body, "line": s.line, "col": s.col}
		else:
			var kind := "plain" if _held(elem).is_empty() else ("copy" if not _changes(elem) else ("own" if r.cat == "fresh" else "shared"))
			var b := _bind(s.name, kind, elem, slot)
			if kind == "shared":
				b.path = r.path + "/[]"
				b.also = r.get("also", []).map(func(from): return from + "/[]")
				if _gone.has(all.id):
					_gone[b.id] = _gone[all.id]
				if r.get("whole", false) or r.cat == "place":
					b["list"] = r.get("of", {}) if r.get("whole", false) else r.n
					b["asks"] = r.get("asks", []).map(func(test): return test.duplicate())
					b["turn"] = turn
			elif kind == "plain" and (r.t == "int" or iter.k == "call" and iter.callee.k == "name" and iter.callee.id == "range"):
				b["turn"] = turn   # (a number, another each turn)
			written["s"] = s.merged({"iter": r.n, "type": type, "body": _block(s.body)}, true)
		_scopes.pop_back(), turn, over.id)
	_twice.rests.pop_back()
	_scopes.pop_back()
	if how == "each" and (all.added or not on[0]):
		_err(s, "PGD0125", "What this loop does may put another array where `%s` is, or change which are in it." % PurrLowerOrder.text(iter.callee.obj))
	elif by_place and not on[0]:
		# `for s in rows[0].items:`, whose lines take that row out: Godot goes on over the array it began with
		_gone = before[0]
		_out.resize(before[1])
		_trail.resize(before[2])
		if _would(func(): _for(s, "copy")):
			_for(s, "copy")
			return
		_err(s, "PGD0125", "This loop changes the `%s`s of `%s`, and its lines may put another there, which the match would go on with. Do that after the loop." % [_shown(elem), PurrLowerOrder.text(iter)])
	elif not on[0]:
		written.s["keeps"] = PurrLowerOrder.text(iter)
	_out.append(written.s)


func _return(s: Dictionary) -> void:
	_done = true
	if s.value == null:
		_twice.ends({})
		_out.append(s if not _init_fn else s.merged({"value": {"k": "name", "id": "self__", "line": s.line, "col": s.col}}, true))
		return
	var r := _rw(s.value)
	_twice.ends({} if _hands_over(r) else r)
	if _held(_ret).is_empty():
		_out.append(s.merged({"value": r.n}, true))
		return
	if types.has(_ret) and (r.cat == "null" or r.none):
		_fact("null:" + _key)
	if _changes(_ret) and r.cat in ["place", "shared", "picked"] and not _hands_over(r):
		_err(s, "PGD0124", "This returns a `%s` that stays where it is, and the caller would get a copy. Return where it is (its index or key, `-1` for none), and use `slots[at]` there." % _shown(_ret))
		_out.append(s)
		return
	_out.append(s.merged({"value": _stored(r, s.value, _facts.has("null:" + _key))}, true))


# Whether lines look for this very object: `slots.erase(s)`, `slots.find(s)`
static func _sought(node: Variant, name: String) -> bool:
	if node is Array:
		return node.any(func(one): return _sought(one, name))
	if not node is Dictionary:
		return false
	if node.get("k", "") == "call" and node.callee.k == "attr" and node.callee.name in ["erase", "find", "has"] and node.args.size() == 1 and node.args[0].k == "name" and node.args[0].id == name:
		return true
	return node.values().any(func(one): return (one is Array or one is Dictionary) and _sought(one, name))


# ---------------------------------------------------------------------------
# Objects handed over

# `r` where a value that may (`null`) or may not be null goes
func _fits(r: Dictionary, at: Dictionary, nullable: bool) -> Dictionary:
	if r.none and not nullable:
		return {"k": "data_some", "e": r.n, "type": r.t, "line": at.line, "col": at.col}
	return r.n


# Whether `r` is a parameter as it was handed, which the function may keep: its caller gives it up
func _hands_over(r: Dictionary) -> bool:
	return r.path.begins_with("#") and not "/" in r.path


# `r` put where it stays. One object is in one place: it's made here, or handed over, and its name isn't used after
func _stored(r: Dictionary, at: Dictionary, nullable: bool) -> Dictionary:
	if r.cat == "null":
		return {"k": "null", "line": at.line, "col": at.col}
	if _changes(r.t):
		if r.cat in ["place", "param"] and _hands_over(r):
			_fact("own:%s%s" % [_key, r.path])
		elif r.cat in ["place", "shared", "picked"]:
			var wrong := _both(r)
			if r.cat == "picked" or not _twice.put(r, at, wrong):
				_err(at, "PGD0124", wrong)
		elif r.cat == "own":
			_twice.moved(r, _into)
		if r.has("bind") and r.bind.kind != "shared":
			_drop(r.path, at.line, "stored")
			_gone[r.bind.id] = {"line": at.line, "why": "stored", "at": _into.get("at", ""), "tests": _twice.around(),
				"to": [_into.to] if _into.get("to", "") != "" and (types.has(r.t) or _into.op == "=") else []}
	return _fits(r, at, nullable)


# What is wrong with keeping `r` in a second place
func _both(r: Dictionary) -> String:
	if r.has("said"):
		return r.said
	var one := _shown(r.t)
	if r.get("bind", {}).has("first"):
		return "`%s` may be a copy of the `%s` that is kept already. %s" % [r.bind.name, one, r.bind.first]
	if types.has(r.t):
		return "This puts one `%s` in two places. In Godot both are one object, and the match would keep two that differ once one changes. Take it out first (`slots.pop_at(i)`), make another with `%s.new()`, or keep its index." % [one, one]
	if r.cat == "shared":
		return "This keeps a second array of the same `%s`s. In Godot both hold the same objects, and the match would keep copies that differ once one changes. Keep their numbers, in an `Array[int]`, and use `slots[number]`." % _shown(_held(r.t)[0])
	return "This gives two names to one `%s`, and the match would keep two that differ once one changes. Move its elements over one by one (`to.append(from.pop_back())`), or keep to one." % one


# ---------------------------------------------------------------------------
# Objects that leave the place they are in

# `slots.remove_at(i)`, `held = null`: an object a local names leaves its place, and the local is all that has it from
# here on. It is copied out on the line before. `on`: the array's place, for a call that takes some out. `named`: the
# local that names the one taken out, where that is known (`slots.erase(s)`)
func _take_out(on: Dictionary, s: Dictionary, call: bool, named := {}) -> void:
	var name: String = s.callee.name if call else "="
	var all := name in ["=", "clear"]
	var found := []
	for scope in _scopes:
		for b in scope.values():
			if b.kind != "alias" or _gone.has(b.id) or b.loose and not is_same(b, named) or b.touched == _at_line or not _rest.any(func(line): return PurrLowerOrder.names_in(line).has(b.name)):
				continue
			if is_same(b, named):
				found.push_front(b)
			elif not named.is_empty():
				continue
			elif name == "=" and _alike(b.of, on):
				all = false
				found.push_front(b)
			elif name in ["=", "clear"] and _inside(b.of, on) or _taken_by(b.of, on, name, s.get("args", [])):
				found.append(b)
	if found.is_empty() or all and found.size() > 1:   # (two of them may be one object)
		return
	var b: Dictionary = found[0]
	var out := {"k": "var", "name": "%s__out%d" % [b.name, s.line], "type": b.type + ("?" if b.none else ""), "value": b.node, "line": s.line, "col": s.col}
	_out.append(out)
	# (Put somewhere else before this line, it is a copy of that one)
	var kept := _twice.all().values().filter(func(d): return _meets(d.place, b.path))
	if kept.is_empty():
		_taken(b.path, s.line)
	_gone[b.id] = {"line": s.line, "why": "moved"}
	var own := _bind(b.name, "own" if kept.is_empty() else "shared", b.type, b.slot)
	own.none = b.none
	own["as"] = out.name
	if not kept.is_empty():
		own.path = kept[0].to
		own["also"] = kept.slice(1).map(func(d): return d.to)
		own["of"] = {}
		own["loose"] = true
		own["first"] = "Change it before line %d, which puts it somewhere else, or where it is now%s." % [kept[0].at.line, ": `%s`" % kept[0].name if kept[0].name != "" else ""]


# `slots = slots.filter(func(x): return x.id != id)`, where `s` is the one of `slots` found by `x.id == id`
func _take_out_asked(on: Dictionary, s: Dictionary, asks: Array) -> void:
	for scope in _scopes:
		for b in scope.values():
			if b.kind == "alias" and not b.loose and b.get("of", {}).get("k", "") == "index" and _alike(b.of.obj, on) and PurrLowerTwice.opposite(b.asks, asks):
				_take_out(on, s, false, b)
				return


# The local that names an element of the array `on`, by which `slots.erase(s)` and `slots.find(s)` say which one: {} for any other
func _element_named(e: Dictionary, on: Dictionary) -> Dictionary:
	var b := _look(e.id) if e.k == "name" else {}
	if b.is_empty() or b.kind != "alias" or _gone.has(b.id) or b.node.k != "index":
		return {}
	var of: Dictionary = b.get("list", {}) if b.has("list") else b.of.obj
	return b if _alike(of, on) and (not b.loose or _is_field(on)) else {}


# Whether a place is reached with no index on the way
static func _is_field(e: Dictionary) -> bool:
	while e.k == "attr":
		e = e.obj
	return e.k == "name"


# Whether `name(args)` on the array or dictionary `on` takes out the element at `of`
func _taken_by(of: Dictionary, on: Dictionary, name: String, args: Array) -> bool:
	if not of.k in ["index", "data_get"] or not _alike(of.obj, on):
		return false
	var at := _number(of.index, on)
	match name:
		"pop_front":
			return at == "0"
		"pop_back":
			return at == "end-1"
		"remove_at", "pop_at", "erase":
			return at != "" and args.size() == 1 and at == _number(args[0], on)
	return false


# An index as text, the same for the same element: `slots[-1]` and `slots[slots.size() - 1]` are `end-1`. "" for one that
# may be another number the next time it is worked out
func _number(e: Dictionary, on: Dictionary) -> String:
	match e.k:
		"paren":
			return _number(e.e, on)
		"num":
			return "end" + e.text if e.text.begins_with("-") else e.text
		"str":
			return "\"%s\"" % e.text
		"name":
			return e.id
		"attr":
			var of: Dictionary = e.obj.e if e.obj.k == "data_some" else e.obj
			if of.k != "name":
				return ""
			return "%s.%s" % [of.id, e.name] if of.id == "self" or _is_held(of.id) else ""
		"unary":
			return "end-" + e.e.text if e.op == "-" and e.e.k == "num" else ""
		"call":
			if e.callee.k == "name" and e.callee.id in ["Vector2i", "Vector3i"]:
				var parts: Array = e.args.map(func(part): return _number(part, on))
				return "" if parts.has("") else "%s(%s)" % [e.callee.id, ",".join(parts)]
			return "end" if e.callee.k == "attr" and e.callee.name == "size" and _alike(e.callee.obj, on) else ""
		"binary":
			var l := _number(e.l, on)
			var r := _number(e.r, on)
			return "" if l == "" or r == "" or not e.op in ["+", "-", "*"] else l + e.op + r
	return ""


# Whether the name `id` is a data object or a vector, whose fields change only where a line here says so: a node's may anywhere
func _is_held(id: String) -> bool:
	var type: String = _look(id).get("type", "")
	if type == "":
		for c in _chain(_cls):
			for f in _scripts[c].fields:
				if f.name == id:
					type = f.type
	return types.has(type) or type.begins_with("Vector")


# What the indexes on the way to a place read, by which it's known to be the same one later; `ending`, how many there are
func _reads(b: Dictionary, of: Dictionary) -> void:
	b["reads"] = []
	b["ending"] = false
	b["loose"] = false
	b["touched"] = 0
	while of.get("k", "") in ["attr", "index", "data_get", "data_some"]:
		if of.k in ["index", "data_get"]:
			var number := _number(of.index, of.obj)
			b.loose = b.loose or number == ""
			b.ending = b.ending or number.contains("end")
			for name: String in PurrLowerOrder.names_in(of.index):
				var local := _look(name)
				b.reads.append_array([local.path] if not local.is_empty() else _chain(_cls).map(func(c): return "%s.%s" % [c, name]))
		of = of.e if of.k == "data_some" else of.obj


# Whether two expressions are written the same
static func _alike(a: Variant, b: Variant) -> bool:
	if a is Dictionary and b is Dictionary:
		return a.size() - int(a.has("named")) == b.size() - int(b.has("named")) and a.keys().all(func(key): return key in ["line", "col", "named"] or b.has(key) and _alike(a[key], b[key]))
	if a is Array and b is Array:
		return a.size() == b.size() and range(a.size()).all(func(i): return _alike(a[i], b[i]))
	return typeof(a) == typeof(b) and a == b


static func _bare(e: Dictionary) -> Dictionary:
	while e.k == "paren":
		e = e.e
	return e


# The test that is true where `e` is not
static func _not(e: Dictionary) -> Dictionary:
	const OTHER := {"==": "!=", "!=": "==", "<": ">=", ">=": "<", ">": "<=", "<=": ">"}
	e = _bare(e)
	if e.k == "unary" and e.op in ["not", "!"]:
		return _bare(e.e)
	return e.merged({"op": OTHER[e.op]}, true) if e.k == "binary" and OTHER.has(e.op) else {}


# Whether the place `e` is in what is at `on`
static func _inside(e: Dictionary, on: Dictionary) -> bool:
	while e.get("k", "") in ["attr", "index", "data_get", "data_some"]:
		e = e.e if e.k == "data_some" else e.obj
		if _alike(e, on):
			return true
	return false


# `buffs = buffs.filter(...)`: an array of its own elements in its place, each of them where it was
func _of_itself(v: Dictionary, on: Dictionary) -> bool:
	return v.cat == "shared" and v.get("whole", false) and v.also.is_empty() and _changes(v.t) and not v.get("of", {}).is_empty() and _alike(v.of, on)


func _kept(v: Dictionary, s: Dictionary) -> Dictionary:
	if v.has("bind"):
		_gone[v.bind.id] = {"line": s.line, "why": "stored"}
	return v.n


# Whether working `e` out runs none of the game's functions
static func _calm(e: Variant) -> bool:
	if e is Array:
		return e.all(_calm)
	if not e is Dictionary:
		return true
	if e.get("k", "") == "call" and not (e.callee.k == "attr" and e.callee.name in ["new", "size"]) or e.get("k", "") in ["await", "lambda"]:
		return false
	return e.values().all(_calm)


# ---------------------------------------------------------------------------
# Expressions: {n: it written again, t: its type, "" where that isn't known, null: whether it may be null, cat, path, via}
# `cat`: `place`, `own` and the others of _bind; `fresh`, made here; `null`; `picked`, one of several

func _r(n: Dictionary, t := "", cat := "", path := "", via := []) -> Dictionary:
	return {"n": n, "t": t, "cat": cat, "path": path, "via": via, "none": false, "slot": "", "popped": false, "also": []}


# What a place is, asked without saying anything
func _quiet(e: Dictionary) -> Dictionary:
	_mute += 1
	var kept := _gone.duplicate()
	var r := _rw(e)
	_gone = kept
	_mute -= 1
	return r


func _rw(e: Dictionary, target := false) -> Dictionary:
	match e.k:
		"null":
			return _r(e, "", "null")
		"paren":
			var r := _rw(e.e)
			if _held(r.t).is_empty():
				r.n = e.merged({"e": r.n}, true)
			return r
		"unary":
			if e.op in ["!", "not"]:
				return _r(e.merged({"e": _truth(e.e)}, true), "bool")
			var r := _rw(e.e)
			return _r(e.merged({"e": r.n}, true), r.t)
		"binary":
			return _binary(e)
		"ternary":
			return _ternary(e)
		"name":
			return _name(e)
		"attr":
			return _attr(e)
		"index":
			return _index(e)
		"call":
			return _call(e)
		"array":
			var items := []
			var t := ""
			for item in e.items:
				var r := _rw(item)
				if _held(r.t).is_empty() and not (r.cat == "null" and t != ""):
					items.append(r.n)
					continue
				t = r.t
				items.append(_element(r, item))
			return _r(e.merged({"items": items}, true), "Array[%s]" % t if t != "" else "", "fresh")
		"dictionary":
			var pairs := []
			var t := ["", ""]
			for pair in e.pairs:
				var k := _rw(pair[0])
				var r := _rw(pair[1])
				if not _held(r.t).is_empty():
					t = [k.t if k.t != "" else "int", r.t]
				pairs.append([k.n, _element(r, pair[1]) if not _held(r.t).is_empty() else r.n])
			return _r(e.merged({"pairs": pairs}, true), "Dictionary[%s, %s]" % t if t[1] != "" else "", "fresh")
		"lambda":
			if not e.has("value"):
				if _data != "":
					_err(e, "PGD0123", "A data class's function can't show anything: it has no node. Show it from the script's own function.")
				return _r(e)
			return _r(_lambda(e, []))
		"await":
			return _r(e.merged({"e": _rw(e.e).n}, true))
		"num":
			return _r(e, "float" if e.is_float else "int")
		"str":
			return _r(e, "String")
		"bool":
			return _r(e, "bool")
	return _r(e)


# An object as an element of an array or a dictionary, which holds no null
func _element(r: Dictionary, at: Dictionary) -> Dictionary:
	if r.cat == "null":
		_err(at, "PGD0124", "An element can't be null in the match. Leave it out, or keep a `var used := false` in the class.")
	return _stored(r, at, false)


# A function given as a value, `func(s): return s.item == 3`, handed elements of the types `given`
func _lambda(e: Dictionary, given: Array, path := "") -> Dictionary:
	if e.k != "lambda" or not e.has("value"):
		return _rw(e).n
	_scopes.append({})
	for i in e.params.size():
		var t := _canon(e.params[i].type, _cls)
		if t == "" and i < given.size():
			t = given[i]
		var b := _bind(e.params[i].name, "plain" if _held(t).is_empty() else ("shared" if _changes(t) else "copy"), t, "")
		if path != "":
			b.path = path
	var value := _rw(e.value)
	_scopes.pop_back()
	return e.merged({"value": value.n}, true)


# A condition: an object is true where there is one
func _truth(e: Dictionary) -> Dictionary:
	var r := _rw(e)
	if not types.has(r.t):
		return r.n
	return _is_there(r, e, true)


func _is_there(r: Dictionary, at: Dictionary, there: bool) -> Dictionary:
	if r.cat in ["place", "own", "copy", "shared"] and r.has("bind") and r.bind.kind in ["param", "own", "copy", "shared"]:
		if r.popped:
			_err(at, "PGD0126", "`%s` came out of an array, which gives null where the array is empty. Ask first: `if not slots.is_empty():`." % r.bind.name)
		elif "#" in r.bind.slot:
			_fact("null:" + r.bind.slot)
	if not r.none:
		return {"k": "bool", "value": there, "line": at.line, "col": at.col}
	return {"k": "data_there", "e": r.n, "there": there, "line": at.line, "col": at.col}


func _binary(e: Dictionary) -> Dictionary:
	if e.op in ["and", "or", "&&", "||"]:
		return _r(e.merged({"l": _truth(e.l), "r": _truth(e.r)}, true), "bool")
	var l := _rw(e.l)
	if e.op == "as":
		if types.has(l.t):
			return l
		return _r(e.merged({"l": l.n}, true), e.r.id if e.r.k == "name" else "", "place", l.path, l.via)
	if e.op == "is":
		return _r(e.merged({"l": l.n}, true), "bool")
	var r := _rw(e.r)
	if e.op in ["==", "!="]:
		if l.cat == "null" and types.has(r.t) or r.cat == "null" and types.has(l.t):
			return _r(_is_there(r if l.cat == "null" else l, e, e.op == "!="), "bool")
		if not _held(l.t).is_empty() and not _held(r.t).is_empty():
			_err(e, "PGD0126", "This asks whether two names are one `%s`, and the match keeps values, which don't say. Compare what tells them apart: an `id` of their own, or their indexes." % _shown(l.t))
	elif e.op == "in" and not _held(l.t).is_empty():
		_err(e, "PGD0126", "`in` looks for this very `%s`, and the match keeps values, which don't say which is which. Look for what tells it apart: `slots.any(func(s): return s.id == id)`." % _shown(l.t))
	var t: String = "bool" if e.op in ["==", "!=", "<", ">", "<=", ">=", "in"] else ("float" if "float" in [l.t, r.t] else l.t)
	var both := _r(e.merged({"l": l.n, "r": r.n}, true), t)
	if e.op == "+" and not (_held(l.t).is_empty() and _held(r.t).is_empty()):
		_joined(both, l, r)
	return both


# `a + b` is a new array of the very objects `a` and `b` have, as `a.duplicate()` is
func _joined(both: Dictionary, l: Dictionary, r: Dictionary) -> void:
	both.t = r.t if _held(l.t).is_empty() else l.t
	var kept := [l, r].filter(func(side): return side.cat != "fresh")
	var from := []
	for side in kept:
		from.append_array([side.path] + side.also)
	from = from.filter(func(path): return path != "")
	for path in from:
		_effect("reads", path + "/[]")
	both.cat = "copy" if not _changes(both.t) else ("fresh" if kept.is_empty() else "shared")
	both.path = "" if from.is_empty() else from[0]
	both.also = from.slice(1)
	both.whole = true
	if kept.size() == 2 and kept.all(func(side): return side.cat == "shared" and side.get("whole", false) and side.also.is_empty() and not side.get("of", {}).is_empty()) \
			and _alike(l.of, r.of) and PurrLowerTwice.opposite(l.get("asks", []), r.get("asks", [])):
		both.also = []   # `slots.filter(a) + slots.filter(not a)`: each of them once
		both.of = l.of
	if kept.size() == 1:
		both.of = kept[0].get("of", {}) if kept[0].cat == "shared" else kept[0].n


func _ternary(e: Dictionary) -> Dictionary:
	var c := _truth(e.cond)
	var a := _rw(e.a)
	var b := _rw(e.b)
	var t: String = a.t if a.t != "" else b.t
	if _held(t).is_empty():
		return _r(e.merged({"cond": c, "a": a.n, "b": b.n}, true), t)
	var none: bool = types.has(t) and (a.none or b.none or a.cat == "null" or b.cat == "null")
	var cat := "copy"
	if _changes(t):
		cat = "fresh" if a.cat in ["fresh", "null"] and b.cat in ["fresh", "null"] else "picked"
	var r := _r(e.merged({"cond": c, "a": _fits(a, e.a, none), "b": _fits(b, e.b, none), "data": t + ("?" if none else "")}, true), t, cat)
	r.none = none
	if cat == "picked":
		r.also = _from(a) + _from(b)
	return r


func _name(e: Dictionary) -> Dictionary:
	var b := _look(e.id)
	if not b.is_empty():
		if _gone.has(b.id) and PurrLowerTwice.opposite(_gone[b.id].get("tests", []), _twice.around()):
			_gone.erase(b.id)   # (put somewhere by a test whose answer was the other here)
		if _gone.has(b.id):
			var at: Dictionary = _gone[b.id]
			var put := "`%s` was put somewhere else on line %d, and the match keeps that one. Change it before that line, or name it where it is now%s." % [e.id, at.line, ": `%s`" % at.at if at.get("at", "") != "" else ""]
			if not at.get("to", []).is_empty():   # read as it is where it was put
				var r := _r(e.merged({"id": b.get("as", e.id)}, true), b.type, "shared", at.to[0])
				r.also = at.to.slice(1)
				r.none = _is_null(b)
				r["said"] = put
				return r
			if b.kind == "shared" or b.kind == "param":
				_err(e, "PGD0125", "`%s` is a copy, and line %d %s, which Godot would show here too. Use `%s` before that line, or find it again after." % [e.id, at.line, "may change what it was copied from" if at.why == "changed" else "puts what it was copied from where it can be changed", e.id])
			elif at.why == "stored":
				_err(e, "PGD0124", put)
			else:
				_err(e, "PGD0125", "`%s` names a place that may hold another one since line %d. Use it before that line, or name it again after." % [e.id, at.line])
		if b.kind == "alias":
			var r := _r(b.node.duplicate(true), b.type, "place", b.path, b.via)
			r.none = b.none
			r["named"] = b
			if b.has("turn"):
				r["loop"] = b
			return r
		if b.has("names"):
			if _gone.has(-b.id):
				b.line["lost"] = _gone[-b.id].line   # (used after its object left, or another took its place)
				return _r(e, b.type)
			var its := _r(e, b.type, "place", b.names.path, b.names.via)
			its["renamed"] = true
			return its
		var cat: String = {"own": "own", "copy": "copy", "shared": "shared", "param": "place"}.get(b.kind, "")
		if b.kind == "param" and _facts.has("own:" + b.slot):
			cat = "own"
		var r := _r(e.merged({"id": b.get("as", e.id if e.id != "self" else "self__")}, true), b.type, cat, b.path, b.via)
		r.none = _is_null(b)
		if b.kind == "shared":
			r.also = b.get("also", [])
			r.whole = b.get("whole", false)
			r.of = b.of if b.has("of") and not b.loose else {}
			r["asks"] = b.get("asks", [])
			if b.has("turn"):
				r["loop"] = b
		r.popped = b.popped
		r["bind"] = b
		return r
	if _data != "" and types[_data].fields.has(e.id):
		return _attr({"k": "attr", "obj": {"k": "name", "id": "self", "line": e.line, "col": e.col}, "name": e.id, "line": e.line, "col": e.col})
	if e.id == "self":
		return _r(e, _cls, "", "")
	return _field(e, _cls, e.id)


# A field or a static variable of the class `cls`, read as `e`
func _field(e: Dictionary, cls: String, name: String) -> Dictionary:
	for c in _chain(cls):
		for f in _scripts[c].fields + _scripts[c].get("statics", []):
			if f.name == name:
				var r := _r(e, f.get("of", f.type), "place", "%s.%s" % [c, name])
				r.slot = "field:%s.%s" % [c, name]
				r.none = types.has(r.t) and _facts.has("null:" + r.slot)
				return r
	return _r(e)


func _attr(e: Dictionary) -> Dictionary:
	if e.obj.k == "name" and _look(e.obj.id).is_empty():
		if e.obj.id == "self":
			return _field(e, _cls, e.name)
		if _scripts.has(e.obj.id):
			return _field(e, e.obj.id, e.name)
	var o := _rw(e.obj)
	if types.has(o.t):
		var f: Dictionary = types[o.t].fields.get(e.name, {})
		if f.is_empty():
			_err(e, "PGD0123", "`%s` has no field `%s`. Declare it in the class: `var %s := 0`." % [types[o.t].name, e.name, e.name])
			return _r(e)
		var r := _r(e.merged({"obj": _fits(o, e, false)}, true), f.get("of", f.type), "place" if o.cat == "own" else o.cat, "%s/.%s" % [o.path, e.name] if o.path != "" else "", o.via + [o.t])
		r.also = o.also.map(func(from): return "%s/.%s" % [from, e.name])
		if o.has("loop"):
			r["loop"] = o.loop
		if o.has("said"):
			r["said"] = o.said
		r.slot = "data:%s.%s" % [o.t, e.name]
		r.none = types.has(r.t) and _facts.has("null:" + r.slot)
		if o.cat == "place":
			_effect("reads", r.path)
		return r
	if _scripts.has(o.t):
		return _field(e.merged({"obj": o.n}, true), o.t, e.name)
	var part := _r(e.merged({"obj": o.n}, true), "", o.cat if o.cat in ["shared", "picked"] else "", o.path, o.via)   # (`low.at.x`, whose `low` may be a copy)
	if o.has("said"):
		part["said"] = o.said
	return part


func _index(e: Dictionary) -> Dictionary:
	var o := _rw(e.obj)
	var i := _rw(e.index)
	var g := PurrLower.parse_generic(o.t)
	var r := _at(e.merged({"obj": o.n, "index": i.n}, true), o, i.n, g[-1] if not g.is_empty() else "")
	var number := _look(e.index.id) if e.index.k == "name" else {}
	if number.has("turn"):   # (`slots[i]`, of a loop over the numbers)
		r["loop"] = number
	if not number.get("asks", []).is_empty() and number.has("finds") and _alike(number.finds, o.n) and _twice.is_index(e.index):
		r["asks"] = number.asks   # (`slots[at]`, where `at` is what `slots.find_custom(...)` gave)
	return r


# The element `n` of `o`, at `index`
func _at(n: Dictionary, o: Dictionary, index: Dictionary, t: String) -> Dictionary:
	var which := "[]"
	if o.cat != "shared" and (index.k == "str" or (index.k == "num" and not index.text.begins_with("-"))):
		which = "[%s]" % index.text.replace("/", "|")
	var r := _r(n, t, "place" if o.cat == "own" else o.cat, "%s/%s" % [o.path, which] if o.path != "" else "", o.via)
	r.also = o.also.map(func(from): return from + "/[]")
	if o.has("loop"):
		r["loop"] = o.loop
	if o.has("said"):
		r["said"] = o.said
	if o.has("renamed"):
		r["renamed"] = true
	if o.cat == "place" and not _held(t).is_empty():
		_effect("reads", r.path)
	return r


# ---------------------------------------------------------------------------
# Calls

func _call(e: Dictionary) -> Dictionary:
	var callee: Dictionary = e.callee
	if callee.k == "attr" and callee.name == "new":
		var type := _named(callee.obj)
		if type != "":
			var init: Dictionary = types[type].funcs.get("new", {})
			if init.is_empty():
				if not e.args.is_empty():
					_err(e, "PGD0022", "`%s.new` takes no arguments: the class has no `_init`. Write one (`func _init(item: int) -> void:`), or set the fields after." % types[type].name)
				return _r({"k": "data_make", "type": type, "fields": [], "line": e.line, "col": e.col}, type, "fresh")
			return _handed(e, type, init, [], e.args)
	if callee.k == "attr":
		var of := _named(callee.obj)
		if of != "":
			return _of_class(e, of, callee.name, [], true)
	if callee.k == "name":
		if _data != "" and _look(callee.id).is_empty() and types[_data].funcs.has(callee.id):
			var own: Dictionary = types[_data].funcs[callee.id]
			return _of_class(e, _data, callee.id, [_name({"k": "name", "id": "self", "line": e.line, "col": e.col})] if own.method else [], not own.method)
		var found := _functions(_cls, callee.id)
		if not found.is_empty():
			return _given(e, callee, found, [], e.args)
		return _builtin(e, callee)
	if callee.k != "attr":
		return _builtin(e, _rw(callee).n)
	if callee.obj.k == "name" and _look(callee.obj.id).is_empty():
		if callee.obj.id == "Simulated" and callee.name == "find_all" and e.args.size() == 1 and e.args[0].k == "name":
			return _r(e, "Array[%s]" % e.args[0].id)
		if callee.obj.id in ["self", "super"] or _scripts.has(callee.obj.id):
			var of: String = callee.obj.id if _scripts.has(callee.obj.id) else _cls
			if _data != "" and callee.obj.id == "self":
				of = ""
			var found := _functions(of, callee.name) if of != "" else []
			if not found.is_empty():
				return _given(e, callee, found, [], e.args)
	var o := _rw(callee.obj)
	if types.has(o.t):
		return _of_class(e, o.t, callee.name, [o], false)
	if o.t.begins_with("Array[") or o.t.begins_with("Dictionary["):
		return _of_list(e, o)
	if _scripts.has(o.t):
		var found := _functions(o.t, callee.name)
		if not found.is_empty():
			return _given(e, callee.merged({"obj": o.n}, true), found, [], e.args)
	if o.path != "" and PurrLower.PACKED_ARRAYS.has(o.t) and callee.name in PurrLower.MUTATING_METHODS:
		_written(o, e, true)
	return _builtin(e, callee.merged({"obj": o.n}, true))


# Every function a call of `name` on a node of `cls` may run: its class's or the nearest it inherits, then its children's
func _functions(cls: String, name: String) -> Array:
	var out := []
	for c in _chain(cls):
		for f in _scripts[c].funcs:
			if f.name == name and out.is_empty():
				out.append([c, f])
	if not out.is_empty():
		for c in _scripts:
			if c != cls and cls in _chain(c):
				for f in _scripts[c].funcs:
					if f.name == name:
						out.append([c, f])
	return out


# A call of Godot's or of a node's: what it's handed is plain
func _builtin(e: Dictionary, callee: Dictionary) -> Dictionary:
	var args := []
	var name: String = callee.id if callee.k == "name" else callee.get("name", "")
	for a in e.args:
		var r := _rw(a)
		if types.has(r.t) and name == "is_instance_valid":
			return _r(_is_there(r, a, true), "bool")
		if not _held(r.t).is_empty():
			var one: String = types[_held(r.t)[0]].name
			_err(a, "PGD0123", "`%s` can't take a `%s`. Hand it what it needs of it, such as `%s`." % [name, _shown(r.t), "slot.count" if types[_held(r.t)[0]].fields.is_empty() else "%s.%s" % [one.to_snake_case(), types[_held(r.t)[0]].fields.keys()[0]]])
		args.append(r.n)
	return _r(e.merged({"callee": callee, "args": args}, true))


# `slot.take(1)`, or `Slot.tool(3)`: a function of the data class `type`, on `on` ([] for a static one)
func _of_class(e: Dictionary, type: String, name: String, on: Array, by_class: bool) -> Dictionary:
	var f: Dictionary = types[type].funcs.get(name, {})
	if f.is_empty():
		_err(e, "PGD0123", "`%s` has no function `%s`. Write it in the class: `func %s() -> void:`." % [types[type].name, name, name])
		return _r(e)
	if by_class and f.method:
		_err(e, "PGD0123", "`%s` is called on a `%s`, not on the class: `slot.%s()`." % [name, types[type].name, name])
		return _r(e)
	return _handed(e, type, f, on if f.method else [], e.args)


func _handed(e: Dictionary, type: String, f: Dictionary, on: Array, args: Array) -> Dictionary:
	var least: int = f.params.filter(func(p): return not p.has("default")).size() - on.size()
	var most: int = f.params.size() - on.size()
	if args.size() < least or args.size() > most:
		_err(e, "PGD0022", "`%s` takes %s." % [types[type].name + ".new" if f.get("init", false) else f.shown,
			"%d argument%s" % [most, "" if most == 1 else "s"] if least == most else "%d to %d arguments" % [least, most]])
		return _r(e)
	var owner: String = types[type].owner
	var callee := {"k": "name", "id": f.name, "line": e.line, "col": e.col}
	if not owner in _chain(_cls):
		callee = {"k": "attr", "obj": {"k": "name", "id": owner, "line": e.line, "col": e.col}, "name": f.name, "line": e.line, "col": e.col}
	return _given(e, callee, [[owner, f]], on, args)


# A call of the game's functions `found`, the first of them for its types, with the objects it's handed
func _given(e: Dictionary, callee: Dictionary, found: Array, on: Array, args: Array) -> Dictionary:
	var f: Dictionary = found[0][1]
	var key := "%s.%s" % [found[0][0], f.name]
	var keys := found.map(func(one): return "%s.%s" % [one[0], one[1].name])
	var rs := on.duplicate()
	var ats := []
	var since := []   # what `_trail` had once each was worked out
	for i in on.size():
		ats.append(e.callee.obj if e.callee.k == "attr" else e)
		since.append(_trail.size())
	var handed := []   # the copies among them: what is worked out after one may change it
	for a in args:
		rs.append(_rw(a))
		ats.append(a)
		since.append(_trail.size())
		if rs.back().cat in ["shared", "picked"] and _changes(rs.back().t):
			var b := _bind("@handed%d" % ats.size(), "shared", "", "")
			b.path = ""
			b.also = _copied(rs.back())
			handed.append([b, a])
	for one in handed:
		_scopes.back().erase(one[0].name)
		if _gone.has(one[0].id):
			_err(one[1], "PGD0125", "This is a copy, and what is worked out after it on this line changes one it was copied from, which Godot would show in it too. Do that on a line before.")
	_into = {"op": "call"}
	var nodes := []
	var parts := {}   # {the number of an array it's handed: _part_of}
	var pairs := []   # ...and of one it's handed twice, `two(cards, cards)`: {array: the later one's, object: the first's, fields: []}
	for i in rs.size():
		var r: Dictionary = rs[i]
		var p: Dictionary = f.params[i] if i < f.params.size() else {}
		if not p.has("of"):
			if PurrLower.by_reference(p.get("type", "")):
				var whole := _part_of(rs, i, key) if since.back() == since[0] else {}
				if not whole.is_empty():
					parts[i] = whole
				if since.back() == since[0] and _twins(rs, i).any(func(j: int) -> bool: return j < i):
					pairs.append({"array": i, "object": _twins(rs, i)[0], "fields": []})
				_find_twice(keys, i, rs, whole)
				_check_renamed(found, keys, i, rs, ats[i], whole)
			if not r.via.is_empty() and PurrLower.by_reference(p.get("type", "")) and (lower.written_params(found[0][0], f.name).has(i) or range(keys.size()).any(func(n): return _fills(keys[n], found[n][1], i))):
				_written(r, ats[i], true)   # (`add(slot.tags)`: an array of numbers, in an object)
			nodes.append(r.n)
			continue
		var slot := "%s#%d" % [key, i]
		if r.cat == "null" and types.has(p.of):
			for k in keys:
				_fact("null:%s#%d" % [k, i])
		var nullable: bool = types.has(p.of) and _facts.has("null:" + slot)
		if keys.any(func(k): return _facts.has("own:%s#%d" % [k, i])):
			nodes.append(_stored(r, ats[i], nullable))
			continue
		var writes: bool = keys.any(func(k): return _touches(k, "writes", "#%d" % i))
		if since.back() > since[i]:
			_check_order(r, ats, since, i, writes, i < on.size())
		if writes and r.cat in ["shared", "picked"]:
			_err(ats[i], "PGD0124", r.said if r.has("said") else "`%s` changes the `%s` it's handed, and this one is a copy. %s" % [f.get("shown", f.name), _shown(r.t),
				rs[i].bind.first if r.get("bind", {}).has("first") else "Hand it the element itself: `%s(slots[i])`." % f.get("shown", f.name)])
		for from: String in _copied(r) if _changes(r.t) else []:
			for k in keys:
				if not from[0] in "@#":
					_copy_of("%s#%d" % [k, i], from)
				for j in rs.size():
					if j != i and rs[j].path != "" and _meets(rs[j].path, from):
						_copy_of("%s#%d" % [k, i], "#%d" % j)
		nodes.append(_fits(r, ats[i], nullable))
	_check_reach(found, keys, rs, ats, parts, since.is_empty() or since.back() == since[0])
	for k in keys:
		var does: Dictionary = _effects.get(k, {})
		for kind in does:
			for path in does[kind].keys():
				var here := _from_here(path, rs)
				if kind == "moves":
					_twice.gone(here)
					_moved(here, e.line)
				elif kind == "takes":
					_twice.gone(here)
					_taken(here, e.line)
				elif kind == "writes":
					_effect(kind, here)
					_twice.turn = rs[path.get_slice("/", 0).substr(1).to_int()].get("loop", {}).get("turn", 0) if path.begins_with("#") and here != "" else 0
					_changed(here, e.line)
					_twice.turn = 0
				else:
					_effect(kind, here)
	var how := {"callee": callee, "args": nodes}.merged({} if on.is_empty() else {"on": true}).merged({} if parts.is_empty() and pairs.is_empty() else {"parts": parts.values() + pairs})
	var r := _r(e.merged(how, true), f.get("of", f.ret), "fresh")
	if not _changes(r.t):
		r.cat = "copy" if not _held(r.t).is_empty() else ""
	r.none = types.has(r.t) and _facts.has("null:" + key)
	return r


# `bag[0].hit(spend())`, `add(bag[0], spend())`, where what is worked out after the object `r` changes it, or what is at
# its place. Godot has the object itself, looked up last for the one a function is called on; the match works a line out
# in an order of its own
func _check_order(r: Dictionary, ats: Array, since: Array, i: int, writes: bool, called_on: bool) -> void:
	if r.path == "" or not r.cat in ["place", "own"] or not _changes(r.t):
		return
	var at: Dictionary = ats[i]
	var named: bool = at.k == "name" and _look(at.id).get("kind", "") == "alias"
	if writes and not named and not r.path.contains("["):
		return   # changed where it is, once the rest is worked out
	var index := {}
	if called_on and not named:
		_reads(index, at)
	for j in range(i + 1, ats.size()):
		for one in _trail.slice(since[j - 1], since[j]):
			if one[1] and (writes or called_on and not named) and _covers(one[0], r.path) \
					or not one[1] and (not writes and _covers(r.path, one[0]) and one[0].count("/") > r.path.count("/") or index.get("reads", []).any(func(read): return _meets(one[0], read))):
				_out_of_order(ats[j], one[0])
				return


# `bag[0].count = spend()`, whose value moves what is changed: Godot finds `bag[0]` first
func _check_target(s: Dictionary, of: String, since: int) -> void:
	var on: Dictionary = s.target.obj
	if on.k == "name" and _look(on.id).get("kind", "") != "alias":
		return
	var index := {}
	_reads(index, on)
	for one in _trail.slice(since):
		if one[1] and _covers(one[0], of) or not one[1] and index.reads.any(func(read): return _meets(one[0], read)):
			_out_of_order(s.value, one[0])
			return


func _out_of_order(at: Dictionary, path: String) -> void:
	while at.k == "paren":
		at = at.e
	var call := "" if at.k != "call" or not at.callee.k in ["name", "attr"] else "%s(%s)" % [at.callee.get("id", at.callee.get("name", "")), "..." if not at.args.is_empty() else ""]
	_err(at, "PGD0125", "%s changes `%s`, which this line also uses, and the match works a line out in another order than Godot. %s" % [
		"This" if call == "" else "`%s`" % call, path.get_slice("/", 0).get_slice(".", 1) if not path[0] in "@#" else "the same object",
		"Do it on the line before." if call == "" else "Call it on the line before: `var first := %s`, and use `first` here." % call])


# A function is handed a copy of what is at `path` as this parameter
func _copy_of(slot: String, path: String) -> void:
	if not _copies.get_or_add(slot, {}).has(path):
		_copies[slot][path] = true
		_more = true


# The object among `rs`, what a call hands `key`, that surely has the array `rs[i]` as its own, as in `box.more(box.cards)`:
# {array: i, object: its number, fields: the way from there, `cards`}. {} where they may be two (`boxes[i].more(boxes[j].cards)`), or one in the other
func _part_of(rs: Array, i: int, key: String) -> Dictionary:
	var out := {}
	var its := _as_written(rs[i])
	for j in rs.size():
		var whole := _as_written(rs[j]) if types.has(rs[j].t) and rs[j].cat in ["place", "own"] else ""
		if whole == "" or not its.begins_with(whole + "."):
			continue
		var way := its.substr(whole.length() + 1)
		if not out.is_empty() or way.contains("[") or _facts.has("null:%s#%d" % [key, j]) or _facts.has("own:%s#%d" % [key, j]):
			return {}
		out = {"array": i, "object": j, "fields": Array(way.split("."))}
		var on: Dictionary = _look(rs[i].n.id).line.steady if rs[i].n.k == "name" and _look(rs[i].n.id).has("names") else rs[i].n
		for n in out.fields.size() - 1:
			on = on.get("obj", {})
			if on.get("k", "") == "data_some":   # (an object on the way may be null: Purr has no place in one)
				return {}
	return out


# The others among `rs` that surely are the array `rs[i]`: `two(cards, cards)`
func _twins(rs: Array, i: int) -> Array:
	var its := _as_written(rs[i]) if PurrLower.by_reference(rs[i].t) else ""
	return range(rs.size()).filter(func(j: int) -> bool: return j != i and its != "" and PurrLower.by_reference(rs[j].t) and _as_written(rs[j]) == its)


# How the line writes the place `r`. "" where that may be another each time it's worked out, as by a function or a property's `get`
func _as_written(r: Dictionary) -> String:
	var n: Dictionary = r.n
	var b := _look(n.id) if n.k == "name" else {}
	if b.has("names"):   # (`var mine := cards`)
		n = b.line.steady
	var text := PurrLowerOrder.text(n)
	var got := func(name: String) -> bool: return _function_names.has(PurrGDParser.GETTER % name)
	return "" if r.path == "" or text.contains("(") or text.contains("...") or PurrLowerOrder.names_in(n).keys().any(got) else text


# The other ways the functions `keys` have to the array they're handed as their parameter `i`: by the object it's one of's (`whole`,
# as _part_of gives it), or where a node keeps that, or as another parameter. And by those the caller has, where it was handed the
# array itself
func _find_twice(keys: Array, i: int, rs: Array, whole: Dictionary) -> void:
	var ways := [] if whole.is_empty() else ["/.".join(["#%d" % whole.object] + whole.fields)]
	ways.append_array(_twins(rs, i).map(func(j: int) -> String: return "#%d" % j))
	for path: String in [rs[i].path] + rs[i].get("bind", {}).get("also_at", []):
		if path.contains("/.") and not path[0] in "@#":
			ways.append(path)
		if path != rs[i].path:
			for j in rs.size():
				if j != i and rs[j].path != "" and _covers(rs[j].path, path):
					ways.append("/".join(["#%d" % j] + Array(path.split("/")).slice(rs[j].path.count("/") + 1)))
	for way: String in ways:
		for k in keys:
			if (way.contains("/.") or way[0] == "#" and not way.contains("/")) and not _also_at.get_or_add("%s#%d" % [k, i], {}).has(way):
				_also_at["%s#%d" % [k, i]][way] = true
				_more = true


# `var mine := boxes[at].cards`, `mine.append(4)` in an object's function that is handed an array which may be that one: its
# parameter wouldn't have the 4, but where the two are surely one place (`whole`)
func _check_renamed(found: Array, keys: Array, i: int, rs: Array, at: Dictionary, whole: Dictionary) -> void:
	var f: Dictionary = found[0][1]
	for n in keys.size():
		var k: String = keys[n]
		if rs[i].path == "" or i >= f.params.size() or not whole.is_empty() and not _again.get(k, {}).has(f.params[i].name):
			continue
		for path: String in _effects.get(k, {}).get("renamed", {}):
			if not path.begins_with("#%d/" % i) and _meets(_from_here(path, rs), rs[i].path) and PurrLowerOrder.names_in(found[n][1].body).has(found[n][1].params[i].name):
				_err(at, "PGD0124", "`%s` is handed `%s` and may change it where it is kept too, which its `%s` wouldn't have in the match. Use one of the two in `%s`." % [
					f.get("shown", f.name), PurrLowerOrder.text(PurrLowerLists.written(at)), f.params[i].name, f.get("shown", f.name)])
				return


# Whether the function `f` changes the array it's handed as its parameter `i` where it is, by that name
func _fills(key: String, f: Dictionary, i: int) -> bool:
	return i < f.params.size() and not _again.get(key, {}).has(f.params[i].name) and _effects.get(key, {}).get("writes", {}).keys().any(func(p: String) -> bool: return p.begins_with("#%d/" % i))


# Whether the function leaves what is at `way`, and what that is in, where they are: it puts nothing else there, and moves none of them
func _leaves(key: String, way: String) -> bool:
	return not ["writes", "moves", "takes"].any(func(kind: String) -> bool: return _effects.get(key, {}).get(kind, {}).keys().any(func(p: String) -> bool: return _covers(p, way)))


# Whether the function does `kind` to what it's handed as `root`
func _touches(key: String, kind: String, root: String) -> bool:
	for path in _effects.get(key, {}).get(kind, {}):
		if path == root or path.begins_with(root + "/"):
			return true
	return false


# A place as a function names it, by what this call hands it; "" for what only the call has
func _from_here(path: String, rs: Array) -> String:
	if not path.begins_with("#"):
		return path
	var i := path.get_slice("/", 0).substr(1).to_int()
	if i >= rs.size() or rs[i].path == "" or rs[i].cat == "fresh":
		return ""
	return rs[i].path + path.substr(path.get_slice("/", 0).length())


# Whether `path` is of a parameter that this call hands a number, a text or another value, which Godot copies:
# `foe.hurt(me.power)`
func _is_copied(path: String, rs: Array) -> bool:
	var i := path.get_slice("/", 0).substr(1).to_int() if path.begins_with("#") else rs.size()
	return i < rs.size() and rs[i].t != "" and _held(rs[i].t).is_empty() and not PurrLower.by_reference(rs[i].t)


# A function handed an element has it by itself while it runs, so it can't also reach it where it is. `still`: nothing changes
# between the first thing it's handed and the last
func _check_reach(found: Array, keys: Array, rs: Array, ats: Array, parts: Dictionary, still: bool) -> void:
	var f: Dictionary = found[0][1]
	for i in rs.size():
		var r: Dictionary = rs[i]
		if not _changes(r.t) or r.path == "" or not r.cat in ["place", "own"]:
			continue
		var root := "#%d" % i
		for n in keys.size():
			var k: String = keys[n]
			var writes := _touches(k, "writes", root)
			var does: Dictionary = _effects.get(k, {})
			for kind in ["reads", "writes", "moves"]:
				if kind == "reads" and not writes:
					continue
				for path: String in does.get(kind, {}):
					if path == root or path.begins_with(root + "/") or _is_copied(path, rs):
						continue
					if path.begins_with("#") and _may_have_both(k, found[n][1], rs, i, path.get_slice("/", 0).substr(1).to_int(), parts, still):
						continue
					var here := _from_here(path, rs)
					if here == "" or not (_covers(here, r.path) or _covers(r.path, here)):
						continue
					_err(ats[i], "PGD0125", "`%s` is handed a `%s` and also reaches where it is kept (`%s`), so in the match it would have two. Hand it the index and let it use `slots[index]`, or do both here." % [
						f.get("shown", f.name), _shown(r.t), _root_named(here)])
					return


# What the script calls the root of a place: `held` for "Kid.held/.cards", `box` for "#0/.cards", a parameter's
func _root_named(path: String) -> String:
	var root := path.get_slice("/", 0)
	for name: String in _scopes[0]:
		if _scopes[0][name].get("path", "") == root:
			return "self" if name == "self__" else name
	return root.get_slice(".", 1)


# Whether the function `f` may change its parameter `by`, an array, with the object `i` beside it that may be the one that has it:
# they're surely one place, which it leaves where it is (Purr hands both as that), or it does nothing to the object. And it goes no
# other way to the array, but by another parameter that surely is that array too
func _may_have_both(key: String, f: Dictionary, rs: Array, i: int, by: int, parts: Dictionary, still: bool) -> bool:
	if by >= mini(f.params.size(), rs.size()) or f.params[by].has("of") or _again.get(key, {}).has(f.params[by].name):
		return false
	var twins := _twins(rs, by) if still else []
	for j in mini(rs.size(), f.params.size()):
		if j != by and not f.params[j].has("of") and PurrLower.by_reference(f.params[j].type) and rs[j].path != "" and _meets(rs[j].path, rs[by].path) and (not twins.has(j) or _again.get(key, {}).has(f.params[j].name)):
			return false
	var own: bool = parts.get(by, {}).get("object", -1) == i
	if not (_leaves(key, "#%d/.%s" % [i, "/.".join(parts[by].fields)]) if own else ["writes", "moves", "takes"].all(func(kind: String) -> bool: return not _touches(key, kind, "#%d" % i))):
		return false
	for kind in _effects.get(key, {}):
		for path: String in _effects[key][kind]:
			var root := path.get_slice("/", 0)
			if root != "#%d" % by and not twins.any(func(j: int) -> bool: return root == "#%d" % j) and not (own and root == "#%d" % i) and _meets(_from_here(path, rs), rs[by].path):
				return false
	return true


# ---------------------------------------------------------------------------
# The methods of an array or a dictionary

func _of_list(e: Dictionary, o: Dictionary) -> Dictionary:
	var name: String = e.callee.name
	var g := PurrLower.parse_generic(o.t)
	var map := g.size() == 3
	var elem: String = g[-1]
	var data := not _held(elem).is_empty()
	var changed := _changes(elem)
	var mine: bool = o.cat == "shared" and o.get("whole", false)   # a copy of an array, whose own order and size may change
	var which := {}
	if data and not map and e.args.size() == 1 and o.cat in ["place", "own"]:
		var one: Dictionary = e.args[0]
		if name in ["remove_at", "pop_at"] and one.k == "call" and one.callee.k == "attr" and one.callee.name == "find" and one.args.size() == 1:
			which = _element_named(one.args[0], o.n) if _alike(_quiet(one.callee.obj).n, o.n) else {}
		elif name in ["remove_at", "pop_at"] and one.k == "name" and _look(one.id).get("which", 0) != 0:   # (`var at := slots.find(s)`)
			for scope in _scopes:
				for b in scope.values():
					if b.id == _look(one.id).which:
						which = _element_named({"k": "name", "id": b.name}, o.n) if is_same(_look(b.name), b) else {}
		elif name in ["erase", "find", "has"]:
			which = _element_named(one, o.n)
		if not which.is_empty():
			var at: Dictionary = which.node.index.duplicate(true)
			if name in ["find", "has"]:
				var found := _r(at if name == "find" else {"k": "bool", "value": true, "line": e.line, "col": e.col}, "int" if name == "find" else "bool")
				found["which"] = which.id if name == "find" else 0
				return found
			var taken: Dictionary = e.merged({"callee": e.callee.merged({"name": "remove_at" if name == "erase" else name}, true), "args": [at]}, true)
			if e == _whole:
				_whole = taken
			e = taken
			name = e.callee.name
	if name in MOVES and e == _whole and not mine:
		_take_out(o.n, e, true, which)
		_twice.removed(o.n, o.path, name, e.args, which.get("id", 0))
	elif name in MOVES and not mine:
		if name in POPS:
			_twice.gone(o.path + "/[]" if o.path != "" else "")
		_twice.shifted(o.path)
	if name in PurrLower.MUTATING_METHODS and not (name == "assign" and o.via.is_empty() and data) and not mine:
		_erasing = name in ["erase", "clear"]
		if which.has("back") and e == _whole:   # (the loop goes on with the one that comes in its place)
			_taking = which.id
			_after = [{"k": "assign", "op": "-=", "target": which.back, "value": {"k": "num", "text": "1", "is_float": false, "line": e.line, "col": e.col}, "line": e.line, "col": e.col}]
		_written(o, e, true)
		_erasing = false
		_taking = 0
	if not data:
		var plain := []
		for a in e.args:
			plain.append(_lambda(a, [g[1]]) if a.k == "lambda" else _rw(a).n)
		var t: String = {"size": "int", "is_empty": "bool", "has": "bool", "find": "int", "count": "int"}.get(name, "")
		if name in ["front", "back", "pick_random", "get", "max", "min"] or name in POPS:
			t = elem
		elif name in ["duplicate", "filter", "slice"]:
			t = o.t
		elif name in ["keys", "values"]:
			t = "Array[%s]" % (g[1] if name == "keys" else elem)
		return _r(e.merged({"callee": e.callee.merged({"obj": o.n}, true), "args": plain}, true), t)
	var one: String = _shown(elem)
	if name in SEARCHES and not (map and name in ["has", "erase"]):
		_err(e, "PGD0126", "`%s` looks for this very `%s`, and the match keeps values, which don't say which is which. %s" % [name, one,
			"Find its index by what tells it apart, then take that out: `slots.remove_at(slots.find_custom(func(s): return s.id == id))`." if name == "erase" \
			else "Look for what tells it apart: `slots.find_custom(func(s): return s.id == id)`."])
		return _r(e, "int")
	if name == "resize" or (name == "fill" and changed):
		_err(e, "PGD0124", "`%s` would %s. Add them one by one: `for i in 4: slots.append(%s.new())`." % [name, "leave nulls in the array" if name == "resize" else "put one `%s` in every place" % one, one])
		return _r(e)
	var call := func(given: Array) -> Dictionary:
		return e.merged({"callee": e.callee.merged({"obj": o.n}, true), "args": given}, true)
	if name in ["front", "back"] and e.args.is_empty():
		var index := {"k": "num", "text": "0", "is_float": false, "line": e.line, "col": e.col}
		if name == "back":
			index = {"k": "binary", "op": "-", "l": _call_of(o.n.duplicate(true), "size", e), "r": index.merged({"text": "1"}, true), "line": e.line, "col": e.col}
		return _at({"k": "index", "obj": o.n, "index": index, "line": e.line, "col": e.col}, o, index, elem)
	if map and name == "get" and not e.args.is_empty():
		var key: Dictionary = _rw(e.args[0]).n
		if e.args.size() == 1 or e.args[1].k == "null":
			var r := _at({"k": "data_get", "obj": o.n, "index": key, "type": elem, "line": e.line, "col": e.col}, o, key, elem)
			r.none = types.has(elem)
			return r
		var other := _rw(e.args[1])
		var either := _r(call.call([key, _fits(other, e.args[1], false)]), elem, "picked" if changed else "copy")
		either.also = _from(o).map(func(from): return from + ("" if o.get("whole", false) else "/[]")) + _from(other)
		return either
	var args := []
	for i in e.args.size():
		var a: Dictionary = e.args[i]
		if a.k == "lambda" or (PurrLowerLists.TAKES_FUNCTION.has(name) and i == 0):
			args.append(_lambda(a, ["", elem] if name == "reduce" else [elem, elem], o.path + "/[]" if o.path != "" else ""))
			var named := _functions(_cls, a.id) if a.k == "name" else []
			if named.any(func(f): return _touches("%s.%s" % [f[0], f[1].name], "writes", "#0")):
				_err(a, "PGD0125", "`%s` changes the `%s` it's handed, and `%s` hands it copies. Loop over the array instead: `for %s in ...: %s(%s)`." % [a.id, one, name, one.to_snake_case(), a.id, one.to_snake_case()])
			continue
		var r := _rw(a)
		_into = {"op": name, "list": o.path, "to": o.path + "/[]" if o.path != "" else "", "at": PurrLowerOrder.text(e.callee.obj) + ("[-1]" if name in ["append", "push_back"] else "[0]" if name == "push_front" else "" if name in ["append_array", "merge"] else "[%s]" % PurrLowerOrder.text(e.args[0]))}
		args.append(r.n if _held(r.t).is_empty() and r.cat != "null" else (_element(r, a) if not r.t.begins_with("Array[") and not r.t.begins_with("Dictionary[") else _stored(r, a, false)))
	if PurrLowerLists.TAKES_FUNCTION.has(name) and name != "sort_custom" or name in ["slice", "duplicate", "values", "merged", "pick_random"]:
		if o.path != "":
			_effect("reads", o.path + "/[]")
	if not mine and (name in MOVES or name == "merge" and e.args.size() > 1 and not (e.args[1].k == "bool" and not e.args[1].value)):
		_moved(o.path + "/[]" if o.path != "" else "", e.line)
		if name in POPS and e != _whole:
			_taken(o.path + "/[]" if o.path != "" else "", e.line)
	var r := _r(call.call(args))
	if name in POPS:
		r.t = elem
		r.cat = "copy" if not changed else ("shared" if mine else "fresh")
		if mine:
			r.path = o.path + "/[]"
			r.also = o.also.map(func(from): return from + "/[]")
		r.popped = true
	elif name in ["filter", "slice", "duplicate", "merged"]:
		r.t = o.t
		r.cat = "shared" if changed and o.cat != "fresh" else ("fresh" if changed else "copy")
		r.path = o.path
		r.also = o.also
		r.whole = true
		r.of = o.get("of", {}) if mine else o.n
		r["asks"] = o.get("asks", []) + (_twice.asks(e.args[0]) if name == "filter" and e.args.size() == 1 else [])
	elif name == "values":
		r.t = "Array[%s]" % elem
		r.cat = "shared" if changed else "copy"
		r.path = o.path
		r.also = o.also
		r.whole = true
	elif name == "keys":
		r.t = "Array[%s]" % g[1]
	elif name in ["pick_random", "get_or_add"]:
		r.t = elem
		r.cat = "picked" if changed else "copy"
		r.also = _from(o).map(func(from): return from + ("" if o.get("whole", false) else "/[]"))
	elif name in ["size", "find_custom"]:
		r.t = "int"
		if name == "find_custom" and e.args.size() == 1 and o.cat in ["place", "own"] and not mine:
			r["asks"] = _twice.asks(e.args[0]).map(func(test): return test.merged({"reads": test.reads + [o.path]}, true))
			r["of"] = o.n
	return r
