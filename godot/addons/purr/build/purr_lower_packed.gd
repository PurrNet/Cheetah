## A packed array and an `Array` are two types in Godot: one made of the other is a copy, `var b: PackedInt32Array = a`, and so is
## `PackedInt32Array(b)`. Purr has one list for both, where a second name is the same list, so what makes one of the other here is
## written as the copy it is, `a.duplicate()`, before a function is lowered. Only for a game that names a packed array.
@tool
class_name PurrLowerPacked
extends RefCounted

# Methods that put an element in what they're called on: which argument that is
const PUTS := {"append": 0, "push_back": 0, "push_front": 0, "fill": 0, "insert": 1, "get_or_add": 1, "set": 1}

var lower: PurrLower
var _scripts := {}   # class: its script, parsed
var _functions := {} # a function's name: every one of the game's called that
var _cls := ""       # the class whose function is being read
var _ret := ""       # ...and what it returns
var _scopes: Array = []


func prepare(l: PurrLower, scripts: Array) -> void:
	lower = l
	for c in scripts:
		_scripts[c.name] = c
		for f in c.funcs:
			if not _functions.has(f.name):
				_functions[f.name] = []
			_functions[f.name].append(f)
	for c in scripts:
		_cls = c.name
		for f in c.funcs:
			if not f.read:
				continue
			_ret = f.get("of", f.ret)
			_scopes = [{}]
			for p in f.params:
				_scopes[0][p.name] = p.get("of", p.type)
			_block(f.body)


# ---------------------------------------------------------------------------
# Statements

func _block(stmts: Array) -> void:
	_scopes.append({})
	for s in stmts:
		_statement(s)
	_scopes.pop_back()


func _statement(s: Dictionary) -> void:
	match s.k:
		"var":
			if s.value != null:
				_read(s.value)
			_scopes.back()[s.name] = s.type.trim_suffix("?") if s.type != "" else _type(s.value) if s.value != null else ""
			if s.value != null:
				s.value = _as(s.value, _scopes.back()[s.name])
		"assign":
			_read(s.target)
			_read(s.value)
			if s.op == "=":
				s.value = _as(s.value, _type(s.target))
		"return":
			if s.value != null:
				_read(s.value)
				s.value = _as(s.value, _ret)
		"for":
			_read(s.iter)
			_scopes.append({s.name: s.type if s.type != "" else _element(_type(s.iter))})
			_block(s.body)
			_scopes.pop_back()
		"if":
			for br in s.branches:
				_read(br[0])
				_block(br[1])
			if s.else_body != null:
				_block(s.else_body)
		"while":
			_read(s.cond)
			_block(s.body)
		"match":
			_read(s.subject)
			for b in s.branches:
				_scopes.append({})
				_names_of(b.patterns, _type(s.subject))
				if b.guard != null:
					_read(b.guard)
				_block(b.body)
				_scopes.pop_back()
		_:
			_read(s)


func _names_of(patterns: Array, type: String) -> void:
	for p in patterns:
		if p.get("k", "") == "bind":
			_scopes.back()[p.name] = type
		_names_of(p.get("items", []), _element(type))


# ---------------------------------------------------------------------------
# What a call, a list or a dictionary in an expression is given

func _read(node) -> void:
	if node is Array:
		for part in node:
			_read(part)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "lambda":
		_scopes.append({})
		for p in node.params:
			_scopes.back()[p.name] = p.get("type", "")
		if node.has("body") and node.body is Array:
			_block(node.body)
		if node.has("value"):
			_read(node.value)
		_scopes.pop_back()
		return
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_read(node[key])
	if node.get("k", "") == "call":
		_call(node)


func _call(e: Dictionary) -> void:
	var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	if e.callee.k == "name" and PurrLower.PACKED_ARRAYS.has(name):
		if e.args.size() == 1 and _kept(e.args[0]):
			e.args[0] = _copy(e.args[0])
		return
	var takes := _function(e)
	if not takes.is_empty():
		for i in mini(e.args.size(), takes.params.size()):
			e.args[i] = _as(e.args[i], takes.params[i].get("of", takes.params[i].type))
	elif e.callee.k == "attr" and PUTS.has(name) and e.args.size() > PUTS[name]:
		e.args[PUTS[name]] = _as(e.args[PUTS[name]], _element(_type(e.callee.obj)))


# `e` where one of the type `to` goes: a copy of it where it's of the other kind
func _as(e: Dictionary, to: String) -> Dictionary:
	match e.k:
		"paren", "data_some":
			e.e = _as(e.e, to)
			return e
		"ternary":
			e.a = _as(e.a, to)
			e.b = _as(e.b, to)
			return e
		"array":
			e.items = e.items.map(_as.bind(_element(to)))
			return e
		"dictionary":
			for pair in e.pairs:
				pair[1] = _as(pair[1], _element(to))
			return e
	var from := _type(e)
	return _copy(e) if _kept(e) and _is_array(from) and _is_array(to) and _packed(from) != _packed(to) else e


static func _copy(e: Dictionary) -> Dictionary:
	var at := {"line": e.get("line", 0), "col": e.get("col", 0)}
	return at.merged({"k": "call", "callee": at.merged({"k": "attr", "obj": e, "name": "duplicate"}), "args": []})


static func _packed(type: String) -> bool:
	return PurrLower.PACKED_ARRAYS.has(type)


static func _is_array(type: String) -> bool:
	return _packed(type) or type == "Array" or type.begins_with("Array[")


# Whether something has the array that `e` gives: it isn't made there
func _kept(e: Dictionary) -> bool:
	e = PurrLowerLists.written(e)
	if e.k == "ternary":
		return _kept(e.a) or _kept(e.b)
	if e.k != "call":
		return e.k in ["name", "attr", "index", "data_get", "data_some"]
	return not _function(e).is_empty() or e.callee.k == "attr" and e.callee.name in PurrLowerOrder.TAKES


# ---------------------------------------------------------------------------
# Types, as a script writes them

func _type(e: Dictionary) -> String:
	match e.k:
		"paren", "number", "data_some":
			return _type(e.e)
		"name":
			for i in range(_scopes.size() - 1, -1, -1):
				if _scopes[i].has(e.id):
					return _scopes[i][e.id]
			return _cls if e.id == "self" else _field(_cls, e.id)
		"attr":
			return _field(e.obj.id if e.obj.k == "name" and _scripts.has(e.obj.id) else _type(e.obj), e.name)
		"index", "data_get":
			return _element(_type(e.obj))
		"ternary":
			var a := _type(e.a)
			return a if a != "" else _type(e.b)
		"binary":
			return _type(e.l) if e.op == "+" else ""
		"array":
			return "Array"
		"data_make":
			return e.type
		"call":
			var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
			if e.callee.k == "name" and PurrLower.PACKED_ARRAYS.has(name):
				return name
			var gives := _function(e)
			if not gives.is_empty():
				return gives.get("of", gives.ret).trim_suffix("?")
			if e.callee.k == "attr" and name in PurrLowerOrder.LIKE:
				return _type(e.callee.obj)
			if e.callee.k == "attr" and name in PurrLowerOrder.TAKES:
				return _element(_type(e.callee.obj))
	return ""


static func _element(type: String) -> String:
	var g := PurrLower.parse_generic(type)
	return g[-1] if not g.is_empty() else ""


# The type of the field `name` of what is of the type `type`: of any of that name where that isn't known
func _field(type: String, name: String) -> String:
	var data: Dictionary = lower.data.types.get(type.trim_suffix("?"), {})
	if not data.is_empty():
		return _declared(data.fields.get(name, {}))
	var cls := type
	var seen := {}
	while _scripts.has(cls) and not seen.has(cls):
		seen[cls] = true
		for f in _scripts[cls].fields + _scripts[cls].get("statics", []):
			if f.name == name:
				return _declared(f)
		for f in _scripts[cls].funcs:
			if f.name == PurrGDParser.GETTER % name:
				return f.get("of", f.ret)
		cls = _scripts[cls].extends
	return ""


func _declared(f: Dictionary) -> String:
	var type: String = f.get("of", f.get("type", ""))
	return type if type != "" or f.get("value") == null else _type(f.value)


# The game's function that a call runs, {} for none: its class's, or the nearest it inherits, or else any of that name
func _function(e: Dictionary) -> Dictionary:
	var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	if not _functions.has(name):
		return {}
	var cls := _cls
	if e.callee.k == "attr" and not (e.callee.obj.k == "name" and e.callee.obj.id in ["self", "super"]):
		cls = e.callee.obj.id if e.callee.obj.k == "name" and _scripts.has(e.callee.obj.id) else _type(e.callee.obj)
		if _is_array(cls) or cls.begins_with("Dictionary"):
			return {}
	var seen := {}
	while _scripts.has(cls) and not seen.has(cls):
		seen[cls] = true
		for f in _scripts[cls].funcs:
			if f.name == name:
				return f
		cls = _scripts[cls].extends
	return _functions[name][0]
