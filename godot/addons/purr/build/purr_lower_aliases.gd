## Arrays and dictionaries two names hold: in Godot they are one, and what is done by one name the other sees. The match
## keeps a value in each place, so a second name of one is the place itself where that can be (`var row := grid_row`),
## a copy where nobody could tell, and refused otherwise.
@tool
class_name PurrLowerAliases
extends RefCounted

const SET := PurrLowerOrder.SET
const EDITED := PurrLowerOrder.EDITED


## `var b := a` of an array or a dictionary: whether `b` was made another name of `a`'s place, or refused, so there is
## no more to write for it
static func named(ctx: PurrLowerCtx, s: Dictionary) -> bool:
	if s.value == null:
		return false
	var sources := _held_by(ctx, s.value)
	if sources.is_empty():
		return false
	var place := PurrLowerLists.written(s.value)
	# (`nums = held`, where `held` is another name for `nums`, does nothing)
	var after := _after(ctx, s.name).filter(func(line: Dictionary) -> bool: return not (line.k == "assign" and line.op == "=" and line.value.k == "name" and line.value.id == s.name \
		and PurrLowerOrder.own_name(place) != "" and PurrLowerData._alike(PurrLowerLists.written(line.target), place)))
	var others := {}   # the names given what `b` holds in turn
	var type := _type_of(ctx, s.value)
	var parts := PurrLower.by_reference(type.substr(type.find("[") + 1).trim_suffix("]").get_slice(", ", 1 if type.begins_with("Dictionary") else 0))
	_handed_on(ctx, after, s.name, parts, others)
	if not others.values().has(PurrLowerOrder.FIELD):
		after = _while_read(after, [s.name] + others.keys())
	var changes := ctx.lower.order.changed_in(after, ctx.fname)
	var own: int = changes.get(s.name, 0)
	var theirs := 0
	for name in sources:
		theirs |= changes.get(name, 0)
		if others.values().has(PurrLowerOrder.FIELD) and sources[name] == PurrLowerOrder.FIELD and ctx.lower.order.edited(name):
			theirs |= EDITED
	for name in others:
		own |= changes.get(name, 0) & EDITED
		if others[name] == PurrLowerOrder.FIELD and ctx.lower.order.edited(name):
			own |= EDITED
	# (`var all := nums`, then `last = nums` and `nums = []`: what changes `last` is seen by `all`)
	for name in ctx.lower.order.handed_in(after, _fields(ctx, sources), ctx.fname, ctx.locals):
		if name != s.name:
			theirs |= changes.get(name, 0) & EDITED
	var at := PurrLowerLists.written(s.get("steady", place))
	var stays: bool = own & SET == 0 and not s.has("lost") and _still(ctx, at, changes, s.has("steady"))   # (one place as long as `b` is used)
	var by_others := stays and _by_others(ctx, s.name, sources, after, changes, parts)
	if own & EDITED == 0 and theirs & EDITED == 0 and not by_others:
		return false   # a copy, which nobody can tell from it
	if not PurrLower.by_reference(type):
		return false
	if own & EDITED == 0 and not _mentions(after, s.name):
		return false
	if _gone(ctx, sources, after, place, s.name) and not (by_others or stays and own & EDITED != 0 and _outlives(ctx, sources)):
		return false
	if s.has("lost"):
		ctx.err(s, "PGD0124", "`%s` names `%s`, and line %d moves that or puts another there, so the match can't find which one `%s` is after it. Use `%s` before that line, or name it again after." % [
			s.name, PurrLowerOrder.text(place), s.lost, s.name, s.name])
		ctx.locals[s.name] = "Failed"
		return true
	if stays:
		ctx.aliases[s.name] = _own(ctx, at)
		ctx.locals[s.name] = "Alias"
		ctx.renamed.erase(s.name)
		return true
	_one(ctx, s, "`%s`" % s.name, s.value)
	ctx.locals[s.name] = "Failed"
	return true


## `a = b` of an array or a dictionary: false where the match would keep two that Godot has as one, which is said
static func stored(ctx: PurrLowerCtx, s: Dictionary, type: String) -> bool:
	if s.op != "=" or not PurrLower.by_reference(type):
		return true
	return _apart(ctx, s, PurrLowerLists.written(s.target), s.value)


## The same of what a call hands a function that keeps it: `keep(tags)`, where `keep` does `held = tags`
static func handed(ctx: PurrLowerCtx, e: Dictionary, fn: String) -> bool:
	var kept := ctx.lower.order.stores(fn)
	for i in kept:
		if i < e.args.size():
			for into in kept[i]:
				if not _apart(ctx, e.args[i], {"k": "attr", "obj": {"k": "name", "id": "self"}, "name": into}, e.args[i]):
					return false
	return _waited(ctx, e, fn)


## ...and a function that waits, which has a copy from when it starts: `volley(targets)`, where `volley` reads `targets` after
## an `await`, or changes it
static func _waited(ctx: PurrLowerCtx, e: Dictionary, fn: String) -> bool:
	var uses := ctx.lower.order.waiting(fn)
	for i in uses:
		if i >= e.args.size():
			continue
		var value: Dictionary = e.args[i]
		var sources := _held_by(ctx, value)
		if sources.is_empty() or not PurrLower.by_reference(_type_of(ctx, value)):
			continue
		var from := PurrLowerLists.written(value)
		var only: String = sources.keys()[0] if sources.size() == 1 and sources.values()[0] == PurrLowerOrder.LOCAL else ""
		if _gone(ctx, sources, _after(ctx, only), from, ""):
			continue
		var now: Dictionary = ctx._frames.back() if not ctx._frames.is_empty() else {}
		var over: bool = not now.is_empty() and PurrLowerOrder._awaits(now.stmts[now.at])   # (it is over before the next line)
		var is_local := false
		var lost := false
		var missed := false
		for name: String in sources:
			if sources[name] == PurrLowerOrder.LOCAL and ctx.locals.has(name):
				var after := _after(ctx, name)
				is_local = true
				lost = lost or uses[i].edits and (ctx.is_given(name) or _mentions(after, name))
				missed = missed or uses[i].late and not over and ctx.lower.order.changed_in(after, ctx.fname).get(name, 0) & EDITED != 0
			else:
				lost = lost or uses[i].edits
				missed = missed or uses[i].late and ctx.lower.order.edited(name)
		if not lost and not missed:
			continue
		var by: String = uses[i]["in"]
		var of := PurrLowerOrder.text(from)
		var instead := "Keep it in a variable of the script and use that in `%s`" % by if is_local else "Use `%s` in `%s` instead" % [of, by]
		ctx.err(value, "PGD0124", "`%s` gets a copy of `%s` when it starts, so %s" % [by, of,
			"what it changes in it is lost. %s." % instead if lost else "it misses later changes to it. %s, or hand over a copy: `%s.duplicate()`." % [instead, of]])
		return false
	return true


static func _apart(ctx: PurrLowerCtx, at: Dictionary, target: Dictionary, value: Dictionary) -> bool:
	var sources := _held_by(ctx, value)
	var into := _last(target)
	# (`nums = nums`, or a name for what is there already. `a.tags = b.tags` is two objects' own)
	var from := PurrLowerLists.written(value)
	if PurrLowerOrder.own_name(target) != "" and (from.k != "attr" or PurrLowerOrder.own_name(from) != "") or PurrLowerData._alike(from, target):
		sources.erase(into)
	if sources.is_empty() or into == "":
		return true
	var only: String = sources.keys()[0] if sources.size() == 1 and sources.values()[0] == PurrLowerOrder.LOCAL else ""
	var after := _after(ctx, only)
	var changes := ctx.lower.order.changed_in(after, ctx.fname)
	var is_field: bool = target.k != "name" or not ctx.locals.has(into)
	if _gone(ctx, sources, after, from, into):
		return true
	var seen := false
	for name: String in sources:
		if ctx.locals.has(name) and sources[name] == PurrLowerOrder.LOCAL:
			seen = seen or changes.get(name, 0) & EDITED != 0 or (changes.get(into, 0) & EDITED != 0 and _mentions(after, name))
		elif is_field:
			seen = seen or ctx.lower.order.edited(name) or ctx.lower.order.edited(into)
		else:
			seen = seen or changes.get(name, 0) & EDITED != 0 or changes.get(into, 0) & EDITED != 0
	if not seen or not PurrLower.by_reference(_type_of(ctx, value)):
		return true
	_one(ctx, at, "`%s`" % (into if PurrLowerOrder.own_name(target) != "" else PurrLowerOrder.text(target)), value)
	return false


## What a call hands `f`, a function of this node's: `take(hand)`, where `take` sets `hand` to another array, or gives it to
## `last` and changes that, and then uses its parameter, which has the one `hand` was
static func seen_twice(ctx: PurrLowerCtx, e: Dictionary, f: Dictionary, cls: String, parts: Dictionary) -> void:
	for i in mini(e.args.size(), f.params.size()):
		var fields := _fields(ctx, _held_by(ctx, e.args[i]))
		if fields.is_empty() or not PurrLower.by_reference(_type_of(ctx, e.args[i])):
			continue
		var name: String = f.params[i].name
		var order := ctx.lower.order
		var kept := order.handed_in(f.body, fields, f.name, {name: true}).keys()
		var changes := order.changed_in(f.body, f.name)
		var edits: bool = changes.get(name, 0) & EDITED != 0
		var place := RegEx.create_from_string("\\w+__at\\d+(_\\d+)?").sub(PurrLowerOrder.text(PurrLowerLists.written(e.args[i])).trim_prefix("self__."), "...", true)
		var called: String = f.get("shown", f.name)
		# (an array of an array's object is taken out for the call, and put back after it: with that, where the call has both)
		if edits and parts.get(i, {}).get("fields", []).is_empty() and PurrLowerCtx._in_element(ctx._named_place(e.args[i])) and (order.seen_after(f.body, [name], fields, f.name) or order.seen_after(f.body, fields, [name], f.name)):
			ctx.err(e.args[i], "PGD0124", "`%s` changes `%s` by its parameter `%s`, and uses `%s` where it is kept too, which in the match has the changes only once `%s` is over. Use one of the two in `%s`." % [
				called, place, name, fields[0], called, called])
			continue
		if not order.seen_after(f.body, kept, [name], f.name) and not ((edits or ctx.lower.shares(cls, f.name, i)) and order.seen_after(f.body, fields, [name], f.name, SET)):
			continue
		ctx.err(e.args[i], "PGD0124", "`%s` moves the array of `%s` as it runs, and then uses `%s`, which has that array in Godot and not in the match. Use `%s` before that, or hand it a copy: `%s.duplicate()`." % [
			called, place, name, name, place])


## A call that changes the array another call gives, `get_tags().append(3)`: the match would change a copy. `handed`: it's
## one the call is given, `Navigation.find_path(from, to, corners())`
static func changes_given(ctx: PurrLowerCtx, e: Dictionary, on: Dictionary, name: String, handed := false) -> bool:
	on = PurrLowerLists.written(on)
	if on.k != "call" and on.k != "ternary":
		return false
	var sources := ctx.lower.order.sources(on, {}, ctx.fname)
	if sources.is_empty() and on.k == "call" and not ctx._runs_code(on):
		return false
	if name == "":
		ctx.err(e, "PGD0124", "This changes a copy of what %s gives. Change %s." % ["`%s()`" % ctx._gd_text(on.callee) if on.k == "call" else "this",
			"`%s` itself" % sources.keys()[0] if sources.size() == 1 else "it where it is kept"])
		return true
	ctx.err(e, "PGD0124", "`%s` changes what %s gives, and the match hands that out as a copy. %s" % [name, "`%s()`" % ctx._gd_text(on.callee) if on.k == "call" else "this",
		("Hand it `%s` itself." % sources.keys()[0] if handed else "Change `%s` itself: `%s.%s(...)`." % [sources.keys()[0], sources.keys()[0], name]) if sources.size() == 1 else "Change the array itself where it is kept, or a local that holds a copy: `var mine := ....duplicate()`."])
	return true


## An element of what a call gives, put there or changed: `get_tags()[0] = 3`. (`get_enemies()[0].hp = 3` is a node's)
static func puts_in_given(ctx: PurrLowerCtx, target: Dictionary) -> bool:
	var place := target
	while place.k in ["attr", "index", "paren"]:
		if place.k == "index" and changes_given(ctx, target, place.obj, ""):
			return true
		var of: Dictionary = place.e if place.k == "paren" else place.obj
		if place.k == "attr" and of.k in ["index", "call", "ternary", "paren"] and _is_object(ctx, of):
			return false
		place = of
	return false


# Whether `e` is a node or an object of a class, which is one wherever it's named
static func _is_object(ctx: PurrLowerCtx, e: Dictionary) -> bool:
	var type: String = ctx._quietly(e)[1].trim_suffix("?")
	return type.begins_with("Entity") or ctx.lower.data != null and ctx.lower.data.types.has(type)


static func _one(ctx: PurrLowerCtx, at: Dictionary, name: String, value: Dictionary) -> void:
	var of := PurrLowerOrder.text(PurrLowerLists.written(value)).trim_prefix("self__.")
	var named: bool = not "..." in of and not " " in of
	var what := "dictionary" if _type_of(ctx, value).begins_with("Dictionary") else "array"
	ctx.err(at, "PGD0124", "%s and %s would be one %s in Godot, where a change to either is seen in both, and the match keeps two. Use one name for it, or take a copy%s." % [
		name, "`%s`" % of if named else "what it is given", what, ": `%s.duplicate()`" % of if named else " with `.duplicate()`"])


# The type of a place, asked without writing anything
static func _type_of(ctx: PurrLowerCtx, value: Dictionary) -> String:
	return ctx._quietly(value)[1]


# Whether what a name was given is out of anybody's reach after this: a local nothing reads again, or a field set to
# something else after (`last = now`, then `now = []`), before a line that would tell. `into`: the name it was given to
static func _gone(ctx: PurrLowerCtx, sources: Dictionary, after: Array, from: Dictionary, into: String) -> bool:
	for name: String in sources:
		if sources[name] == PurrLowerOrder.LOCAL and ctx.locals.has(name):
			if ctx.locals[name] == "Alias" or ctx.is_given(name) or _mentions(after, name):
				return false
			continue
		var given_up := false
		for next: Dictionary in _surely(ctx):
			if next.k == "assign" and next.op == "=" and (PurrLowerOrder.own_name(next.target) == name or _last(from) == name and PurrLowerData._alike(PurrLowerLists.written(next.target), from)):
				given_up = not ctx.lower.order.sources(next.value, {}, ctx.fname).has(name)
				break
			if _may_leave(next) or _tells(ctx, next, [name, into]):
				break
		if not given_up:
			return false
	return true


# Whether a local that has the array is used once its new name isn't any more: `if on: var b := a; b.append(1)`, then `print(a)`
static func _outlives(ctx: PurrLowerCtx, sources: Dictionary) -> bool:
	var names := _names_of(ctx, sources)
	return sources.keys().any(func(name: String) -> bool:
		if sources[name] != PurrLowerOrder.LOCAL or not ctx.locals.has(name):
			return false
		var after := _after(ctx, name)
		return ([name] + names).any(func(one: String) -> bool: return _mentions(after, one)))


# The locals that are other names for what `sources` hold: `a` of `var a := cards`
static func _names_of(ctx: PurrLowerCtx, sources: Dictionary) -> Array:
	return ctx.aliases.keys().filter(func(name: String) -> bool: return ctx.locals.get(name, "") == "Alias" and _held_by(ctx, {"k": "name", "id": name}).keys().any(func(of: String) -> bool: return sources.has(of)))


# Whether the array `local` is given is changed by another of its names: `var a := cards`, `var b := cards`, then `a.append(4)`
static func _by_others(ctx: PurrLowerCtx, local: String, sources: Dictionary, after: Array, changes: Dictionary, parts: bool) -> bool:
	var names := _names_of(ctx, sources)
	var later := {}
	for name in sources.keys() + names:
		_handed_on(ctx, after, name, parts, later)
	return (names + later.keys().filter(func(name: String) -> bool: return later[name] == PurrLowerOrder.LOCAL)).any(func(name: String) -> bool:
		return name != local and changes.get(name, 0) & EDITED != 0)


# The lines that run after this one whatever happens, until one leaves: the rest of its block, then of those around it,
# up to a loop, whose lines may run again
static func _surely(ctx: PurrLowerCtx) -> Array:
	var out := []
	for i in range(ctx._frames.size() - 1, -1, -1):
		var frame: Dictionary = ctx._frames[i]
		out.append_array(frame.stmts.slice(frame.at + 1))
		if i > 0 and ctx._frames[i - 1].stmts[ctx._frames[i - 1].at].k in ["for", "while", "for_place"]:
			break
	return out


static func _may_leave(node: Variant) -> bool:
	if node is Array:
		return node.any(_may_leave)
	return node is Dictionary and (node.get("k", "") in ["return", "break", "continue", "await"] or node.values().any(func(one): return (one is Array or one is Dictionary) and _may_leave(one)))


# Whether a line may show that two names have one array, for now: it changes what one has, or gives it to a third
static func _tells(ctx: PurrLowerCtx, line: Dictionary, names: Array) -> bool:
	var order := ctx.lower.order
	var changes := order.changed_in([line], ctx.fname)
	var given: Dictionary = order.sources(line.value, {}, ctx.fname) if line.k in ["var", "assign"] and line.value != null else {}
	return names.any(func(name: String) -> bool: return changes.has(name) or given.has(name)) \
		or ctx.aliases.keys().any(func(local: String) -> bool: return _mentions(line, local)) or not order.handed_in([line], names, ctx.fname, ctx.locals).is_empty()


# Whether a place can be named again and still be the same one: nothing on the way to it is set to another. `kept`: it is
# in an object, and PurrLowerData saw that nothing after this moves that
static func _still(ctx: PurrLowerCtx, place: Dictionary, changes: Dictionary, kept: bool) -> bool:
	while place.k in ["attr", "index", "data_get", "data_some", "paren"]:
		if not kept and (place.k != "attr" or changes.get(place.name, 0) & SET != 0):
			return false
		place = place.e if place.k in ["paren", "data_some"] else place.obj
	return place.k == "name" and changes.get(place.id, 0) & SET == 0 and (place.id == "self" or not ctx.locals.has(place.id) or PurrLower.by_reference(ctx.locals[place.id]) or ctx.locals[place.id] == "Alias" or not ctx.lower._classes.has(place.id))


# A field of the node's, named so whatever local of the name comes after
static func _own(ctx: PurrLowerCtx, place: Dictionary) -> Dictionary:
	var name := PurrLowerOrder.own_name(place)
	return {"k": "name", "id": name, "own": true, "line": place.line, "col": place.col} if name != "" and ctx._late(place) != "" else place


static func _last(e: Dictionary) -> String:
	while e.k in ["index", "paren"]:
		e = e.e if e.k == "paren" else e.obj
	return e.id if e.k == "name" else e.name if e.k == "attr" else ""


# What runs after the statement being lowered while `local` still lives: the rest of its block, then of those around it,
# and all of a loop's body, which comes round again
static func _after(ctx: PurrLowerCtx, local: String) -> Array:
	var out := []
	for i in range(ctx._frames.size() - 1, -1, -1):
		var frame: Dictionary = ctx._frames[i]
		out.append_array(frame.stmts.slice(frame.at + 1))
		var above: Dictionary = ctx._frames[i - 1] if i > 0 else {}
		var loops: bool = not above.is_empty() and above.stmts[above.at].k in ["for", "while", "for_place"]
		if loops:
			if local != "" and _declares(frame.stmts, local):
				break
			out.append_array(frame.stmts.slice(0, frame.at + 1))
			out.append({"k": "expr", "e": above.stmts[above.at].get("cond", above.stmts[above.at].get("iter", {"k": "null"})), "line": 0})
		elif local != "" and _declares(frame.stmts, local):
			break
	return out


# Of the lines after a local is named, those until the last that has one of its names: what is done later no one sees by
# them
static func _while_read(after: Array, names: Array) -> Array:
	var last := -1
	for i in after.size():
		if names.any(func(name: String) -> bool: return _mentions(after[i], name)):
			last = i
	return after.slice(0, last + 1)


# The names of `ctx`'s function and of its fields that `node` gives what `name` holds, and those it gives it to in turn
# (`parts`: whether an element of it is an array too; `made`: the locals declared on the way)
static func _handed_on(ctx: PurrLowerCtx, node, name: String, parts: bool, out: Dictionary, made := {}) -> void:
	if node is Array:
		for part in node:
			_handed_on(ctx, part, name, parts, out, made)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "var":
		made[node.name] = true
	var into := {}
	if node.get("k", "") in ["var", "assign"] and node.get("op", "=") == "=" and node.get("value") is Dictionary \
			and (parts or not PurrLowerLists.written(node.value).k in ["index", "data_some"]) and ctx.lower.order.sources(node.value, {}, ctx.fname).keys().any(func(n: String) -> bool: return n == name or out.has(n)):
		if node.k == "var":
			into[node.name] = PurrLowerOrder.LOCAL
		else:
			into[_last(node.target)] = PurrLowerOrder.LOCAL if node.target.k == "name" and (ctx.locals.has(node.target.id) or made.has(node.target.id)) else PurrLowerOrder.FIELD
	elif node.get("k", "") == "call" and node.callee.k in ["name", "attr"]:
		var kept := ctx.lower.order.stores(node.callee.id if node.callee.k == "name" else node.callee.name)
		for i in kept:
			if i < node.args.size() and ctx.lower.order.sources(node.args[i], {}, ctx.fname).keys().any(func(n: String) -> bool: return n == name or out.has(n)):
				for field in kept[i]:
					into[field] = PurrLowerOrder.FIELD
	into.erase("")
	into.erase(name)
	out.merge(into)
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_handed_on(ctx, node[key], name, parts, out, made)


# What holds the array a value is, a local that is another name of a place told as that place
static func _held_by(ctx: PurrLowerCtx, value: Dictionary) -> Dictionary:
	var out := {}
	var sources := ctx.lower.order.sources(value, {}, ctx.fname)
	for name: String in sources:
		if sources[name] == PurrLowerOrder.LOCAL and ctx.aliases.has(name):
			out.merge(_held_by(ctx, ctx.aliases[name]) if not ctx.aliases[name].get("own", false) else {ctx.aliases[name].id: PurrLowerOrder.FIELD})
		else:
			out[name] = sources[name]
	return out


static func _fields(ctx: PurrLowerCtx, sources: Dictionary) -> Array:
	return sources.keys().filter(func(name: String) -> bool: return sources[name] == PurrLowerOrder.FIELD or not ctx.locals.has(name))


static func _declares(stmts: Array, name: String) -> bool:
	return stmts.any(func(s: Dictionary) -> bool: return s.k == "var" and s.name == name)


static func _mentions(node, name: String) -> bool:
	return PurrLowerOrder.names_in(node).has(name)
