## A function a local keeps, `var scaled := func(n: int) -> int: return n * by`, and then `scaled.call(3)`: the match keeps
## no function, so before a script is lowered each is made one of the script's own, handed what it reads of the function
## around it, and the calls are of that. As in Godot, it has a number, a vector or a node as it was where the function was
## written, and an array, a dictionary or a data class's object as it is when it's called. `var step := advance` names a
## function of the script, and its calls are of `advance`.
@tool
class_name PurrLowerFunctions
extends RefCounted

const _USES := "Call it (`%s.call(...)`), or give it to `filter`, `map`, `any`, `all`, `reduce`, `find_custom` or `sort_custom`."
const _CASTS := ["int", "float", "bool", "Vector2", "Vector3", "Vector4", "Vector2i", "Vector3i", "Quaternion", "Color", "Rect2", "Rect2i", "AABB"]
const _SAME := ["abs", "min", "max", "clamp", "sign", "lerp", "snapped", "round", "floor", "ceil", "move_toward", "normalized", "duplicate",
	"slice", "filter", "slerp", "limit_length", "rotated", "merge", "grow", "expand", "intersection"]   # the type of what they're given, or called on
const _FLOATS := ["sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "exp", "log", "absf", "minf", "maxf", "clampf", "lerpf", "signf",
	"floorf", "ceilf", "roundf", "fmod", "fposmod", "snappedf", "deg_to_rad", "rad_to_deg", "randf", "randf_range", "length", "length_squared",
	"distance_to", "distance_squared_to", "dot", "angle", "angle_to", "ease", "smoothstep", "inverse_lerp", "remap", "wrapf"]
const _INTS := ["size", "find", "count", "rfind", "floori", "ceili", "roundi", "absi", "mini", "maxi", "clampi", "signi", "randi", "randi_range", "posmod",
	"wrapi", "to_int", "hash"]
const _BOOLS := ["has", "is_empty", "any", "all", "begins_with", "ends_with", "contains", "has_point", "intersects", "encloses", "is_zero_approx",
	"is_equal_approx", "is_instance_valid", "randb"]

var _lower: PurrLower
var _scripts := {}   # class: its script, parsed
var _c := {}         # the script being read
var _f := {}         # ...the function of it
var _again := {}     # ...the names that function sets after it declares them
var _returned := []  # the types a kept function being read returns, one a `return` that gives something
var _made := []      # the functions to add


## Reads every function of the game, and writes again those that keep one
func prepare(lower: PurrLower, scripts: Array) -> bool:
	_lower = lower
	for c in scripts:
		_scripts[c.name] = c
	var had := lower.errors.size()
	for c in scripts:
		lower._file = c.file
		_c = c
		for holder in [c] + c.classes:
			_made = []
			for f in holder.funcs:
				if not f.read or not _keeps(f.body):
					continue
				_f = f
				_again = _set_again(f.body)
				var types := {}
				for p in f.params:
					types[p.name] = p.type if p.type != "" or p.get("default") == null else PurrGDParser._literal_type(p.default)
				f.body = _block(f.body, {"types": types, "kept": {}})
			holder.funcs.append_array(_made)
	_lower = null
	return lower.errors.size() == had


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


func _err(at: Dictionary, message: String) -> void:
	_lower._error(at.line, at.get("col", 1), "PGD0127", message)


# Whether any of these statements declares a local that keeps a function
func _keeps(stmts: Array) -> bool:
	for s in stmts:
		if s.k == "var" and (s.type == "Callable" or s.value != null and (s.value.k == "lambda" or _named(s.value) != null)):
			return true
		for inner in _blocks(s):
			if _keeps(inner):
				return true
	return false


static func _blocks(s: Dictionary) -> Array:
	match s.k:
		"if":
			var all: Array = s.branches.map(func(b): return b[1])
			return all if s.else_body == null else all + [s.else_body]
		"while", "for": return [s.body]
		"match": return s.branches.map(func(b): return b.body)
	return []


# The function of the script (or one it extends) that `e` names, null for anything else
func _named(e: Dictionary) -> Variant:
	if e.k == "attr" and e.obj.k == "name" and e.obj.id == "self":
		return _function(e.name)
	return _function(e.id) if e.k == "name" else null


func _function(name: String) -> Variant:
	var of: Dictionary = _c
	for i in 32:
		for f in of.funcs:
			if f.name == name:
				return f
		for f in of.fields + of.get("statics", []) + of.consts:
			if f.name == name:
				return null
		of = _scripts.get(of.extends, {})
		if of.is_empty():
			break
	return null


# ---------------------------------------------------------------------------
# Statements. `scope`: `types`, the locals there and their types ("" where that isn't known), and `kept`, those that keep a function

func _block(stmts: Array, around: Dictionary) -> Array:
	var scope := {"types": around.types.duplicate(), "kept": around.kept.duplicate()}
	var out := []
	for s in stmts:
		match s.k:
			"var":
				_var(s, scope, out)
				continue
			"assign":
				if s.target.k == "name" and scope.kept.has(s.target.id):
					_err(s.target, "`%s` keeps one function, so it can't be given another. Keep each in a local of its own, and choose with `if` where you call it." % s.target.id)
					continue
				s.target = _expr(s.target, scope)
				s.value = _expr(s.value, scope)
			"expr", "await":
				s.e = _expr(s.e, scope)
			"return":
				if s.value != null:
					s.value = _expr(s.value, scope)
					_returned.append(_type_of(s.value, scope))
			"if":
				for b in s.branches:
					b[0] = _expr(b[0], scope)
					b[1] = _block(b[1], scope)
				if s.else_body != null:
					s.else_body = _block(s.else_body, scope)
			"while":
				s.cond = _expr(s.cond, scope)
				s.body = _block(s.body, scope)
			"for":
				s.iter = _expr(s.iter, scope)
				var inner := {"types": scope.types.duplicate(), "kept": scope.kept.duplicate()}
				inner.types[s.name] = s.type if s.type != "" else _each_of(_type_of(s.iter, scope))
				inner.kept.erase(s.name)
				s.body = _block(s.body, inner)
			"match":
				s.subject = _expr(s.subject, scope)
				for b in s.branches:
					var inner := {"types": scope.types.duplicate(), "kept": scope.kept.duplicate()}
					for p in b.patterns:
						_bound(p, inner.types, _type_of(s.subject, scope))
					if b.guard != null:
						b.guard = _expr(b.guard, inner)
					b.body = _block(b.body, inner)
		out.append(s)
	return out


# The names a pattern binds: the whole subject's type, not known for a part of it
static func _bound(p: Dictionary, types: Dictionary, whole: String) -> void:
	if p.get("k", "") == "bind":
		types[p.name] = whole
	for item in p.get("items", []):
		_bound(item, types, "")


static func _each_of(type: String) -> String:
	if type in ["int", "String"]:
		return type
	if PurrLower.PACKED_ARRAYS.has(type):
		type = PurrLower.PACKED_ARRAYS[type][1]
	var g := PurrLower.parse_generic(type)
	return g[1] if g.size() > 1 else ""


func _var(s: Dictionary, scope: Dictionary, out: Array) -> void:
	scope.kept.erase(s.name)
	if s.value != null and s.type in ["", "Callable"]:
		if s.value.k == "lambda":
			_keep(s, scope, out)
			return
		if s.value.k == "name" and scope.kept.has(s.value.id):
			scope.kept[s.name] = scope.kept[s.value.id]
			return
		var f = _named(s.value) if s.value.k != "name" or not scope.types.has(s.value.id) else null
		if f != null:
			if s.value.k == "attr":
				s.value = {"k": "name", "id": f.name, "line": s.value.line, "col": s.value.col}
			scope.kept[s.name] = {"named": s.value, "name": s.name, "params": f.params, "ret": f.ret}
			return
	if s.type == "Callable":
		_err(s, "`%s` has to be given its function where it's declared: `var %s := func(n: int) -> int: return n * 2`, or a function of this script by its name." % [s.name, s.name])
		return
	if s.value != null:
		s.value = _expr(s.value, scope)
	scope.types[s.name] = s.type if s.type != "" else (_type_of(s.value, scope) if s.value != null else "")
	out.append(s)


# `var scaled := func(n: int) -> int: return n * by`
func _keep(s: Dictionary, scope: Dictionary, out: Array) -> void:
	var fn: Dictionary = s.value
	var kept := {"name": s.name, "params": fn.params, "ret": fn.ret, "reads": [], "arrays": []}
	scope.kept[s.name] = kept
	if not fn.has("body"):
		_err(fn, "Write what `%s` does under it or on its line: `var %s := func(n: int) -> int: return n * 2`." % [s.name, s.name])
		return
	var inner := {"types": scope.types.duplicate(), "kept": scope.kept.duplicate()}
	inner.kept.erase(s.name)
	for p in fn.params:
		if p.type == "":
			_err(p, "Give `%s` a type, as a function's of the match has: `func(%s: int)`." % [p.name, p.name])
			return
		inner.types[p.name] = p.type
		inner.kept.erase(p.name)
	var outer := _returned
	_returned = []
	var body := _block(fn.body, inner)
	var gives := _returned
	_returned = outer
	if kept.ret == "":
		kept.ret = "void"
		for t: String in gives:
			kept.ret = t if kept.ret in ["void", t] else ("float" if kept.ret in ["int", "float"] and t in ["int", "float"] else "")
			if kept.ret == "":
				_err(fn, "Say what `%s` returns, after its parameters: `func(%s) -> int:`." % [s.name, ", ".join(fn.params.map(func(p): return "%s: %s" % [p.name, p.type]))])
				return
	var params := []
	for id: String in _read(body, fn.params.map(func(p): return p.name)):
		if not scope.types.has(id):
			continue
		var type: String = scope.types[id]
		if type == "":
			_err(fn, "`%s` reads `%s`, whose type isn't written. Give it one where it's declared: `var %s: int = ...`." % [s.name, id, id])
			return
		params.append({"name": id, "type": type, "line": fn.line, "col": fn.col})
		var given := {"k": "name", "id": id, "line": s.line, "col": s.col}
		if _is_object(type):
			if _again.has(id):
				_err(fn, "`%s` reads `%s`, which is given another %s in this function. In Godot it would go on with the first. Keep to one, or pass it: `%s.call(%s)`." % [
					s.name, id, "array" if type.contains("Array") else "dictionary" if type.begins_with("Dictionary") else "object", s.name, id])
				return
			kept.arrays.append(id)
		else:   # As it is here, whatever the function sets it to later
			given.id = "%s__%s" % [s.name, id]
			out.append({"k": "var", "name": given.id, "type": "", "value": {"k": "name", "id": id, "line": s.line, "col": s.col},
				"inferred": true, "line": s.line, "col": s.col})
			scope.types[given.id] = type
		kept.reads.append(given)
	kept["id"] = "%s__%d_%d" % [s.name.trim_prefix("@").trim_prefix("_"), s.line, s.col]
	_made.append({"name": kept.id, "params": params + fn.params, "ret": kept.ret, "body": body, "line": fn.line, "read": true,
		"static": _f.static or _c.extends == "SimulatedSystem", "inside": _f.name, "guess_tokens": []})


# Whether Godot keeps one of it, which two names can be of
func _is_object(type: String) -> bool:
	if type in ["Array", "Dictionary"] or type.begins_with("Array[") or type.begins_with("Dictionary[") or type.begins_with("Packed") and type.ends_with("Array"):
		return true
	var holder: Dictionary = _c if not "." in type else _scripts.get(type.get_slice(".", 0), {})
	return holder.get("classes", []).any(func(d): return d.name == type.get_slice(".", type.get_slice_count(".") - 1))


# The names these statements read or set and don't declare themselves, in the order they're written
static func _read(at: Variant, own: Array, out := []) -> Array:
	if at is Array:
		var here := own.duplicate()
		for one in at:
			_read(one, here, out)
			if one is Dictionary and one.get("k", "") == "var":
				here.append(one.name)
	elif at is Dictionary:
		match at.get("k", ""):
			"name":
				if not at.id in own and not at.id in out:
					out.append(at.id)
				return out
			"for":
				_read(at.iter, own, out)
				return _read(at.body, own + [at.name], out)
			"lambda":
				var inner: Array = own + at.params.map(func(p): return p.name)
				if at.has("value"):
					return _read(at.value, inner, out)
				for t in at.toks:   # A view's, which is read as it's written
					if t.k == "ident" and not t.text in inner and not t.text in out:
						out.append(t.text)
				return out
		var bound := {}
		for p in at.get("patterns", []):
			_bound(p, bound, "")
		for key in at:
			if (at[key] is Dictionary or at[key] is Array) and key != "toks":
				_read(at[key], own + bound.keys(), out)
	return out


# ---------------------------------------------------------------------------
# Expressions

func _expr(e: Dictionary, scope: Dictionary) -> Dictionary:
	match e.k:
		"name":
			if scope.kept.has(e.id):
				_err(e, ("`%s` keeps a function, which the match can't store or hand on. " + _USES) % [e.id, e.id])
			return e
		"lambda":
			var inner := {"types": scope.types.duplicate(), "kept": scope.kept.duplicate()}
			for p in e.params:
				inner.types[p.name] = p.type
				inner.kept.erase(p.name)
				for name in inner.kept:
					if p.name in inner.kept[name].get("arrays", []):
						_err(p, "`%s` reads the `%s` outside this function. Give this parameter another name." % [name, p.name])
			if e.has("value"):
				e.value = _expr(e.value, inner)
				return e
			for t in e.toks:
				if t.k == "ident" and inner.kept.has(t.text):
					_err(t, "`%s` is the match's, so what a machine shows can't call it. Call it on a line before, and show what it gave: `var shown := %s.call(...)`." % [t.text, t.text])
					break
			return e
		"call":
			var callee: Dictionary = e.callee
			if callee.k == "attr" and callee.obj.k == "name" and scope.kept.has(callee.obj.id):
				return _called(e, scope.kept[callee.obj.id], callee, scope)
			if callee.k == "name" and scope.kept.has(callee.id):
				_err(e, "Call `%s` as Godot does: `%s.call(...)`." % [callee.id, callee.id])
				return e
			if callee.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(callee.name) and not e.args.is_empty() and e.args[0].k == "name" and scope.kept.has(e.args[0].id):
				e.args[0] = _given(scope.kept[e.args[0].id], e.args[0], PurrLowerLists.TAKES_FUNCTION[callee.name])
	for key in e:
		if e[key] is Dictionary and e[key].has("k"):
			e[key] = _expr(e[key], scope)
		elif e[key] is Array and key != "toks" and key != "params":
			_each(e[key], scope)
	return e


func _each(items: Array, scope: Dictionary) -> void:
	for i in items.size():
		if items[i] is Array:
			_each(items[i], scope)
		elif items[i] is Dictionary and items[i].has("k"):
			items[i] = _expr(items[i], scope)


# `scaled.call(3)`: the function it was made, given what it reads and then its own values
func _called(e: Dictionary, kept: Dictionary, callee: Dictionary, scope: Dictionary) -> Dictionary:
	if callee.name != "call":
		_err(callee, ("`%s.%s` isn't in simulated code. " + _USES) % [callee.obj.id, callee.name, callee.obj.id])
		return e
	_each(e.args, scope)
	if kept.has("named"):
		return e.merged({"callee": kept.named.merged({"line": e.line, "col": e.col}, true)}, true)
	var args: Array = e.args.duplicate()
	for i in range(args.size(), kept.params.size()):
		if kept.params[i].get("default") != null:
			args.append(kept.params[i].default)
	if args.size() != kept.params.size():
		_err(e, "`%s` takes %d value%s, and this gives it %d." % [callee.obj.id, kept.params.size(), "" if kept.params.size() == 1 else "s", e.args.size()])
		return e
	if not kept.has("id"):   # (what is wrong with it was said)
		return e
	return _call_of(kept, args, e)


static func _call_of(kept: Dictionary, args: Array, at: Dictionary) -> Dictionary:
	return {"k": "call", "callee": {"k": "name", "id": kept.id, "line": at.line, "col": at.col}, "args": kept.reads.duplicate(true) + args,
		"line": at.line, "col": at.col}


# One handed to an array's method, `tags.filter(big)`
func _given(kept: Dictionary, at: Dictionary, takes: int) -> Dictionary:
	if kept.has("named"):
		return kept.named.merged({"line": at.line, "col": at.col}, true)
	if not kept.has("id"):
		return {"k": "bool", "value": false, "line": at.line, "col": at.col}
	if kept.params.size() != takes:
		_err(at, "The function given here takes %d value%s, and `%s` takes %d." % [takes, "" if takes == 1 else "s", at.id, kept.params.size()])
		return {"k": "bool", "value": false, "line": at.line, "col": at.col}
	var params := []
	var args := []
	for i in takes:
		params.append({"name": "%s__given%d" % [kept.id, i], "type": kept.params[i].type, "line": at.line, "col": at.col})
		args.append({"k": "name", "id": params[i].name, "line": at.line, "col": at.col})
	return {"k": "lambda", "params": params, "ret": kept.ret, "toks": [], "raw": "", "body_start": 0, "value": _call_of(kept, args, at),
		"line": at.line, "col": at.col}


# The type of a value as a script writes it, "" where that can't be told from the script alone
func _type_of(e: Dictionary, scope: Dictionary) -> String:
	match e.k:
		"paren": return _type_of(e.e, scope)
		"num", "bool", "str": return PurrGDParser._literal_type(e)
		"unary": return "bool" if e.op in ["!", "not"] else _type_of(e.e, scope)
		"ternary":
			var a := _type_of(e.a, scope)
			var b := _type_of(e.b, scope)
			return a if a == b else ("float" if a in ["int", "float"] and b in ["int", "float"] else "")
		"name":
			return scope.types[e.id] if scope.types.has(e.id) else _member_type(_c, e.id)
		"array":
			var of := _type_of(e.items[0], scope) if not e.items.is_empty() else ""
			return "Array[%s]" % of if of != "" else ""
		"index":
			var g := PurrLower.parse_generic(_type_of(e.obj, scope))
			return g[-1] if g.size() > 1 else ""
		"attr":
			if e.obj.k == "name" and not scope.types.has(e.obj.id):
				if e.obj.id == "self":
					return _member_type(_c, e.name)
				if e.obj.id in _CASTS:
					return e.obj.id
				if _scripts.has(e.obj.id):
					return _member_type(_scripts[e.obj.id], e.name)
			var on := _type_of(e.obj, scope)
			if on.begins_with("Vector"):
				return "int" if on.ends_with("i") else "float"
			if PurrLowerRects.TYPES.has(on):
				return PurrLowerRects.TYPES[on]
			for d in _c.classes:
				if d.name == on:
					return _member_type(d, e.name)
			return _member_type(_scripts[on], e.name) if _scripts.has(on) else ""
		"binary":
			if e.op in ["==", "!=", "<", ">", "<=", ">=", "and", "or", "&&", "||", "in", "is"]:
				return "bool"
			if e.op == "as":
				return e.r.id if e.r.k == "name" else ""
			var l := _type_of(e.l, scope)
			var r := _type_of(e.r, scope)
			if "String" in [l, r]:
				return "String"
			if l == "int" and r != "int" or l == "float" and r != "int":
				return r
			return l
		"call":
			if e.callee.k == "name":
				var name: String = e.callee.id
				if name in _CASTS:
					return name
				if name == "str":
					return "String"
				for f in _made:
					if f.name == name:
						return f.ret
				var f = _function(name)
				return f.ret if f != null else _type_by(name, e.args[0] if not e.args.is_empty() else {}, scope)
			if e.callee.k == "attr":
				if e.callee.name == "new" and e.callee.obj.k == "name":
					return e.callee.obj.id
				return _type_by(e.callee.name, e.callee.obj, scope)
	return ""


func _type_by(name: String, of: Dictionary, scope: Dictionary) -> String:
	if name in _INTS or name == "length" and _type_of(of, scope) == "String":
		return "int"
	if name in _FLOATS:
		return "float"
	if name in _BOOLS:
		return "bool"
	return _type_of(of, scope) if name in _SAME and of.has("k") else ""


func _member_type(of: Dictionary, name: String) -> String:
	var base := ""   # what the first of its ancestors extends
	for i in 32:
		for f in of.get("fields", []) + of.get("statics", []) + of.get("consts", []):
			if f.name == name:
				return f.type if f.type != "" or f.value == null else _type_of(f.value, {"types": {}, "kept": {}})
		base = of.get("extends", "")
		of = _scripts.get(base, {})
		if of.is_empty():
			break
	if name in ["position", "global_position", "velocity"] and base.begins_with("Simulated"):
		return "Vector2" if base.ends_with("2D") else "Vector3"
	return ""
