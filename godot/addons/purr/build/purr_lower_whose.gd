## Whose an array, a dictionary or an object is that a function's lines name: one the match has, or one the function made.
## A `#@should_predict` function may change its own and none of the match's (PurrLowerFilters), whatever the match's goes by
## there: `var all := squad.members`, `orders.back()`, what a function gives, one of a list that the match's were put in. It
## goes by variable, whatever the order its lines run in, as purrc's own rule does, which is there for what isn't known here.
@tool
class_name PurrLowerWhose
extends RefCounted

const ITSELF := 1   # it may be one the match has
const INSIDE := 2   # ...or one in it may
const BOTH := ITSELF | INSIDE
# Types a variable has its own copy of, by how their names begin; of any other it has the one everything else has
const COPIED := ["Vector", "Quaternion", "Basis", "Transform", "Color", "Rect2", "AABB", "Plane", "int", "float", "bool", "String", "PlayerID", "Enum:"]
const NEW_LISTS := ["duplicate", "slice", "filter", "map", "keys", "values"]   # a list of its own, of what the other holds

var _ctx: PurrLowerCtx
var _known := {}   # a local: what it may be
var _giving := {}  # "<Class>.<function>": what it gives, those being asked too


func _init(ctx: PurrLowerCtx, stmts: Array, giving := {}) -> void:
	_ctx = ctx
	_giving = giving
	var all := PurrLowerCtx._all_stmts(stmts)
	var calls := PurrLowerEffects._calls(stmts, func(e: Dictionary) -> bool: return e.callee.k == "attr" and e.callee.name in PurrLower.MUTATING_METHODS)
	var had := {}
	while true:
		for pair: Array in all:
			var s: Dictionary = pair[0]
			if s.k == "var":
				_goes_in(s.name, of(s.value))
			elif s.k == "for":
				_goes_in(s.name, BOTH if of(s.iter) != 0 else 0)
			elif s.k == "assign" and s.target.k == "name" and s.op == "=":
				_goes_in(s.target.id, of(s.value))
			elif s.k == "assign":
				_goes_in(PurrLower._place_root(s.target), INSIDE if of(s.value) & _can(_ctx._slot_type(s.target)) != 0 else 0)
		for e: Dictionary in calls:
			if _can(_ctx._slot_type(e.callee.obj)) & INSIDE and e.args.any(func(a: Dictionary) -> bool: return of(a) != 0):
				_goes_in(PurrLower._place_root(e.callee.obj), INSIDE)
		if had == _known:
			return
		had = _known.duplicate()


func _goes_in(name: String, what: int) -> void:
	if _ctx.locals.has(name) and what & _can(_ctx.locals[name]) != 0:
		_known[name] = _known.get(name, 0) | what & _can(_ctx.locals[name])


static func _copied(type: String) -> bool:
	return COPIED.any(func(one: String) -> bool: return type.begins_with(one))


# What a variable of the type may be of these: a list of numbers has nothing of the match's in it
static func _can(type: String) -> int:
	var held := PurrLower.parse_generic(type)
	return 0 if _copied(type) else ITSELF if type.begins_with("Packed") or held.size() > 1 and _copied(held[-1]) else BOTH


## Whether what `e` names may be one the match has, and one in it
func of(e) -> int:
	if not e is Dictionary:
		return 0
	e = PurrLowerLists.written(e)
	if e.k in ["name", "attr", "index"] and _copied(_ctx._slot_type(e)):
		return 0
	match e.k:
		"name":
			if _ctx.locals.has(e.id):
				return BOTH if _ctx.locals[e.id].begins_with("Entity") else _known.get(e.id, 0)
			return BOTH if e.id == "self" or _ctx._slot_key(e) != "" else 0
		"attr":
			return BOTH if of(e.obj) != 0 or _ctx._slot_key(e).get_slice(":", 0) in ["field", "static"] else 0
		"index", "data_get":
			return BOTH if of(e.obj) != 0 else 0
		"data_some":
			return of(e.e)
		"data_raw":
			return of(_ctx._kept.get(e.text))
		"ternary":
			return of(e.a) | of(e.b)
		"binary":
			return of(e.l) if e.op == "as" else INSIDE if e.op == "+" and of(e.l) | of(e.r) != 0 else 0
		"array":
			return INSIDE if e.items.any(func(one: Dictionary) -> bool: return of(one) != 0) else 0
		"dictionary":
			return INSIDE if e.pairs.any(func(pair: Array) -> bool: return of(pair[1]) != 0) else 0
		"data_make":
			return INSIDE if e.fields.any(func(field: Array) -> bool: return of(field[1]) != 0) else 0
		"call":
			return _gives(e)
	return 0


func _gives(e: Dictionary) -> int:
	var c: Dictionary = e.callee
	var name := name_of(e)
	if _ctx.lower.has_function(name):
		return _function_gives(_class_of(e), name)
	if c.k != "attr":
		return 0
	if name == "find_all":
		return INSIDE
	return 0 if of(c.obj) == 0 else INSIDE if name in NEW_LISTS else BOTH


# The class whose function `e` calls, "" for one that isn't known here
func _class_of(e: Dictionary) -> String:
	return _ctx._scope_cls() if e.callee.k == "name" else _ctx._node_class_of(e.callee.obj)


# What the game's own `fn` of `cls` gives, whoever calls it
func _function_gives(cls: String, fn: String) -> int:
	var key := "%s.%s" % [cls, fn]
	var f: Dictionary = _ctx.lower._find_func_any(cls, fn)
	if _giving.has(key) or f.is_empty() or _copied(_ctx.lower._ctx_type(f.ret, cls)):
		return _giving.get(key, 0)
	_giving[key] = 0
	var its := PurrLowerCtx.new(_ctx.lower, _ctx.lower._classes.get(cls, {}), "helper")
	its.scope_class = cls
	for p: Dictionary in f.params:
		its.locals[p.name] = _ctx.lower._ctx_type(p.type, cls)
	var all := PurrLowerCtx._all_stmts(f.body)
	for pair: Array in all:
		if pair[0].k in ["var", "for"]:
			its.locals[pair[0].name] = _ctx.lower._ctx_type(pair[0].type, cls)
	var whose := PurrLowerWhose.new(its, f.body, _giving)
	for pair: Array in all:
		if pair[0].k == "return":
			_giving[key] |= whose.of(pair[0].value)
	return _giving[key]


static func name_of(e: Dictionary) -> String:
	return e.callee.id if e.callee.k == "name" else e.callee.get("name", "")


## Whether an assignment to `target`, a part of something, changes what the match has
func has(target: Dictionary) -> bool:
	var at: Dictionary = target
	while at.k in ["attr", "index", "data_get"]:
		at = PurrLowerLists.written(at.obj)
		if not (at.k in ["attr", "index", "data_get"] and _copied(_ctx._slot_type(at))):   # (`path[0].x`: the list has it)
			break
	return of(at) & ITSELF != 0


## The first thing of the match's that `e` hands to a function of the game's which changes it, {} for none
func handed(e: Dictionary) -> Dictionary:
	var cls := _class_of(e)
	for i: int in _ctx.lower.written_params(cls, name_of(e)) if cls != "" else _ctx.lower.written_by_name(name_of(e)):
		if i < e.args.size() and of(e.args[i]) & ITSELF != 0:
			return e.args[i]
	return {}
