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
var _facts := {}        # what the rounds found: "changed:<type>", "null:<slot>", "own:<function>#<parameter>"
var _effects := {}      # "<Class>.<function>": {reads, writes, moves: {place: true}}, a place being "Backpack.slots/[]/.reward"
var _again := {}        # "<Class>.<function>": the names it sets again
var _more := false     # this round found something new
var _saying := false    # the last round, which says what is wrong and keeps what it wrote
var _mute := 0          # a loop's first time round
var _said := {}

var _cls := ""          # the script whose function is being read
var _data := ""         # ...its data class, for a function of one
var _key := ""          # ...the function, as _effects has it
var _ret := ""          # ...what it returns
var _init_fn := false   # ...one `new` runs
var _scopes: Array = []
var _gone := {}         # the locals that can't be used from here on, by id: {line, why}
var _done := false      # nothing after this in the block runs
var _loops: Array = []
var _out: Array = []    # the statements being written
var _ids := 0


# ---------------------------------------------------------------------------
# The whole game

## Reads the scripts' data classes and writes their functions, and those that use one, as plain code of structs. False
## where one can't be the match's, which has been said
func prepare(l: PurrLower, scripts: Array, others: Array) -> bool:
	lower = l
	for c in scripts + others:
		_scripts[c.name] = c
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
## in its namespace's file (Combat.purr.gd, `Rules.Stats`), or a SimulatedComponent, which its node's entity stands for
func object_of(type: String) -> bool:
	if structs.classes.has(type):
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


func _err(at: Dictionary, code: String, message: String) -> void:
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
	_data = f.get("data", "")
	_key = "%s.%s" % [c.name, f.name]
	_ret = f.get("of", f.ret)
	_init_fn = f.get("init", false)
	if not _effects.has(_key):
		_effects[_key] = {"reads": {}, "writes": {}, "moves": {}}
		_again[_key] = _set_again(f.body)
	_gone = {}
	_done = false
	_loops = []
	_scopes = [{}]
	for i in f.params.size():
		var p: Dictionary = f.params[i]
		var held := _held(p.type)
		var kind := "plain" if held.is_empty() else ("param" if _changes(p.type) else "copy")
		var b := _bind(p.name, kind, p.get("of", p.type), "%s#%d" % [_key, i])
		b.path = "#%d" % i
		if i == 0 and f.get("method", false):
			_scopes[0]["self"] = b
	var ahead := []
	if _init_fn:
		var b := _bind("self__", "own", _data, _key + ".self")
		_scopes[0]["self"] = b
		ahead.append({"k": "var", "name": "self__", "type": _data, "value": {"k": "data_make", "type": _data, "fields": [], "line": f.line, "col": 1}, "line": f.line, "col": 1})
	var body := _block(f.body)
	if _init_fn and not _done:
		body.append({"k": "return", "value": {"k": "name", "id": "self__", "line": f.line, "col": 1}, "line": f.line, "col": 1})
	if _saying:
		f.body = ahead + body


# A local, a parameter or a loop's variable. `kind`: `own`, an object only this function has; `alias`, another name for
# the place `node`; `param`, the caller's; `copy`, one nothing changes; `shared`, one that's read; `plain`, no data class's
func _bind(name: String, kind: String, type: String, slot: String) -> Dictionary:
	_ids += 1
	var b := {"id": _ids, "name": name, "kind": kind, "type": type, "slot": slot, "none": false, "node": {}, "path": "@%d" % _ids,
		"via": [], "popped": false}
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


# Where what a name stands for is: in more than one place for one of `a + b`
static func _from(b: Dictionary) -> Array:
	return [b.path] + b.get("also", [])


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
	_drop(path, line, "moved")


func _drop(path: String, line: int, why: String) -> void:
	for scope in _scopes:
		for b in scope.values():
			if b.kind in ["alias", "shared"] and not _gone.has(b.id) and _from(b).any(func(from): return _covers(path, from)):
				_gone[b.id] = {"line": line, "why": why}


# The object at `r` is changed: its class is one whose objects show which they are
func _written(r: Dictionary, at: Dictionary) -> void:
	if r.cat == "shared":
		_err(at, "PGD0124", "This changes one that `filter`, `slice`, `duplicate`, `values` or `+` found, and the match hands those out as copies. Loop over the array itself and change it there: `for i in slots.size():`.")
	if _init_fn and r.via.size() == 1 and r.path.begins_with("@"):
		return   # `_init` setting what it makes
	for type in r.via:
		_fact("changed:" + type)
	_effect("writes", r.path)
	for scope in _scopes:
		for b in scope.values():
			if b.kind == "shared" and _from(b).any(func(from): return _covers(r.path, from) or _covers(from, r.path)):
				_gone[b.id] = {"line": at.get("line", 0), "why": "moved"}


# ---------------------------------------------------------------------------
# Statements

func _block(stmts: Array) -> Array:
	var outer := _out
	_out = []
	_scopes.append({})
	for s in stmts:
		_statement(s)
	_scopes.pop_back()
	var out := _out
	_out = outer
	return out


func _statement(s: Dictionary) -> void:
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
			for scope in _scopes:   # whatever ran meanwhile may have moved anything
				for b in scope.values():
					if b.kind in ["alias", "shared"] and not b.path.begins_with("@"):
						_gone[b.id] = {"line": s.line, "why": "moved"}
		"if":
			_if(s)
		"while":
			var written := {}
			_loop(func():
				var c := _truth(s.cond)
				written["s"] = s.merged({"cond": c, "body": _block(s.body)}, true))
			_out.append(written.s)
		"for":
			_for(s)
		"match":
			_match(s)
		"return":
			_return(s)
		"break", "continue":
			if not _loops.is_empty():
				_loops.back().append(_gone.duplicate())
			_done = true
			_out.append(s)
		_:
			_out.append(s)


func _if(s: Dictionary) -> void:
	var ends := []
	var branches := []
	for br in s.branches:
		var c := _truth(br[0])
		var otherwise := _gone.duplicate()
		branches.append([c, _block(br[1])])
		if not _done:
			ends.append(_gone)
		_done = false
		_gone = otherwise
	var other = null
	if s.else_body != null:
		other = _block(s.else_body)
	if not _done:
		ends.append(_gone)
	_out.append(s.merged({"branches": branches, "else_body": other}, true))
	_join(ends)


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
		_gone.merge(end)


# A loop's body read twice, the second time with what the first lost
func _loop(body: Callable) -> void:
	var began := _gone.duplicate()
	var writing := _out
	for again in 2:
		_loops.append([])
		_mute += 1 - again
		_out = []
		body.call()
		_mute -= 1 - again
		var ends: Array = _loops.pop_back()
		ends.append(began.duplicate())
		if not _done:
			ends.append(_gone)
		_join(ends)
	_done = false
	_out = writing


func _var(s: Dictionary) -> void:
	var want := _canon(s.type, _cls)
	var r := _rw(s.value) if s.value != null else _r({}, want, "null")
	var t: String = want if want != "" else r.t
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	if _held(t).is_empty():
		_bind(s.name, "plain", t, slot)
		_out.append(s if s.value == null else s.merged({"value": r.n}, true))
		return
	if not _changes(t) or r.cat in ["fresh", "null"]:
		var none: bool = r.cat == "null" and types.has(t)
		if none or r.none:
			_fact("null:" + slot)
		var typed: String = t + ("?" if types.has(t) and _facts.has("null:" + slot) else "")
		var value = {"k": "null", "line": s.line, "col": s.col} if none else (r.n if s.value != null else null)
		var b := _bind(s.name, "own" if _changes(t) else "copy", t, slot)
		b.popped = r.get("popped", false)
		_out.append(s.merged({"type": typed, "value": value}, true))
		return
	if r.cat in ["shared", "picked"]:
		_err(s, "PGD0124", "`%s` would be a copy of a `%s` that is in a list too, and Godot has one object. Name the element where it is, `var %s := slots[i]`, or loop over the array itself." % [s.name, _shown(t), s.name])
		_bind(s.name, "own", t, slot)
		return
	# Another name for the place: what works out which one is done here, once
	var b := _bind(s.name, "alias", t, slot)
	b.node = _steady(r.n, s, [0])
	b.none = r.none
	b.path = r.path
	b.via = r.via
	_out.append({"k": "data_alias", "name": s.name, "node": b.node, "line": s.line, "col": s.col})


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


func _assign(s: Dictionary) -> void:
	var v := _rw(s.value)
	if s.target.k == "name":
		var b := _look(s.target.id)
		if not b.is_empty() and b.kind != "plain":
			_assign_local(s, b, v)
			return
	var t := _rw(s.target, true)
	if _held(t.t).is_empty():
		_written(t, s)
		_out.append(s.merged({"target": t.n, "value": v.n}, true))
		return
	var element: bool = t.path.ends_with("]")
	if (v.cat == "null" or v.none) and types.has(t.t) and not element:
		_fact("null:" + t.slot)
	if v.cat == "null" and element:
		_err(s.value, "PGD0124", "An element can't be null in the match. Take it out (`remove_at`, or `erase(key)` of a dictionary), or keep a `var used := false` in `%s`." % _shown(t.t))
	var value := _stored(v, s.value, t.none)
	_written(t, s)
	_moved(t.path, s.line)
	_out.append(s.merged({"target": t.n, "value": value}, true))


# A local given another object
func _assign_local(s: Dictionary, b: Dictionary, v: Dictionary) -> void:
	if v.cat == "null" and types.has(b.type) or v.none:
		_fact("null:" + b.slot)
	if b.kind == "alias" or (b.kind in ["param", "shared"] and _changes(b.type)):
		_err(s, "PGD0124", "`%s` names one `%s`, so it can't name another later. Keep which one it is instead: `var best := -1`, then `best = i`, and `slots[best]` where you use it." % [b.name, _shown(b.type)])
		return
	var value := _stored(v, s.value, _is_null(b))
	_drop(b.path, s.line, "moved")
	_gone.erase(b.id)
	_out.append(s.merged({"value": value}, true))


func _for(s: Dictionary) -> void:
	var iter: Dictionary = s.iter
	var values := {}
	if iter.k == "call" and iter.callee.k == "attr" and iter.callee.name == "values" and iter.args.is_empty():
		values = _rw(iter.callee.obj)
		if not (values.t.begins_with("Dictionary[") and _changes(values.t) and values.cat in ["place", "own"]):
			values = {}
	var r: Dictionary = values if not values.is_empty() else _rw(iter)
	var g := PurrLower.parse_generic(r.t)
	var elem: String = "" if g.is_empty() else (g[1] if g.size() == 2 or values.is_empty() else g[2])
	var type := _canon(s.type, _cls)
	if type != "":
		elem = type
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	var by_place: bool = _changes(elem) and r.cat in ["place", "own"]
	var at := "%s__at%d" % [s.name.trim_prefix("@"), s.line]
	var list: Dictionary = _steady(r.n, s, [100]) if by_place else r.n
	var written := {}
	if by_place:
		_effect("reads", r.path + "/[]")
	_loop(func():
		_scopes.append({})
		if by_place:
			var b := _bind(s.name, "alias", elem, slot)
			var key := {"k": "name", "id": at, "line": s.line, "col": s.col}
			b.node = {"k": "index", "obj": list, "index": key, "line": s.line, "col": s.col}
			b.path = r.path + "/[]"
			b.via = r.via
			var body := [{"k": "data_alias", "name": s.name, "node": b.node, "line": s.line, "col": s.col}] + _block(s.body)
			written["s"] = {"k": "for", "name": at, "type": "", "iter": list, "body": body, "line": s.line, "col": s.col} if g.size() == 3 \
				else {"k": "for_place", "name": at, "list": list, "body": body, "line": s.line, "col": s.col}
		else:
			var kind := "plain" if _held(elem).is_empty() else ("copy" if not _changes(elem) else ("own" if r.cat == "fresh" else "shared"))
			var b := _bind(s.name, kind, elem, slot)
			if kind == "shared":
				b.path = r.path + "/[]"
				b.also = r.get("also", []).map(func(from): return from + "/[]")
			written["s"] = s.merged({"iter": r.n, "type": type, "body": _block(s.body)}, true)
		_scopes.pop_back())
	_out.append(written.s)


func _return(s: Dictionary) -> void:
	_done = true
	if s.value == null:
		_out.append(s if not _init_fn else s.merged({"value": {"k": "name", "id": "self__", "line": s.line, "col": s.col}}, true))
		return
	var r := _rw(s.value)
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
			var one := _shown(r.t)
			if types.has(r.t):
				_err(at, "PGD0124", "This puts one `%s` in two places. In Godot both are one object, and the match would keep two that differ once one changes. Take it out first (`slots.pop_at(i)`), make another with `%s.new()`, or keep its index." % [one, one])
			else:
				_err(at, "PGD0124", "This gives two names to one `%s`, and the match would keep two that differ once one changes. Move its elements over one by one (`to.append(from.pop_back())`), or keep to one." % one)
		if r.has("bind"):
			_gone[r.bind.id] = {"line": at.line, "why": "stored"}
			_drop(r.path, at.line, "stored")
	return _fits(r, at, nullable)


# ---------------------------------------------------------------------------
# Expressions: {n: it written again, t: its type, "" where that isn't known, null: whether it may be null, cat, path, via}
# `cat`: `place`, `own` and the others of _bind; `fresh`, made here; `null`; `picked`, one of several

func _r(n: Dictionary, t := "", cat := "", path := "", via := []) -> Dictionary:
	return {"n": n, "t": t, "cat": cat, "path": path, "via": via, "none": false, "slot": "", "popped": false}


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
	if r.cat in ["place", "own", "copy"] and r.has("bind") and r.bind.kind in ["param", "own", "copy"]:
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
		from.append_array(_from(side).filter(func(path): return path != ""))
	for path in from:
		_effect("reads", path + "/[]")
	both.cat = "copy" if not _changes(both.t) else ("fresh" if kept.is_empty() else "shared")
	both.path = "" if from.is_empty() else from[0]
	both.also = from.slice(1)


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
	return r


func _name(e: Dictionary) -> Dictionary:
	var b := _look(e.id)
	if not b.is_empty():
		if _gone.has(b.id):
			var at: Dictionary = _gone[b.id]
			if at.why == "stored":
				_err(e, "PGD0124", "`%s` was put somewhere else on line %d, and the match keeps that one. Change it before that line, or name it where it is now: `slots[-1]`." % [e.id, at.line])
			else:
				_err(e, "PGD0125", "`%s` names a place that may hold another one since line %d. Use it before that line, or name it again after." % [e.id, at.line])
		if b.kind == "alias":
			var r := _r(b.node.duplicate(true), b.type, "place", b.path, b.via)
			r.none = b.none
			return r
		var cat: String = {"own": "own", "copy": "copy", "shared": "shared", "param": "place"}.get(b.kind, "")
		if b.kind == "param" and _facts.has("own:" + b.slot):
			cat = "own"
		var r := _r(e if e.id != "self" else e.merged({"id": "self__"}, true), b.type, cat, b.path, b.via)
		r.none = _is_null(b)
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
		r.slot = "data:%s.%s" % [o.t, e.name]
		r.none = types.has(r.t) and _facts.has("null:" + r.slot)
		if o.cat == "place":
			_effect("reads", r.path)
		return r
	if _scripts.has(o.t):
		return _field(e.merged({"obj": o.n}, true), o.t, e.name)
	return _r(e.merged({"obj": o.n}, true), "", "", o.path, o.via)


func _index(e: Dictionary) -> Dictionary:
	var o := _rw(e.obj)
	var i := _rw(e.index)
	var g := PurrLower.parse_generic(o.t)
	return _at(e.merged({"obj": o.n, "index": i.n}, true), o, i.n, g[-1] if not g.is_empty() else "")


# The element `n` of `o`, at `index`
func _at(n: Dictionary, o: Dictionary, index: Dictionary, t: String) -> Dictionary:
	var number := PurrLowerCtx._const_int(index)   # (By its value: `0x0` is `0`. One it doesn't work out may be any)
	var which := "[%s]" % index.text.replace("/", "|") if index.k == "str" else "[%d]" % number if number >= 0 else "[]"
	var r := _r(n, t, "place" if o.cat == "own" else o.cat, "%s/%s" % [o.path, which] if o.path != "" else "", o.via)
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
	for i in on.size():
		ats.append(e.callee.obj if e.callee.k == "attr" else e)
	for a in args:
		rs.append(_rw(a))
		ats.append(a)
	var nodes := []
	for i in rs.size():
		var r: Dictionary = rs[i]
		var p: Dictionary = f.params[i] if i < f.params.size() else {}
		if not p.has("of"):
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
		if writes and r.cat in ["shared", "picked"]:
			_err(ats[i], "PGD0124", "`%s` changes the `%s` it's handed, and this one is a copy. Hand it the element itself: `%s(slots[i])`." % [f.get("shown", f.name), _shown(r.t), f.get("shown", f.name)])
		nodes.append(_fits(r, ats[i], nullable))
	_check_reach(f, keys, rs, ats)
	for k in keys:
		var does: Dictionary = _effects.get(k, {})
		for kind in does:
			for path in does[kind].keys():
				var here := _from_here(path, rs)
				if kind == "moves":
					_moved(here, e.line)
				elif kind == "writes" and here != "" and not here.begins_with("@"):
					_effect(kind, here)
					for scope in _scopes:
						for b in scope.values():
							if b.kind == "shared" and _from(b).any(func(from): return _covers(here, from) or _covers(from, here)):
								_gone[b.id] = {"line": e.line, "why": "moved"}
				else:
					_effect(kind, here)
	var r := _r(e.merged({"callee": callee, "args": nodes}, true), f.get("of", f.ret), "fresh")
	if not _changes(r.t):
		r.cat = "copy" if not _held(r.t).is_empty() else ""
	r.none = types.has(r.t) and _facts.has("null:" + key)
	return r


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


# A function handed an element has it by itself while it runs, so it can't also reach it where it is
func _check_reach(f: Dictionary, keys: Array, rs: Array, ats: Array) -> void:
	for i in rs.size():
		var r: Dictionary = rs[i]
		if not _changes(r.t) or r.path == "" or not r.cat in ["place", "own"]:
			continue
		var root := "#%d" % i
		for k in keys:
			var writes := _touches(k, "writes", root)
			var does: Dictionary = _effects.get(k, {})
			for kind in ["reads", "writes", "moves"]:
				if kind == "reads" and not writes:
					continue
				for path: String in does.get(kind, {}):
					if path == root or path.begins_with(root + "/"):
						continue
					var here := _from_here(path, rs)
					if here == "" or not (_covers(here, r.path) or _covers(r.path, here)):
						continue
					_err(ats[i], "PGD0125", "`%s` is handed a `%s` and also reaches where it is kept (`%s`), so in the match it would have two. Hand it the index and let it use `slots[index]`, or do both here." % [
						f.get("shown", f.name), _shown(r.t), here.get_slice("/", 0).get_slice(".", 1)])
					return


# ---------------------------------------------------------------------------
# The methods of an array or a dictionary

func _of_list(e: Dictionary, o: Dictionary) -> Dictionary:
	var name: String = e.callee.name
	var g := PurrLower.parse_generic(o.t)
	var map := g.size() == 3
	var elem: String = g[-1]
	var data := not _held(elem).is_empty()
	var changed := _changes(elem)
	if name in PurrLower.MUTATING_METHODS and not (name == "assign" and o.via.is_empty() and data):
		_written(o, e)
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
		return _r(call.call([key, _fits(other, e.args[1], false)]), elem, "picked" if changed else "copy")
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
		args.append(r.n if _held(r.t).is_empty() and r.cat != "null" else (_element(r, a) if not r.t.begins_with("Array[") and not r.t.begins_with("Dictionary[") else _stored(r, a, false)))
	if PurrLowerLists.TAKES_FUNCTION.has(name) and name != "sort_custom" or name in ["slice", "duplicate", "values", "merged", "pick_random"]:
		if o.path != "":
			_effect("reads", o.path + "/[]")
	if name in MOVES:
		_moved(o.path + "/[]" if o.path != "" else "", e.line)
	var r := _r(call.call(args))
	if name in POPS:
		r.t = elem
		r.cat = "fresh" if changed else "copy"
		r.popped = true
	elif name in ["filter", "slice", "duplicate", "merged"]:
		r.t = o.t
		r.cat = "shared" if changed and o.cat != "fresh" else ("fresh" if changed else "copy")
		r.path = o.path
		r.also = o.get("also", [])
	elif name == "values":
		r.t = "Array[%s]" % elem
		r.cat = "shared" if changed else "copy"
		r.path = o.path
		r.also = o.get("also", [])
	elif name == "keys":
		r.t = "Array[%s]" % g[1]
	elif name in ["pick_random", "get_or_add"]:
		r.t = elem
		r.cat = "picked" if changed else "copy"
	elif name in ["size", "find_custom"]:
		r.t = "int"
	return r
