## A packed array and an `Array` are two types in Godot, and one given where the other goes is a copy: `var b: PackedInt32Array = a`.
## Purr has one list for both, where a second name is the same list, so the copy is written, `a.duplicate()`, before a function is
## lowered. Every place that gives a value to a type asks `_given`, and nothing else decides it: a local, an assignment, a return,
## an argument, an element of what's written there or put in by a method. What a name without a type holds is gathered first, over
## the whole game, until nothing new is found. Only for a game that names a packed array.
##
## Godot makes a Packed array of an `Array` anywhere one with that type goes, and an `Array[int]` of a Packed one only for a call's
## argument. `as` makes a Packed array anew, of whatever it's given.
@tool
class_name PurrLowerPacked
extends RefCounted

# Methods that put an element in what they're called on: which argument that is
const PUTS := {"append": 0, "push_back": 0, "push_front": 0, "fill": 0, "insert": 1, "get_or_add": 1, "set": 1}
# ...and those that put another's elements there
const POURS := ["append_array", "assign", "merge", "merged"]
# Those that give an element: what has it still has it, but for the ones that take it out
const GIVES := ["front", "back", "pick_random", "pop_back", "pop_front", "pop_at", "get", "get_or_add", "max", "min", "reduce"]
const LIKE := ["duplicate", "slice", "filter", "merged"]
const NUMBERS := ["size", "find", "rfind", "count", "find_custom", "bsearch", "is_empty", "has", "has_all", "any", "all", "hash"]
const ROUNDS := 12
# A type that can't be told, or that is two at once. "" is one of which nothing is known yet
const MIXED := "?"
# Before what an array or a dictionary without a type holds, `[a]`: it takes anything, and makes nothing another
const ANY := "~"

var lower: PurrLower
var _scripts := {}   # class: its script, parsed
var _functions := {} # a function's name: every one of the game's called that, as [its class, it]
var _held := {}      # a name without a type, by where it's declared: the type of what it's given
var _more := false   # ...and whether this round found another
var _saying := false # the last round, which writes
var _cls := ""       # the class whose function is being read
var _in := ""        # ...the function
var _ret := ""       # ...and what it returns
var _here := []      # the Packed arrays the game names
var _having := {}    # a field's name: the classes that have one of that name, each with it or with the function that gives it
var _scopes: Array = []   # name: [its type, what _held has it by, whether it was declared with `:=`]


func prepare(l: PurrLower, scripts: Array, texts: Array) -> void:
	lower = l
	_here = PurrLower.PACKED_ARRAYS.keys().filter(func(type: String) -> bool: return texts.any(func(text: String) -> bool: return type in text))
	for c in scripts:
		_scripts[c.name] = c
		for f in c.funcs:
			if not _functions.has(f.name):
				_functions[f.name] = []
			_functions[f.name].append([c.name, f])
	for c in _scripts.values():
		for f in c.fields + c.get("statics", []) + c.consts:
			_has_field(f.name, c.name, f)
		for f in c.funcs:
			if f.name.begins_with(GIVEN_BY[0]) and f.name.ends_with(GIVEN_BY[1]):
				_has_field(f.name.trim_prefix(GIVEN_BY[0]).trim_suffix(GIVEN_BY[1]), c.name, {"given_by": f})
	for i in ROUNDS:
		_more = false
		_round()
		if not _more:
			break
	_saying = true
	_round()


static var GIVEN_BY := PurrGDParser.GETTER.split("%s")


func _has_field(name: String, cls: String, f: Dictionary) -> void:
	if not _having.has(name):
		_having[name] = {}
	if not _having[name].has(cls):
		_having[name][cls] = f


func _round() -> void:
	for c in _scripts.values():
		lower._file = c.file
		_cls = c.name
		_in = ""
		_scopes = [{}]
		for f in c.fields + c.get("statics", []) + c.consts:
			_first(f)
		for f in c.funcs:
			if not f.read:
				continue
			_in = f.name
			_ret = f.get("of", f.ret)
			_scopes = [{}]
			for i in f.params.size():
				_first(f.params[i])
				_name(f.params[i].name, _type_of_param(c.name, f, i), _param(c.name, f, i) if f.params[i].type == "" else "")
			_block(f.body)
	for d: Dictionary in lower.data.types.values():
		_cls = d.owner
		_scopes = [{}]
		for f: Dictionary in d.fields.values():
			_first(f)


# A field's or a parameter's first value
func _first(f: Dictionary) -> void:
	var key := "default" if f.has("default") else "value"
	if f.get(key) is Dictionary:
		_read(f[key])
		f[key] = _given(f[key], f.get("of", f.type))


func _name(name: String, type: String, slot := "") -> void:
	_scopes.back()[name] = [type.trim_suffix("?") if type != MIXED else type, slot, false]


# A name without a type declared at `at`: what it was found to be given
func _untyped(name: String, at: Dictionary, given: String, inferred := false) -> void:
	var slot := "%s.%s:%d:%d:%s" % [_cls, _in, at.get("line", 0), at.get("col", 0), name]
	_hold(slot, given)
	_name(name, _held[slot], slot)
	_scopes.back()[name][2] = inferred


func _hold(slot: String, given: String) -> void:
	var had: String = _held.get(slot, "")
	var now := _both(had, given)
	if now.length() > 200:   # (one that holds itself)
		now = MIXED
	if now != had:
		_more = true
	_held[slot] = now


func _param(cls: String, f: Dictionary, i: int) -> String:
	return "%s.%s#%d" % [cls, f.name, i]


func _type_of_param(cls: String, f: Dictionary, i: int) -> String:
	var type: String = f.params[i].get("of", f.params[i].type)
	return type if type != "" else _held.get(_param(cls, f, i), "")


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
			if s.type in ["", "Array", "Dictionary"]:
				_untyped(s.name, s, _type(s.value) if s.value != null else "", s.get("inferred", false) or s.type != "")
				if s.value != null:
					_named_too(s.value, _look(s.name)[0])
			else:
				_name(s.name, s.type)
				if s.value != null:
					s.value = _given(s.value, s.type)
		"assign":
			_read(s.target)
			_read(s.value)
			var held := _look(s.target.id) if s.target.k == "name" else []
			if s.op == "+=":
				s.value = _poured(s.value, _type(s.target))
				_pour(s.target, s.value)
			elif s.op == "=" and not held.is_empty() and held[1] != "":
				if held[2]:   # (of the type of its first value, whatever it's given)
					s.value = _given(s.value, held[0], true)
				if not held[2] or not _packed(held[0]) and not _packed(_type(s.value)):
					_hold(held[1], _type(s.value))
					_named_too(s.value, held[0])
			elif s.op == "=":
				s.value = _given(s.value, _place(s.target))
				_put(s.target, _type(s.value))
				_named_too(s.value, _type(s.target))
		"return":
			if s.value != null:
				_read(s.value)
				s.value = _given(s.value, _ret)
		"for":
			_read(s.iter)
			_scopes.append({})
			var each := _element(_type(s.iter))
			if s.type == "":
				_untyped(s.name, s, each)
				_named_too({"k": "index", "obj": s.iter}, _look(s.name)[0])
			else:
				_name(s.name, s.type)
				_each_as(s, each)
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


# `for row: PackedInt32Array in rows`: each is made one as its turn comes
func _each_as(s: Dictionary, each: String) -> void:
	if not _saying or not _packed(s.type) or each == s.type:
		return
	if PurrLowerLists.written(s.iter).k == "array":
		s.iter = _given(s.iter, "Array[%s]" % s.type)
		return
	var at := {"line": s.line, "col": s.col}
	var one := {"k": "name", "id": s.name + "__given"}.merged(at)
	_scopes.append({one.id: [each, "", false]})
	var made := _given(one, s.type)
	_scopes.pop_back()
	if made == one:
		return
	s.body.push_front({"k": "var", "name": s.name, "type": s.type, "value": made}.merged(at))
	s.name = one.id
	s.type = ""
	_name(one.id, each)


func _names_of(patterns: Array, type: String) -> void:
	for p in patterns:
		if p.get("k", "") == "bind":
			_untyped(p.name, p, type)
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
	var k: String = node.get("k", "")
	if k == "lambda":
		_scopes.append({})
		for p in node.params:
			_name(p.name, lower.data._canon(p.type, _cls)) if p.type != "" else _untyped(p.name, p, "")
		if node.has("value"):
			_read(node.value)
			node.value = _given(node.value, node.ret)
		_scopes.pop_back()
		return
	if k == "call" and node.callee.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(node.callee.name) and not node.args.is_empty():
		_read(node.callee.obj)
		_function_given(node)
	else:
		for key in node:
			if node[key] is Array or node[key] is Dictionary:
				_read(node[key])
	if k == "call":
		_call(node)
	elif k == "binary" and node.op == "as" and node.r.k == "name" and _packed(node.r.id) and _saying and _kept(node.l):
		node.l = _copy(node.l, node.r.id)
	elif k == "data_make":
		var data: Dictionary = lower.data.types.get(node.type, {})
		for pair in node.fields:
			pair[1] = _given(pair[1], _declared(data.fields.get(pair[0], {})))


# `rows.map(func(row): return row)`: the function is handed the elements
func _function_given(e: Dictionary) -> void:
	var each := _element(_type(e.callee.obj))
	var fn: Dictionary = e.args[0]
	var takes := []
	var named := _own(fn.id) if fn.k == "name" else []
	if fn.k == "lambda":
		_scopes.append({})
		for i in fn.params.size():
			var p: Dictionary = fn.params[i]
			var given := each if not (e.callee.name == "reduce" and i == 0 and e.args.size() > 1) else _both(each, _type(e.args[1]))
			if p.type == "":
				_untyped(p.name, p, given)
				_named_too({"k": "index", "obj": e.callee.obj}, _look(p.name)[0])
			takes.append(p.type)
			if p.type != "":
				_name(p.name, lower.data._canon(p.type, _cls))   # (`one: Price`, a class in this script)
		if fn.has("value"):
			_read(fn.value)
			fn.value = _given(fn.value, fn.ret)
			fn["gives"] = lower.data._canon(fn.ret, _cls) if fn.ret != "" else _type(fn.value)
		_scopes.pop_back()
	elif not named.is_empty():
		takes = named[1].params.map(func(p: Dictionary) -> String: return p.type)
		fn["gives"] = named[1].get("of", named[1].ret)
	for rest in e.args.slice(1):
		_read(rest)
	for type: String in takes:
		if _is_array(type) and _is_array(each) and _packed(type) != _packed(each) or _is_array(type) and each == MIXED:
			if e.callee.name == "map" and not _packed(each) and each != MIXED:
				e.callee.obj = _poured(e.callee.obj, "Array[%s]" % type)
			elif not fn.has("value") or not _only_reads(fn.value) or _kept(fn.value) and (_is_array(fn.gives) or fn.gives == MIXED):
				_unsure(e.args[0], type)
			return


# Whether what is worked out calls nothing that could keep or change what it's handed
func _only_reads(node: Variant) -> bool:
	if node is Dictionary and node.get("k", "") == "call":
		if not _run_by(node).is_empty() or node.callee.k == "attr" and node.callee.name in PurrLower.MUTATING_METHODS:
			return false
	return not (node is Array or node is Dictionary) or (node if node is Array else node.values()).all(_only_reads)


func _call(e: Dictionary) -> void:
	var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	if e.callee.k == "name" and _functions.get(name, []).is_empty() and (_packed(name) or name == "Array"):
		if not _saying or e.args.size() != 1:
			return
		if _packed(name) and _kept(e.args[0]):
			e.args[0] = _copy(e.args[0], name)
		elif name == "Array" and _packed(_type(e.args[0])):
			e.merge(_copy(e.args[0], _type(e)), true)
		return
	var runs := _run_by(e)
	if not runs.is_empty():
		for i in mini(e.args.size(), runs[0][1].params.size()):
			var type := ""
			for one in runs:
				if i < one[1].params.size():
					if one[1].params[i].type == "":
						_hold(_param(one[0], one[1], i), _type(e.args[i]))
					type = _both(type, _type_of_param(one[0], one[1], i))
			e.args[i] = _given(e.args[i], type, runs[0][1].params[i].type != "")
		return
	if e.callee.k != "attr":
		return
	var on := _type(e.callee.obj)
	if PUTS.has(name) and e.args.size() > PUTS[name]:
		var at: int = PUTS[name]
		e.args[at] = _given(e.args[at], _takes(on))
		_put(e.callee.obj, _holding(on, _type(e.args[at])))
	elif name in POURS and e.args.size() > 0:
		e.args[0] = _poured(e.args[0], on)
		_pour(e.callee.obj, e.args[0])


# ---------------------------------------------------------------------------
# The one question: a value given where one of the type `to` goes

# `e` where one of the type `to` goes: a copy of it where Godot makes one of the other kind there. `handed`: as an argument
func _given(e: Dictionary, to: String, handed := false) -> Dictionary:
	to = to.trim_suffix("?") if to != MIXED else to
	if not _is_array(to) and not to.begins_with("Dictionary") and to != MIXED:
		return e
	match e.k:
		"paren", "data_some":
			e.e = _given(e.e, to, handed)
			return e
		"ternary":
			e.a = _given(e.a, to, handed)
			e.b = _given(e.b, to, handed)
			return e
		"array":
			e.items = e.items.map(_given.bind(_takes(to)))
			return e
		"dictionary":
			for pair in e.pairs:
				pair[1] = _given(pair[1], _takes(to))
			return e
	var from := _type(e)
	if not _saying or not _kept(e) or from == to and to != MIXED or not (_packed(to) or to == MIXED and _is_array(from) or handed and _is_packable(to)):
		return e
	if to == MIXED:
		return _unsure(e, to)
	if e.k == "call" and e.callee.k == "attr" and e.callee.name == "get" and e.args.size() == 2 and from == MIXED:
		return _got(e, to, handed)
	if _is_array(from):
		return _copy(e, to) if _packed(from) != _packed(to) else e
	return _unsure(e, to) if from in ["", MIXED] else e


# `lists.get(3, other)`: what's there or the other, which are of two kinds
func _got(e: Dictionary, to: String, handed: bool) -> Dictionary:
	var there := _element(_type(e.callee.obj))
	if not _is_array(there):
		return _unsure(e, to)
	if _packed(there) == _packed(to):
		e.args[1] = _given(e.args[1], to, handed)
		return e
	return _copy(e, to) if not _kept(e.args[1]) else _unsure(e, to)


# `e`, whose elements go in one of the type `to`: `rows.append_array(e)`. Each is made one of the other kind
func _poured(e: Dictionary, to: String) -> Dictionary:
	var of := _takes(to)
	if not _packed(of) or not _saying:
		return e
	if PurrLowerLists.written(e).k in ["array", "dictionary", "ternary"]:
		return _given(e, to)
	var from := _element(_type(e))
	if from == of or not (_is_array(from) or from in ["", MIXED]):
		return e
	return _copy(e, to, true) if _is_array(from) and not _packed(from) else _unsure(e, to)


# The elements of `e` are put in `place`
func _pour(place: Dictionary, e: Dictionary) -> void:
	if not _packed(_type(place)):
		_put(place, _holding(_type(place), _element(_type(e))))


# What's found out about a name without a type by something of it: `lists[0].append(row)` tells what `lists` holds
func _put(place: Dictionary, type: String) -> void:
	if type == "":
		return
	match place.k:
		"paren":
			_put(place.e, type)
		"name":
			var held := _look(place.id)
			if not held.is_empty() and held[1] != "" and (held[0] in ["", MIXED] or ANY in held[0]):   # (one with a type only takes that)
				_hold(held[1], type)
		"index":
			_put(place.obj, _holding(_type(place.obj), type))
		"call":
			if place.callee.k == "attr" and place.callee.name in GIVES:
				_put(place.callee.obj, _holding(_type(place.callee.obj), type))
		"ternary":
			_put(place.a, type)
			_put(place.b, type)


# What `e` gives has another name now, of the type `type`: what's put in it by that name is put in it here
func _named_too(e: Dictionary, type: String) -> void:
	var of := _type(e)
	if of.contains(ANY) and (type == MIXED or type.contains(ANY)):
		_put(e, _holding(of, _element(type)))


# An array or a dictionary, as `what` is one, that holds `of`. "" where it isn't known which
static func _holding(what: String, of: String) -> String:
	var any := "" if what.contains("[") and not what.contains(ANY) else ANY
	return "Dictionary[?, %s%s]" % [any, of] if what.begins_with("Dictionary") else "Array[%s%s]" % [any, of] if what.begins_with("Array") else ""


# Which of the two it is can't be told, and one of them would be a copy
func _unsure(e: Dictionary, to: String) -> Dictionary:
	if _saying:
		lower._error(e.get("line", 1), e.get("col", 1), "PGD0139", "This can be an `Array` or a `%s`, and Godot copies only one of them here. Use a variable of its own for each." % (to if _packed(to) else "Packed array"))
	return e


# ...of the type `to`
static func _copy(e: Dictionary, to: String, deep := false) -> Dictionary:
	var at := {"line": e.get("line", 0), "col": e.get("col", 0)}
	return at.merged({"k": "call", "callee": at.merged({"k": "attr", "obj": e, "name": "duplicate"}), "makes": to,
		"args": [at.merged({"k": "bool", "value": true})] if deep else []})


static func _packed(type: String) -> bool:
	return PurrLower.PACKED_ARRAYS.has(type)


static func _is_array(type: String) -> bool:
	return _packed(type) or type == "Array" or type.begins_with("Array[")


# Whether there is a Packed array of what an array of this type holds
func _is_packable(type: String) -> bool:
	return _here.any(func(packed: String) -> bool: return type == "Array" or type == PurrLower.PACKED_ARRAYS[packed][1])


# Whether something has the array that `e` gives: it isn't made there
func _kept(e: Dictionary) -> bool:
	e = PurrLowerLists.written(e)
	match e.k:
		"ternary":
			return _kept(e.a) or _kept(e.b)
		"await":
			return _kept(e.e)
		"binary":
			return e.op == "as" and not (e.r.k == "name" and _packed(e.r.id)) and _kept(e.l)
		"call":
			var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
			return not _run_by(e).is_empty() or e.callee.k == "attr" and name in GIVES or name == "Array" and e.args.size() == 1 and _kept(e.args[0])
	return e.k in ["name", "attr", "index", "data_get", "data_some"]


# ---------------------------------------------------------------------------
# Types, as a script writes them, and with what an array without a type holds: `[a]` is an `Array[Array[int]]`

func _type(e: Dictionary) -> String:
	match e.k:
		"paren", "number", "data_some", "await":
			return _type(e.e)
		"null":
			return ""
		"num":
			return "float" if e.is_float else "int"
		"str":
			return "String"
		"bool", "data_there", "data_same":
			return "bool"
		"name":
			var held := _look(e.id)
			if not held.is_empty():
				return held[0]
			return _cls if e.id == "self" else _field(_cls, e.id)
		"attr":
			var on: String = e.obj.id if e.obj.k == "name" and _look(e.obj.id).is_empty() and _scripts.has(e.obj.id) else _type(e.obj)
			return _element(on) if on.begins_with("Dictionary") else _field(on, e.name)
		"index":
			return _element(_type(e.obj))
		"data_get":
			return _both(_element(_type(e.obj)), _type(e["or"]) if e.get("or") is Dictionary else "")
		"ternary":
			return _both(_type(e.a), _type(e.b))
		"unary":
			return "bool" if e.op in ["!", "not"] else _type(e.e)
		"binary":
			if e.op == "as":
				return e.r.id if e.r.k == "name" else MIXED
			return _both(_type(e.l), _type(e.r)) if e.op in ["+", "-", "*", "/", "%"] else "bool"
		"array":
			var of := ""
			for item in e.items:
				of = _both(of, _type(item))
			return "Array[%s%s]" % [ANY, of]
		"dictionary":
			var of := ""
			for pair in e.pairs:
				of = _both(of, _type(pair[1]))
			return "Dictionary[?, %s%s]" % [ANY, of]
		"data_make":
			return e.type
		"call":
			return e.makes if e.has("makes") else _type_given(e)
	return MIXED


func _type_given(e: Dictionary) -> String:
	var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	var runs := _run_by(e)
	if not runs.is_empty():
		var gives := ""
		for one in runs:
			gives = _both(gives, one[1].get("of", one[1].ret).trim_suffix("?"))
		return gives if gives != "" else MIXED
	if e.callee.k == "name":
		if _packed(name):
			return name
		if name == "Array" and e.args.size() == 1:
			return "Array[%s%s]" % [ANY, _element(_type(e.args[0]))] if _packed(_type(e.args[0])) else _type(e.args[0])
		return "Array[int]" if name == "range" else name if name in PurrLower.TYPES else MIXED
	var on := _type(e.callee.obj)
	if name in LIKE:
		return on
	if name in NUMBERS:
		return "int"
	if name in GIVES:
		var of := _element(on)
		return _both(of, _type(e.args[-1])) if name == "get" and e.args.size() == 2 or name == "reduce" and e.args.size() == 2 else of
	match name:
		"values":
			return "Array[%s%s]" % ["" if _takes(on) != "" else ANY, _element(on)]
		"keys":
			return "Array[%s%s]" % [ANY, PurrLower.parse_generic(on)[1] if on.begins_with("Dictionary[") else MIXED]
		"map":
			return "Array[%s%s]" % [ANY, e.args[0].get("gives", MIXED) if e.args.size() == 1 else MIXED]
	return MIXED


# The type of what is of the one type or the other: MIXED where that's two of them
static func _both(a: String, b: String) -> String:
	if a == b or b == "":
		return a
	if a == "":
		return b
	for of in ["Array", "Dictionary"]:
		if a.begins_with(of) and b.begins_with(of):
			var typed := not a.contains(ANY) or not b.contains(ANY)   # (and the one isn't the other)
			return _holding(of, MIXED if typed else _both(_element(a), _element(b)))
	return MIXED


static func _element(type: String) -> String:
	if type == MIXED:
		return MIXED
	if _packed(type):
		return PurrLower.PACKED_ARRAYS[type][1].trim_prefix("Array[").trim_suffix("]")
	var g := PurrLower.parse_generic(type)
	return g[-1].trim_prefix(ANY) if not g.is_empty() else ""


# The type that what is put in one of the type `type` is made of: "" where it stays what it is
static func _takes(type: String) -> String:
	var g := PurrLower.parse_generic(type)
	return "" if g.is_empty() or g[-1].begins_with(ANY) else g[-1]


# [the type of the local or the parameter `name`, what _held has it by], [] where there is none
func _look(name: String) -> Array:
	for i in range(_scopes.size() - 1, -1, -1):
		if _scopes[i].has(name):
			return _scopes[i][name]
	return []


# The type of the place `e`, of which what it's given is made: "" for none
func _place(e: Dictionary) -> String:
	match e.k:
		"paren":
			return _place(e.e)
		"index":
			return _takes(_type(e.obj))
		"attr":
			var on := _type(e.obj)
			if on.begins_with("Dictionary"):
				return _takes(on)
	var type := _type(e)
	return type if type != MIXED or e.k == "attr" and _having.get(e.name, {}).keys().any(func(cls: String) -> bool: return _field_of(cls, e.name) != "") else ""


# The type of the field `name` of what is of the type `type`: of every one of that name where that isn't known
func _field(type: String, name: String) -> String:
	var data: Dictionary = lower.data.types.get(type.trim_suffix("?"), {})
	if not data.is_empty():
		return _declared(data.fields.get(name, {}))
	var cls := type
	var seen := {}
	while _scripts.has(cls) and not seen.has(cls):
		seen[cls] = true
		var found := _field_of(cls, name)
		if found != "":
			return found
		cls = _scripts[cls].extends
	if type == _cls or not type in ["", MIXED]:
		return MIXED
	var any := ""
	for its: String in _having.get(name, {}):
		any = _both(any, _field_of(its, name))
	return any if any != "" else MIXED


func _field_of(cls: String, name: String) -> String:
	var f: Dictionary = _having.get(name, {}).get(cls, {})
	return "" if f.is_empty() else f.given_by.get("of", f.given_by.ret) if f.has("given_by") else _declared(f)


func _declared(f: Dictionary) -> String:
	var type: String = f.get("of", f.get("type", ""))
	return type.trim_suffix("?") if type != "" else _type(f.value) if f.get("value") is Dictionary else MIXED


# The game's functions that a call may run, as [its class, it]: its class's, or the nearest it inherits, or else all of that name
func _run_by(e: Dictionary) -> Array:
	var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	if not _functions.has(name):
		return []
	var cls := _cls
	if e.callee.k == "attr":
		var on: Dictionary = e.callee.obj
		if on.k == "name" and on.id == "super":
			cls = _scripts[_cls].extends
		elif not (on.k == "name" and on.id == "self"):
			cls = on.id if on.k == "name" and _look(on.id).is_empty() and _scripts.has(on.id) else _type(on)
			if _is_array(cls) or cls.begins_with("Dictionary"):
				return []
	var found := _own(name, cls)
	return [found] if not found.is_empty() else [] if e.callee.k == "name" else _functions[name]


# The function `name` of the class `cls` or the nearest it inherits, as [its class, it]
func _own(name: String, cls := _cls) -> Array:
	var seen := {}
	while _scripts.has(cls) and not seen.has(cls):
		seen[cls] = true
		for one in _functions.get(name, []):
			if one[0] == cls:
				return one
		cls = _scripts[cls].extends
	return []
