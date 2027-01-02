## A game's own data classes, `class Slot:` in a simulated script: a struct in Purr, `Backpack_Slot`, whose instances are
## objects there too (`// plain values:` says so), so a script's names, arrays and calls are written as they are. What Purr
## says another way is written here, before a function is lowered: a function of the class is one of the script's that is
## handed the object (`slot.take(1)` is `Slot__take(slot, 1)`), and what may be null is found and typed so, `Backpack_Slot?`.
@tool
class_name PurrLowerData
extends RefCounted

## The methods that look for an element by what it is, which for an object is which one it is
const SEARCHES := ["has", "find", "rfind", "count", "erase", "bsearch"]
## ...that give null of an empty one. (The others that give an element are an error there in Godot too)
const POPS := ["pop_back", "pop_front", "pop_at"]
## ...that put one more in it, and that change it in any other way
const ADDS := ["append", "push_back", "push_front", "insert", "append_array"]
const MOVES := ["pop_back", "pop_front", "pop_at", "remove_at", "erase", "clear", "resize", "assign", "sort", "sort_custom", "shuffle", "reverse", "fill", "merge"]
const ROUNDS := 60

var lower: PurrLower
var types := {}         # "Backpack_Slot": {name, owner, said (as a script names it), fields: {name: field}, funcs: {name: function}, line, col, file}
var returns := {}       # a worker (`Terrain_build`) that returns one or some: the type (PurrLower._worker)
var _scripts := {}      # class: its script, parsed
# What the rounds found, by place: "null:<slot>", it may hold null; "written:<slot>", one the script puts there, not what an
# empty array gives; "asked:<slot>", something asks whether it's null
var _facts := {}
var _more := false     # this round found something new
var _saying := false    # the last round, which says what is wrong and keeps what it wrote
var _said := {}

var _cls := ""          # the script whose function is being read
var _data := ""         # ...its data class, for a function of one
var _key := ""          # ...the function, as _facts names it
var _ret := ""          # ...what it returns
var _init_fn := false   # ...one `new` runs
var _scopes: Array = []
var _done := false      # nothing after this in the block runs
var _out: Array = []    # the statements being written

# What the lines before this one asked, so it isn't null here: a place as the script writes it (`self.held`), or how many an
# array has at least (`self.slots#`). It's one no more once anything may have changed it (_drop)
var _there := {}
var _gone: Array = []   # everything the function has changed so far: a name, "[" for any element, "#" for any array's size
var _sets := {}         # function: the same for what it runs, for who calls it
var _chains := {}       # _chain of each class
var _all := {}          # _of_all's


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


## A message with the data classes as a script names them, `Slot` for `Backpack_Slot`
func as_written(message: String) -> String:
	for type: String in types:
		if message.contains(type):
			message = RegEx.create_from_string("\\b%s\\b" % type).sub(message, types[type].name, true)
	return message


func _holding(fields: Array) -> Dictionary:
	var out := {}
	for f in fields:
		if holds(f.type):
			out[f.name] = f.type
	return out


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


# A data class with a field of its own kind, itself or through another's field, would never end. (An array or a dictionary
# has them beside it)
func _check_holding() -> void:
	for type in types:
		var d: Dictionary = types[type]
		for f in d.fields.values():
			var met := {}
			var next := [f.type]
			while not next.is_empty():
				var one: String = next.pop_back()
				if not types.has(one):
					continue
				if one == type:
					lower._file = d.file
					_err(f, "PGD0123", "A `%s` can't hold a `%s`%s. Keep them all in one array and hold a number: `var %s_at := -1`." % [d.name, d.name, " in a field" if f.type == type else " through this `%s`" % f.type, f.name])
					break
				if not met.has(one):
					met[one] = true
					for of in types[one].fields.values():
						next.append(of.type)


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
					_null("%s.%s#%d" % [c.name, f.name, i])
		f.ret = _canon(f.ret, c.name)
		if not _held(f.ret).is_empty():
			f["of"] = f.ret


# A field of a data class's type: null where it starts with none
func _mark(f: Dictionary, slot: String) -> void:
	if _held(f.type).is_empty():
		return
	f["of"] = f.type
	if types.has(f.type) and (f.value == null or f.value.k == "null"):
		_null(slot)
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


# A class and those it extends, nearest first. (All scripts are known before the first is asked for)
func _chain(cls: String) -> Array:
	if not _chains.has(cls):
		var out := []
		var at := cls
		while _scripts.has(at) and not out.has(at):
			out.append(at)
			at = _scripts[at].extends
		_chains[cls] = out
	return _chains[cls]


# The functions of each name, [[class, function], ...], and what extends each class, both in the scripts' order: what a call asks
# of all of them. Made as the first call is looked at, after `_declare` added the last function
func _of_all() -> Dictionary:
	if _all.is_empty():
		_all = {"named": {}, "under": {}, "runs": {}}
		for c in _scripts:
			for f in _scripts[c].funcs:
				_all.named.get_or_add(f.name, []).append([c, f])
				if f.get("shown", f.name) != f.name:
					_all.named.get_or_add(f.shown, []).append([c, f])
			for of in _chain(c):
				if of != c:
					_all.under.get_or_add(of, []).append(c)
	return _all


# The data classes a type holds
func _held(t: String) -> Array:
	if types.has(t):
		return [t]
	var g := PurrLower.parse_generic(t)
	return _held(g[-1]) if not g.is_empty() else []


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


# Null is put in the place `slot`
func _null(slot: String) -> void:
	_fact("null:" + slot)
	_fact("written:" + slot)


func _err(at: Dictionary, code: String, message: String) -> void:
	if not _saying:
		return
	var once := "%s:%d:%d:%s" % [lower._file, at.get("line", 0), at.get("col", 1), code]
	if not _said.has(once):
		_said[once] = true
		lower._error(at.get("line", 0), at.get("col", 1), code, message)


func _round() -> void:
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
	_done = false
	_there = {}
	_gone = []
	_scopes = [{}]
	for i in f.params.size():
		var p: Dictionary = f.params[i]
		var b := _bind(p.name, p.get("of", p.type), "%s#%d" % [_key, i])
		if i == 0 and f.get("method", false):
			_scopes[0]["self"] = b
	var ahead := []
	if _init_fn:
		_scopes[0]["self"] = _bind("self__", _data, _key + ".self")
		ahead.append({"k": "var", "name": "self__", "type": _data, "value": {"k": "data_make", "type": _data, "fields": [], "line": f.line, "col": 1}, "line": f.line, "col": 1})
	var body := _block(f.body)
	if _init_fn and not _done:
		body.append({"k": "return", "value": {"k": "name", "id": "self__", "line": f.line, "col": 1}, "line": f.line, "col": 1})
	if _saying:
		f.body = ahead + body


# A local, a parameter or a loop's variable
func _bind(name: String, type: String, slot: String) -> Dictionary:
	var b := {"name": name, "type": type, "slot": slot}
	_scopes.back()[name] = b
	return b


func _look(name: String) -> Dictionary:
	for i in range(_scopes.size() - 1, -1, -1):
		if _scopes[i].has(name):
			return _scopes[i][name]
	return {}


# Whether a place of a class may hold null
func _nullable(type: String, slot: String) -> bool:
	return types.has(type) and _facts.has("null:" + slot)


# ---------------------------------------------------------------------------
# Statements

func _block(stmts: Array) -> Array:
	var outer := _out
	_out = []
	_scopes.append({})
	_done = false
	for s in stmts:
		_statement(s)
	_scopes.pop_back()
	var out := _out
	_out = outer
	return out


func _statement(s: Dictionary) -> void:
	_done = s.k in ["return", "break", "continue"]
	match s.k:
		"var":
			_var(s)
		"assign":
			_assign(s)
		"expr", "await":
			if s.k == "await" and _data != "":
				_err(s, "PGD0123", "A data class's function can't await. Await in the script's own function, and call this before or after.")
			_out.append(s.merged({"e": _rw(s.e).n}, true))
			if s.k == "await":
				_change("*")
		"if":
			var branches := []
			var after := []   # what's there after it, by each way through it
			for br in s.branches:
				var from := _gone.size()
				var cond := _truth(br[0])
				var not_so := _with(br[0], false, from)
				_there = _with(br[0], true, from)
				branches.append([cond, _block(br[1])])
				if not _done:
					after.append(_there)
				_there = not_so
				_done = false
			var other = _block(s.else_body) if s.else_body != null else null
			if not _done:
				after.append(_there)
			_done = after.is_empty()
			_there = _in_all(after)
			_out.append(s.merged({"branches": branches, "else_body": other}, true))
		"while":
			_out.append(s.merged(_looped(func() -> Dictionary:
				var from := _gone.size()
				var cond := _truth(s.cond)
				_there = _with(s.cond, true, from)
				return {"cond": cond, "body": _block(s.body)}), true))
			_done = false
		"for":
			_for(s)
		"match":
			_match(s)
		"return":
			_return(s)
		_:
			_out.append(s)


func _match(s: Dictionary) -> void:
	var subject: Dictionary = _rw(s.subject).n
	var branches := []
	var start := _there
	var after := [start]
	for b in s.branches:
		_there = start.duplicate()
		_scopes.append({})
		for p in b.patterns:
			_pattern_names(p)
		branches.append(b.merged({"guard": _truth(b.guard) if b.guard != null else null, "body": _block(b.body)}, true))
		if not _done:
			after.append(_there)
		_scopes.pop_back()
	_done = false
	_there = _in_all(after)
	_out.append(s.merged({"subject": subject, "branches": branches}, true))


func _pattern_names(p: Dictionary) -> void:
	if p.get("k", "") == "bind":
		_change(p.name)
		_bind(p.name, "", "")
	for item in p.get("items", []):
		_pattern_names(item)


func _var(s: Dictionary) -> void:
	var r := _rw(s.value if s.value != null else {"k": "null", "line": s.line, "col": s.col}, true)
	var t := _canon(s.type, _cls)
	if t == "":
		t = r.t
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	_goes_in(slot, r)
	_change(s.name)
	_bind(s.name, t, slot)
	_is_in(s.name, t, r)
	if _held(t).is_empty():
		_out.append(s if s.value == null else s.merged({"value": r.n}, true))
		return
	_out.append(s.merged({"type": t + ("?" if _nullable(t, slot) else ""), "value": _fits(r, s, _nullable(t, slot)) if s.value != null or types.has(t) else null}, true))


# Whether a place is written `self.at.x`, not `at.x`: Godot reads all of `at` first then (PurrLowerCtx._one_part)
static func _of_self(e: Dictionary) -> bool:
	while e.k in ["attr", "index", "paren"]:
		e = e.e if e.k == "paren" else e.obj
	return e.k == "name" and e.id == "self"


func _assign(s: Dictionary) -> void:
	var v := _rw(s.value, true)
	var t := _rw(s.target, true)
	var place := PurrLowerLists.written(s.target)
	if types.has(t.t):
		if place.k == "index":
			_whole(v, s.value, "Take it out with `%s`." % ("erase" if t.keyed else "remove_at"))
		elif t.slot != "":
			_goes_in(t.slot, v)
	_change("[" if place.k == "index" else place.get("id", place.get("name", "")))
	_is_in(_path(place), t.t, v)
	_out.append(s.merged({"target": t.n, "value": _fits(v, s.value, t.none)}.merged({"of_self": true} if _of_self(s.target) else {}), true))


func _for(s: Dictionary) -> void:
	var iter := _rw(s.iter)
	var type := _canon(s.type, _cls)
	var g := PurrLower.parse_generic(iter.t)
	var of: String = type if type != "" or g.is_empty() else g[1]
	var slot := "%s:%d:%s" % [_key, s.line, s.name]
	_scopes.append({})
	_change(s.name)
	_bind(s.name, of, slot)
	var body: Array = _looped(func() -> Dictionary:
		if types.has(of):
			_there[s.name] = 1
		return {"body": _block(s.body)}).body
	var each: String = s.name
	if _nullable(of, slot):   # The body puts null in the loop's name, which is a variable of its own then
		each = "%s__%d" % [s.name, s.line]
		body.push_front({"k": "var", "name": s.name, "type": of + "?", "value": {"k": "name", "id": each, "line": s.line, "col": s.col}, "line": s.line, "col": s.col})
	_out.append(s.merged({"iter": iter.n, "type": type, "name": each, "body": body}, true))
	_scopes.pop_back()
	_done = false


func _return(s: Dictionary) -> void:
	if s.value == null:
		_out.append(s if not _init_fn else s.merged({"value": {"k": "name", "id": "self__", "line": s.line, "col": s.col}}, true))
		return
	var r := _rw(s.value, true)
	_goes_in(_key, r)
	_out.append(s.merged({"value": _fits(r, s.value, _nullable(_ret, _key))}, true))


# `r` where a value that may (`nullable`) or may not be null goes. One that may be null goes in the second only where
# something said that it isn't (_maybe), or where Godot too stops at a null: `slot.count`, `slot.take(1)`
func _fits(r: Dictionary, at: Dictionary, nullable: bool) -> Dictionary:
	if r.none and not nullable:
		return r.plain if r.has("plain") else {"k": "data_some", "e": r.n, "type": r.t, "line": at.line, "col": at.col}
	return r.n


# The place `slot` is given `r`. What an empty array gave is kept as null only in a place that something asks: a line that just
# uses it is where Godot stops, and the match goes on with an empty one
func _goes_in(slot: String, r: Dictionary) -> void:
	var asked := _facts.has("asked:" + slot)
	if asked:
		_ask(r)
	if not types.has(r.t) and not r.nil or not _maybe(r):
		return
	if not r.taken:
		_null(slot)
	elif asked:
		_fact("null:" + slot)


# What the place `path`, of the type `t`, holds now
func _is_in(path: String, t: String, r: Dictionary) -> void:
	if path != "" and types.has(t) and (r.taken or not _maybe(r)):
		_there[path if r.sure or not r.none and r.slots.is_empty() else path + "?"] = 1


# Something asks whether `r` is null, so the places it comes from say so
func _ask(r: Dictionary) -> void:
	for slot: String in r.slots:
		_fact("asked:" + slot)


# Whether `r` may be null here, by what the lines before it asked
func _maybe(r: Dictionary) -> bool:
	return r.nil or r.none and not r.sure


# An array or a dictionary of objects holds no null. What an empty array gave goes in as an empty one, as everywhere that
# Godot's script would stop
func _whole(r: Dictionary, at: Dictionary, instead := "Leave it out.") -> Dictionary:
	if r.nil:
		_err(at, "PGD0126", "An element can't be null. " + instead)
	elif _maybe(r) and not r.taken:
		var said := _said_as(at)
		_err(at, "PGD0126", "%s may be null, and an element can't be. %s" % ["This" if said == "" else "`%s`" % said, "Put it in a local and ask first: `if one != null:`." if said == "" else "Ask first: `if %s != null:`." % said])
	return _fits(r, at, false)


# A place as it's written, for a message; "" for what isn't one
func _said_as(e: Dictionary) -> String:
	return _path(e).trim_prefix("self.")


# ---------------------------------------------------------------------------
# What isn't null here: _there has a path, or `path?` for what can only be null because an array was empty

# A place as one text: `self.held`, `slot.gem`, `self.slots[i]`; "" for what isn't one, as a property isn't, whose getter may
# give another each time
func _path(e: Dictionary) -> String:
	if e.k in ["name", "attr"] and lower.has_function(PurrGDParser.GETTER % e.get("id", e.get("name", ""))):
		return ""
	match e.k:
		"paren":
			return _path(e.e)
		"name":
			return e.id if e.id == "self" or not _look(e.id).is_empty() else "self." + e.id
		"attr":
			var of := _path(e.obj)
			return "%s.%s" % [of, e.name] if of != "" else ""
		"index":
			return _path_at(e.obj, e.index)
	return ""


func _path_at(obj: Dictionary, index: Dictionary) -> String:
	var of := _path(obj)
	var at := _path(index) if index.k in ["name", "attr"] else str(index.text) if index.k in ["num", "str"] else ""
	return "%s[%s]" % [of, at] if of != "" and at != "" else ""


# What `e` says is there if it comes out as `so`, as _there has it
func _asked(e: Dictionary, so: bool) -> Dictionary:
	match e.k:
		"paren":
			return _asked(e.e, so)
		"unary":
			return _asked(e.e, not so) if e.op in ["!", "not"] else {}
		"binary":
			if e.op in (["and", "&&"] if so else ["or", "||"]):
				return _asked(e.l, so).merged(_asked(e.r, so))
			if e.op in ["==", "!="] and "null" in [e.l.k, e.r.k]:
				return _one(_path(e.r if e.l.k == "null" else e.l), 1) if so == (e.op == "!=") else {}
			if e.op == "in":
				return _one(_path_at(e.r, e.l), 1) if so else {}
			return _asked_size(e, so)
		"call":
			var on: Dictionary = e.callee.obj if e.callee.k == "attr" else {}
			if e.callee.k == "name" and e.callee.id == "is_instance_valid" and e.args.size() == 1:
				return _one(_path(e.args[0]), 1) if so else {}
			if on.is_empty() or _path(on) == "":
				return {}
			if e.callee.name == "is_empty" and not so or e.callee.name == "size" and so:
				return _one(_path(on) + "#", 1)
			return _one(_path_at(on, e.args[0]), 1) if e.callee.name == "has" and so and e.args.size() == 1 else {}
	return _one(_path(e), 1).merged(_one(_path(e) + "#", 1)) if so and _path(e) != "" else {}


# `slots.size() > 2`, or `0 == slots.size()`: how many there are at least
func _asked_size(e: Dictionary, so: bool) -> Dictionary:
	var sized: Dictionary = e.l
	var number: Dictionary = e.r
	var op: String = e.op
	if sized.k == "num":
		sized = e.r
		number = e.l
		op = {"<": ">", ">": "<", "<=": ">=", ">=": "<="}.get(op, op)
	if number.k != "num" or not str(number.text).is_valid_int() or sized.k != "call" or sized.callee.k != "attr" or sized.callee.name != "size" or _path(sized.callee.obj) == "":
		return {}
	var n := str(number.text).to_int()
	if not so:
		op = {"<": ">=", ">": "<=", "<=": ">", ">=": "<", "==": "!=", "!=": "=="}.get(op, op)
	var least: int = {">": n + 1, ">=": n, "==": n, "!=": 1 if n == 0 else 0}.get(op, 0)
	return _one(_path(sized.callee.obj) + "#", least)


# A line goes on past `slot.count` only where there is a slot: Godot stops at it otherwise
func _was_there(e: Dictionary) -> void:
	if _path(e) != "":
		_there[_path(e)] = 1


static func _one(path: String, least: int) -> Dictionary:
	return {path: least} if least > 0 and not path.is_empty() and path != "#" else {}


# What's there after `e` came out as `so`, but for what has changed since `from`, as it was worked out
func _with(e: Dictionary, so: bool, from: int) -> Dictionary:
	var had := _there
	_there = had.duplicate()
	for path: String in _asked(e, so):
		_there[path] = maxi(_there.get(path, 0), _asked(e, so)[path])
	for what: String in _gone.slice(from):
		_drop(what, false)
	var out := _there
	_there = had
	return out


# What every one of these has
static func _in_all(ways: Array) -> Dictionary:
	var out := {}
	for one: String in ways[0] if not ways.is_empty() else {}:
		for path: String in [one] if one[-1] in "?#" else [one, one + "?"]:
			var least: int = ways.map(func(way: Dictionary) -> int: return way.get(path, way.get(path.trim_suffix("?"), 0))).min()
			if least > 0:
				out[path] = least
	return out


# A loop's body, by what's there however often it has run before: none of what the body itself changes
func _looped(run: Callable) -> Dictionary:
	var before := _there.duplicate()
	var from := _gone.size()
	var body: Dictionary = run.call()
	if before.is_empty() or _gone.size() == from:
		_there = before
		return body
	_there = before
	for what: String in _gone.slice(from):
		_drop(what, false)
	before = _there.duplicate()
	body = run.call()
	_there = before
	return body


# This function changes `what`: a name's own value, "[" an element, "#" how many an array has, "*" anything but a local
func _change(what: String) -> void:
	_drop(what, false)
	_gone.append(what)
	_note(what)


func _note(what: String) -> void:
	if not _sets.has(_key):
		_sets[_key] = {}
	if not _sets[_key].has(what):
		_sets[_key][what] = true
		_more = true


# `called`: by a function that's called, which can't give another value to a local
func _drop(what: String, called: bool) -> void:
	for path: String in _there.keys():
		var local := not "." in path and not "[" in path and not "#" in path
		if local and (called or what == "*"):
			continue
		if what == "*" or (what in ["[", "#"] and what in path) or what in path.replace("[", ".").replace("]", "").replace("#", "").replace("?", "").split("."):
			_there.erase(path)


# What the functions `keys` change is changed here too
func _ran(keys: Array) -> void:
	for key: String in keys:
		for what: String in _sets.get(key, {}).keys():
			_drop(what, true)
			_gone.append(what)
			_note(what)


# ---------------------------------------------------------------------------
# Expressions: {n: it written again, t: its type, "" where that isn't known, none: whether it may be null, nil: whether it's
# `null` itself, sure: whether something said it isn't null here, taken: whether it can only be null because an array was
# empty, slot: what _facts names the place by, slots: those of the places it may come from; and for what an array gives, plain:
# the same where it isn't empty}

func _r(n: Dictionary, t := "") -> Dictionary:
	return {"n": n, "t": t, "none": false, "nil": n.k == "null", "sure": false, "taken": false, "slot": "", "slots": []}


# `used`: nothing here asks whether it's null
func _rw(e: Dictionary, used := false) -> Dictionary:
	var r := _written(e)
	if types.has(r.t) and e.k in ["name", "attr", "call"] and r.slot != "":
		r.sure = _there.has(_path(e))
		r.taken = _there.has(_path(e) + "?") or not _facts.has("written:" + r.slot)
		r.slots = [] if r.sure else [r.slot]
	if not used:
		_ask(r)
	return r


func _written(e: Dictionary) -> Dictionary:
	match e.k:
		"paren":
			var r := _rw(e.e, true)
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
			var o := _rw(e.obj)
			var g := PurrLower.parse_generic(o.t)
			var one := _r(e.merged({"obj": o.n, "index": _rw(e.index).n}, true), g[-1] if not g.is_empty() else "")
			one["keyed"] = g.size() == 3
			return one
		"call":
			return _call(e)
		"array":
			var items: Array = e.items.map(_rw.bind(true))
			var t := _held_in(items)
			for i in items.size():
				items[i] = items[i].n if t == "" else _whole(items[i], e.items[i])
			return _r(e.merged({"items": items}, true), "Array[%s]" % t if t != "" else "")
		"dictionary":
			var keys: Array = e.pairs.map(func(pair: Array) -> Dictionary: return _rw(pair[0]))
			var values: Array = e.pairs.map(func(pair: Array) -> Dictionary: return _rw(pair[1], true))
			var t := _held_in(values)
			var pairs := []
			for i in keys.size():
				pairs.append([keys[i].n, values[i].n if t == "" else _whole(values[i], e.pairs[i][1])])
			return _r(e.merged({"pairs": pairs}, true), "Dictionary[%s, %s]" % [keys[0].t if keys[0].t != "" else "int", t] if t != "" else "")
		"lambda":
			if not e.has("value"):
				if _data != "":
					_err(e, "PGD0123", "A data class's function can't show anything: it has no node. Show it from the script's own function.")
				return _r(e)
			return _r(_lambda(e, [], ""))
		"await":
			return _r(e.merged({"e": _rw(e.e).n}, true))
		"num":
			return _r(e, "float" if e.is_float else "int")
		"str":
			return _r(e, "String")
		"bool":
			return _r(e, "bool")
	return _r(e)


# The type of a data class, or of what holds one, that a written array's elements have. "" for none
func _held_in(items: Array) -> String:
	for r in items:
		if not _held(r.t).is_empty():
			return r.t
	return ""


# A function given as a value, `func(s): return s.item == 3`, handed elements of the types `given` by the method `by`
func _lambda(e: Dictionary, given: Array, by: String) -> Dictionary:
	if e.k != "lambda" or not e.has("value"):
		if by == "map" and e.k == "name" and _functions(_cls, e.id).any(func(f: Array) -> bool: return _facts.has("written:%s.%s" % [f[0], f[1].name])):
			_err(e, "PGD0126", "`%s` may give null, and an element can't be. Loop over the array and append what isn't null." % e.id)
		return _rw(e).n
	_scopes.append({})
	var had := _there.duplicate()
	var from := _gone.size()
	for i in e.params.size():
		_drop(e.params[i].name, false)
		var t := _canon(e.params[i].type, _cls)
		_bind(e.params[i].name, given[i] if t == "" and i < given.size() else t, "")
	var value: Dictionary
	if by in ["map", "reduce"]:
		var r := _rw(e.value, true)
		value = _whole(r, e.value) if types.has(r.t) else r.n
	else:
		value = _truth(e.value) if by in ["filter", "any", "all", "find_custom"] else _rw(e.value).n
	_scopes.pop_back()
	_there = had
	for what: String in _gone.slice(from):
		_drop(what, false)
	return e.merged({"value": value}, true)


# A condition: an object is true where there is one
func _truth(e: Dictionary) -> Dictionary:
	var r := _rw(e)
	return _is_there(r, e, true) if types.has(r.t) else r.n


func _is_there(r: Dictionary, at: Dictionary, there: bool) -> Dictionary:
	if "#" in r.slot or (r.n.k == "call" and r.slot != "" and not r.has("made")):   # A parameter or a result that's asked can be null
		_fact("null:" + r.slot)
	if not r.none:
		return {"k": "bool", "value": there, "line": at.line, "col": at.col}
	return {"k": "data_there", "e": r.n, "there": there, "line": at.line, "col": at.col}


func _binary(e: Dictionary) -> Dictionary:
	if e.op in ["and", "or", "&&", "||"]:
		var from := _gone.size()
		var first := _truth(e.l)
		var had := _there
		_there = _with(e.l, e.op in ["and", "&&"], from)
		from = _gone.size()
		var second := _truth(e.r)
		_there = had
		for what: String in _gone.slice(from):
			_drop(what, false)
		return _r(e.merged({"l": first, "r": second}, true), "bool")
	var l := _rw(e.l)
	if e.op == "as":
		return l if types.has(l.t) else _r(e.merged({"l": l.n}, true), e.r.id if e.r.k == "name" else "")
	if e.op == "is":
		if types.has(l.t) and e.r.k == "name" and _canon(e.r.id, _cls) == l.t:
			return _r(_is_there(l, e, true), "bool")
		return _r(e.merged({"l": l.n}, true), "bool")
	var r := _rw(e.r)
	if e.op in ["==", "!="]:
		if l.nil and types.has(r.t) or r.nil and types.has(l.t):
			return _r(_is_there(r if l.nil else l, e, e.op == "!="), "bool")
		if not _held(l.t).is_empty() and not _held(r.t).is_empty() and not (types.has(l.t) and types.has(r.t)):
			_err(e, "PGD0126", "`%s` can't compare `%s`. Compare the elements in a `for` loop." % [e.op, l.t])
		elif types.has(l.t) and l.t == r.t and (l.none or r.none):   # Both null are the same, and one that is isn't the other
			return _r({"k": "call", "callee": {"k": "data_same", "same": e.op == "==", "type": l.t}, "args": [l.n, r.n], "line": e.line, "col": e.col}, "bool")
	elif e.op == "in" and (types.has(l.t) and l.none or l.nil and _held(r.t).size() > 0 and types.has(PurrLower.parse_generic(r.t)[-1])):
		return _r({"k": "call", "callee": {"k": "attr", "obj": r.n, "name": "has", "line": e.line, "col": e.col}, "args": [l.n], "may": true, "line": e.line, "col": e.col}, "bool")
	elif e.op == "in" and not _held(l.t).is_empty() and not types.has(l.t):
		_err(e, "PGD0126", "`in` can't compare `%s`. Compare the elements in a `for` loop." % l.t)
	var t: String = "bool" if e.op in ["==", "!=", "<", ">", "<=", ">=", "in"] else ("float" if "float" in [l.t, r.t] else l.t)
	return _r(e.merged({"l": l.n, "r": r.n}, true), r.t if e.op == "+" and not _held(r.t).is_empty() else t)


func _ternary(e: Dictionary) -> Dictionary:
	var from := _gone.size()
	var c := _truth(e.cond)
	var not_so := _with(e.cond, false, from)
	_there = _with(e.cond, true, from)
	var a := _rw(e.a, true)
	var after := _there
	_there = not_so
	var b := _rw(e.b, true)
	_there = _in_all([after, _there])
	var t: String = a.t if a.t != "" else b.t
	if _held(t).is_empty():
		return _r(e.merged({"cond": c, "a": a.n, "b": b.n}, true), t)
	var none: bool = types.has(t) and (a.none or b.none or a.nil or b.nil)
	var r := _r(e.merged({"cond": c, "a": _fits(a, e.a, none), "b": _fits(b, e.b, none), "data": t + ("?" if none else "")}, true), t)
	r.none = none
	r.sure = not _maybe(a) and not _maybe(b)
	r.taken = (a.taken or not _maybe(a)) and (b.taken or not _maybe(b))
	r.slots = a.slots + b.slots
	return r


func _name(e: Dictionary) -> Dictionary:
	var b := _look(e.id)
	if not b.is_empty():
		return _placed(e if e.id != "self" else e.merged({"id": "self__"}, true), b.type, b.slot)
	if _data != "" and types[_data].fields.has(e.id):
		return _attr({"k": "attr", "obj": {"k": "name", "id": "self", "line": e.line, "col": e.col}, "name": e.id, "line": e.line, "col": e.col})
	if e.id == "self":
		return _r(e, _cls)
	return _field(e, _cls, e.id)


# A place of the type `t`, which _facts names `slot`
func _placed(e: Dictionary, t: String, slot: String) -> Dictionary:
	var r := _r(e, t)
	r.slot = slot
	r.none = _nullable(t, slot)
	return r


# A field or a static variable of the class `cls`, read as `e`
func _field(e: Dictionary, cls: String, name: String) -> Dictionary:
	for c in _chain(cls):
		for f in _scripts[c].fields + _scripts[c].get("statics", []):
			if f.name == name:
				return _placed(e, f.get("of", f.type), "field:%s.%s" % [c, name])
	var getters := _functions(cls, PurrGDParser.GETTER % name)
	if getters.is_empty():
		return _r(e)
	_ran(getters.map(func(one: Array) -> String: return "%s.%s" % [one[0], one[1].name]))
	return _placed(e, getters[0][1].get("of", getters[0][1].ret), "%s.%s" % [getters[0][0], getters[0][1].name])


func _attr(e: Dictionary) -> Dictionary:
	if e.obj.k == "name" and _look(e.obj.id).is_empty():
		if e.obj.id == "self":
			return _field(e, _cls, e.name)
		if _scripts.has(e.obj.id):
			return _field(e, e.obj.id, e.name)
	var o := _rw(e.obj, true)
	if types.has(o.t):
		var f: Dictionary = types[o.t].fields.get(e.name, {})
		if f.is_empty():
			_err(e, "PGD0123", "`%s` has no field `%s`. Declare it in the class: `var %s := 0`." % [types[o.t].name, e.name, e.name])
			return _r(e)
		_was_there(e.obj)
		return _placed(e.merged({"obj": _fits(o, e, false)}, true), f.get("of", f.type), "data:%s.%s" % [o.t, e.name])
	if _scripts.has(o.t):
		return _field(e.merged({"obj": o.n}, true), o.t, e.name)
	return _r(e.merged({"obj": o.n}, true))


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
				return _r({"k": "data_make", "type": type, "fields": [], "line": e.line, "col": e.col}, type)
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
	var o := _rw(callee.obj, true)
	if types.has(o.t):
		_was_there(callee.obj)
		return _of_class(e, o.t, callee.name, [o], false)
	if o.t.begins_with("Array[") or o.t.begins_with("Dictionary["):
		return _of_list(e, o)
	if _scripts.has(o.t):
		var found := _functions(o.t, callee.name)
		if not found.is_empty():
			return _given(e, callee.merged({"obj": o.n}, true), found, [], e.args)
	var run := []   # (its type isn't known: any function of that name)
	for one: Array in _of_all().named.get(callee.name, []):
		run.append("%s.%s" % [one[0], one[1].name])
	var got := _builtin(e, callee.merged({"obj": o.n}, true))
	_ran(run)
	return got


# Every function a call of `name` on a node of `cls` may run: its class's or the nearest it inherits, then its children's
func _functions(cls: String, name: String) -> Array:
	var runs: Dictionary = _of_all().runs
	var key := "%s.%s" % [cls, name]
	if not runs.has(key):
		var out := []
		for c in _chain(cls):
			for f in _scripts[c].funcs:
				if f.name == name and out.is_empty():
					out.append([c, f])
		if not out.is_empty():
			for c in _all.under.get(cls, []):
				for f in _scripts[c].funcs:
					if f.name == name:
						out.append([c, f])
		runs[key] = out
	return runs[key]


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
			_err(a, "PGD0123", "`%s` can't take a `%s`. Hand it what it needs of it, such as `%s`." % [name, r.t, "slot.count" if types[_held(r.t)[0]].fields.is_empty() else "%s.%s" % [one.to_snake_case(), types[_held(r.t)[0]].fields.keys()[0]]])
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
	var keys := found.map(func(one): return "%s.%s" % [one[0], one[1].name])
	var rs := on + args.map(_rw.bind(true))
	var nodes := []
	for i in rs.size():
		var of: String = f.params[i].get("of", "") if i < f.params.size() else ""
		if i >= on.size() and types.has(of):
			for k in keys:
				_goes_in("%s#%d" % [k, i], rs[i])
		nodes.append(_fits(rs[i], args[i - on.size()] if i >= on.size() else e, _nullable(of, "%s#%d" % [keys[0], i])))
	_ran(keys)
	var r := _placed(e.merged({"callee": callee, "args": nodes, "on": on.size()}, true), f.get("of", f.ret), keys[0])
	if f.get("init", false):
		r["made"] = true
	return r


# ---------------------------------------------------------------------------
# The methods of an array or a dictionary

func _of_list(e: Dictionary, o: Dictionary) -> Dictionary:
	var name: String = e.callee.name
	var g := PurrLower.parse_generic(o.t)
	var elem: String = g[-1]
	if not _held(elem).is_empty():
		if name in SEARCHES and not (name in ["has", "erase"] if g.size() == 3 else types.has(elem) and name != "bsearch"):
			_err(e, "PGD0126", "`%s` can't compare `%s`. Compare the elements in a `for` loop." % [name, elem])
			return _r(e, "int")
		if name == "resize":
			_err(e, "PGD0126", "`resize` would leave nulls in the array. Add them one by one: `for i in 4: slots.append(%s.new())`." % elem)
			return _r(e)
		if g.size() == 3 and name == "get" and not e.args.is_empty() and e.args.size() < 3:
			var key: Dictionary = _rw(e.args[0]).n
			var other := _rw(e.args[1]) if e.args.size() > 1 else {}
			if other.is_empty() or other.nil or other.none:
				var got := _r({"k": "data_get", "obj": o.n, "index": key, "type": elem, "line": e.line, "col": e.col}, elem)
				got.none = types.has(elem)
				got.sure = _there.has(_path_at(e.callee.obj, e.args[0]))
				if not other.is_empty() and not other.nil:
					got.n["or"] = other.n
					got.sure = got.sure or not _maybe(other)
				return got
	if types.has(elem) and g.size() == 2 and name in SEARCHES and name != "bsearch" and not e.args.is_empty():
		var what := _rw(e.args[0])
		if what.nil or what.none:   # Null is in no array
			var rest: Array = e.args.slice(1).map(func(a: Dictionary) -> Dictionary: return _rw(a).n)
			_moved(e, name)
			return _r(e.merged({"callee": e.callee.merged({"obj": o.n}, true), "args": [what.n] + rest, "may": true}, true), "bool" if name in ["has", "erase"] else "int")
	var args := []
	for i in e.args.size():
		var a: Dictionary = e.args[i]
		if a.k == "lambda" or (PurrLowerLists.TAKES_FUNCTION.has(name) and i == 0):
			args.append(_lambda(a, [elem if e.args.size() == 1 else "", elem] if name == "reduce" else [elem, elem], name))
		else:
			args.append(_whole(_rw(a, true), a) if types.has(elem) else _rw(a).n)
	var r := _r(e.merged({"callee": e.callee.merged({"obj": o.n}, true), "args": args}, true), {"size": "int", "is_empty": "bool", "has": "bool", "find": "int",
		"count": "int", "find_custom": "int", "duplicate": o.t, "filter": o.t, "slice": o.t, "merged": o.t, "keys": "Array[%s]" % g[1], "values": "Array[%s]" % elem}.get(name, ""))
	var pops: bool = name in POPS or name == "reduce" and e.args.size() == 1
	if name in ["front", "back", "pick_random", "get", "get_or_add", "max", "min"] or pops:
		r.t = elem
	if pops and types.has(elem) and g.size() == 2:
		var on := _path(e.callee.obj)
		r["plain"] = r.n
		r.n = r.n.merged({"may": true}, true)
		r.none = true
		r.sure = on != "" and _there.get(on + "#", 0) > 0
		r.taken = true
	_moved(e, name)
	return r


# What a method of an array or a dictionary leaves there
func _moved(e: Dictionary, name: String) -> void:
	var on := _path(e.callee.obj) + "#"
	var had: int = _there.get(on, 0)
	if name in MOVES:
		_change("[")
		_change("#")
		had = 0 if name in ["clear", "resize", "assign"] else had if name in ["sort", "sort_custom", "shuffle", "reverse", "fill", "merge"] else had - 1
	elif name in ADDS and name != "append_array":
		had += 1
	if on != "#" and (had > 0 and (name in MOVES or name in ADDS)):
		_there[on] = had
