## The objects that are in two places for a while, as `PurrLowerData` reads a function in its order:
##
##     low.append(slots[0]); gold -= 1; slots.remove_at(0)
##     for s in slots: if s.count < 3: low.append(s) else: keep.append(s)
##     slots = keep
##
## In Godot each is one object all along, and the match has a copy in each place. The two are the same until something
## changes one, so nothing shows it where the first place gives its own up before that. Each one put somewhere while it is
## kept elsewhere is noted here, and forgotten once its place is emptied; one that is changed first, put in a third place,
## or never given up is what an error is said of, on the line that put it.
@tool
class_name PurrLowerTwice
extends RefCounted

var data: PurrLowerData
var asking: Array = []   # the tests around the line being read: {e, no: whether its answer was no, reads}
var rests: Array = []    # the lines that may still run, by block: {depth, lines}
var turn := 0            # the loop whose element is being changed: what it had before that is another
var stepping := ""       # a number is being changed by this: `i += 1`


func _init(d: PurrLowerData) -> void:
	data = d


# Those there are now, by id. Each is never changed itself: the ways to a line have their own
func all() -> Dictionary:
	return data._gone.get("twice", {})


func keep(them: Dictionary) -> void:
	data._gone.erase("twice")
	if not them.is_empty():
		data._gone["twice"] = them


func _note(id: int, with: Dictionary) -> void:
	keep(all().merged({id: all()[id].merged(with, true)}, true))


func _forget(id: int) -> void:
	var them := all().duplicate()
	them.erase(id)
	keep(them)


## The ways to here
static func joined(ends: Array) -> Dictionary:
	var out := {}
	for end in ends:
		var them: Dictionary = end.get("twice", {})
		for id in them:
			var one: Dictionary = them[id]
			if out.has(id):
				var other: Dictionary = out[id]
				one = one.merged({"loose": one.loose or other.loose, "stuck": one.stuck or other.stuck, "past": one.past and other.past,
					"step": one.step if one.step == other.step else "?", "tests": one.tests if one.tests.size() < other.tests.size() else other.tests}, true)
			out[id] = one
	return out


# ---------------------------------------------------------------------------
# One put somewhere

## `r`, which stays where it is for now, is put in another place: whether that may be. `message`: what is wrong if it turns
## out not to
func put(r: Dictionary, at: Dictionary, message: String) -> bool:
	var into: Dictionary = data._into
	if into.get("op", "") == "call" or r.path == "" or not r.get("also", []).is_empty():
		return false
	var d := {"bind": 0, "place": r.path, "node": {}, "list": {}, "to": into.get("to", ""), "name": into.get("at", ""), "at": at, "message": message, "turn": 0,
		"past": false, "loose": false, "stuck": false, "index": "", "step": "", "tests": [], "reads": [], "far": []}
	var loop: Dictionary = r.get("loop", {})
	if r.cat == "shared":
		var asks: Array = r.get("asks", [])
		if r.get("whole", false):
			d.place += "/[]"
			d.list = r.get("of", {})
			if into.get("op", "") == "=" and d.to != "":
				d.to += "/[]"   # (an array of its own)
		elif not loop.is_empty():
			d.list = loop.get("list", {})
			asks = loop.get("asks", [])
		if d.list.is_empty():
			return false
		d.loose = true
		d.tests = asks.duplicate()
	elif r.has("named"):
		d.bind = r.named.id
		d.node = r.named.get("of", {})
		d.list = r.named.get("list", {})
		d.loose = r.named.loose
		d.tests = r.named.get("asks", []).duplicate()
	else:
		d.node = r.n
	if d.node.get("k", "") in ["index", "data_get"]:
		d.list = d.node.obj
		var index: Dictionary = d.node.index
		var number := data._look(index.id) if index.k == "name" else {}
		if number.get("kind", "") == "plain":
			d.index = number.path
	if into.get("op", "") in ["append_array", "merge"] and r.cat != "shared":   # the elements of an array
		d.list = d.node
		d.node = {}
		d.loose = true
		d.place += "/[]"
	if not loop.is_empty():
		d.turn = loop.turn
	var ending := false
	if not d.node.is_empty():
		var seen := {}
		data._reads(seen, d.node)
		d.reads = seen.reads
		d.loose = d.loose or seen.loose
		ending = seen.ending
	if not d.list.is_empty():
		var seen := {}
		data._reads(seen, d.list)
		d.far = seen.reads
		d.stuck = seen.loose
	# (Put in the same array, it may move the others along)
	if into.get("list", "") != "" and into.list == d.place.left(d.place.rfind("/")) and (into.op in ["insert", "push_front"] or ending):
		d.loose = true
	d.tests.append_array(around(at))
	if _clashes(d):
		return false
	data._ids += 1
	keep(all().merged({data._ids: d}))
	return true


# Whether it may be one that is in two places already
func _clashes(d: Dictionary) -> bool:
	if d.to.count("/") > d.place.count("/") and not d.place.contains("[]") and PurrLowerData._covers(d.place, d.to):
		return true   # in itself (`slots.append(slots[0])` is beside it)
	return all().values().any(func(other): return other.to != "" and PurrLowerData._meets(other.to, d.place) or PurrLowerData._meets(other.place, d.place) and not _apart(other, d))


# Whether two are never one object: a loop's of different turns, or asked opposite tests that nothing changed the answers of
static func _apart(a: Dictionary, b: Dictionary) -> bool:
	return a.past and a.turn != 0 and a.turn == b.turn or a.index != "" and a.index == b.index and a.step in ["+", "-"] or opposite(a.tests, b.tests)


## Whether nothing passes both of two rows of tests
static func opposite(a: Array, b: Array) -> bool:
	return a.any(func(p): return b.any(func(q): return _never_both(p, q)))


static func _never_both(p: Dictionary, q: Dictionary) -> bool:
	if p.e.is_empty() or q.e.is_empty():
		return false
	if p.no != q.no:
		return PurrLowerData._alike(p.e, q.e)
	return PurrLowerData._alike(PurrLowerData._not(p.e), PurrLowerData._bare(q.e)) or PurrLowerData._alike(PurrLowerData._bare(p.e), PurrLowerData._not(q.e))


# ---------------------------------------------------------------------------
# Tests

## Those asked around the line being read, of `one`
func around(one := {"k": ""}) -> Array:
	return asking.map(func(test): return {"e": _said(test.e, one), "no": test.no, "reads": test.reads})


## `tests` without those that what is at `path` was asked for
static func still(tests: Array, path: String) -> Array:
	return tests.filter(func(test): return not test.reads.any(func(read): return PurrLowerData._meets(path, read)))


## A test asked around what comes next: `if s.count < 3:`, or `no`, after its `else`
func ask(e: Dictionary, no: bool) -> void:
	asking.append({"e": e, "no": no, "reads": _read_by(e, "")} if PurrLowerData._calm(e) else {"e": {}, "no": no, "reads": []})


## What a filter asks: `func(s): return s.count < 3`
func asks(lambda: Dictionary) -> Array:
	if lambda.get("k", "") != "lambda" or not lambda.has("value") or lambda.params.size() != 1 or not PurrLowerData._calm(lambda.value):
		return []
	var each: String = lambda.params[0].name
	return [{"e": _said(lambda.value, {"k": "name", "id": each}), "no": false, "reads": _read_by(lambda.value, each)}]


# A test with the element it is asked of as `_`, and what else it names by its place. {} for one that was asked of what changed since
func _said(e: Variant, one: Dictionary) -> Variant:
	if e is Array:
		return e.map(func(part): return _said(part, one))
	if not e is Dictionary:
		return e
	if e.has("k") and (e.k == "name" and one.k == "name" and e.id == one.id or PurrLowerData._alike(e, one)):
		return {"k": "name", "id": "_"}
	if e.get("k", "") == "name":
		var b := data._look(e.id)
		return e if e.id == "_" else {"k": "name", "id": "self." + e.id if b.is_empty() else b.path}
	if e.get("k", "") == "attr" and e.obj.k == "name" and e.obj.id == "self":
		return {"k": "name", "id": "self." + e.name}
	var out := {}
	for key in e:
		if not key in ["line", "col"]:
			out[key] = _said(e[key], one)
	return out


func _read_by(e: Dictionary, but: String) -> Array:
	var out := []
	for name: String in PurrLowerOrder.names_in(e):
		if name != but:
			var b := data._look(name)
			out.append_array([b.path] if not b.is_empty() else data._chain(data._cls).map(func(c): return "%s.%s" % [c, name]))
	return out


## Whether the local `at`, which `slots.find_custom(...)` gave, isn't the -1 of one that found nothing, by what was asked
func is_index(at: Dictionary) -> bool:
	return asking.any(func(test): return test.e.get("k", "") != "" and _above(PurrLowerData._bare(test.e), test.no, at.id))


static func _above(e: Dictionary, no: bool, name: String) -> bool:
	if e.k == "binary" and e.op in ["and", "&&"] and not no:
		return _above(PurrLowerData._bare(e.l), no, name) or _above(PurrLowerData._bare(e.r), no, name)
	if e.k == "binary" and e.op in ["or", "||"] and no:
		return _above(PurrLowerData._bare(e.l), no, name) or _above(PurrLowerData._bare(e.r), no, name)
	if e.k != "binary" or e.l.k != "name" or e.l.id != name:
		return false
	var right := PurrLowerOrder.text(e.r)
	return [e.op, right] in ([["<", "0"], ["==", "-1"], ["<=", "-1"]] if no else [[">=", "0"], ["!=", "-1"], [">", "-1"]])


# ---------------------------------------------------------------------------
# What a line does to them

## Something in what is at `path` is changed
func changed(path: String) -> void:
	for test in asking + _bound_asks():
		if test.reads.any(func(read): return PurrLowerData._meets(path, read)):
			test.e = {}
	var deep := path.count("/")
	var inside := func(place: String) -> bool: return place != "" and deep > place.count("/") and PurrLowerData._covers(place, path)
	for id in all():
		var d: Dictionary = all()[id]
		if inside.call(d.to) or inside.call(d.place) and not (d.past and d.turn != 0 and d.turn == turn):
			_blame(id)
			continue
		var with := {}
		if d.reads.any(func(read): return PurrLowerData._meets(path, read)):
			var step := stepping if d.index != "" and PurrLowerData._meets(path, d.index) else ""
			with = {"loose": true, "turn": 0 if d.index != "" and step != "" else d.turn, "step": step if step != "" and d.step in ["", step] else "?"}
		if d.far.any(func(read): return PurrLowerData._meets(path, read)):
			with["stuck"] = true
		var tests := still(d.tests, path)
		if tests.size() < d.tests.size():
			with["tests"] = tests
		if not with.is_empty():
			_note(id, with)


func _bound_asks() -> Array:
	var out := []
	for scope in data._scopes:
		for b in scope.values():
			out.append_array(b.get("asks", []))
	return out


## What is at `path` may have gone somewhere else, by a function's lines or as a value of this one's
func gone(path: String) -> void:
	if path != "":
		for id in all():
			if PurrLowerData._meets(path, all()[id].place) or all()[id].to != "" and PurrLowerData._meets(path, all()[id].to):
				_blame(id)


## The elements of an array move along
func shifted(list: String) -> void:
	for id in all():
		var d: Dictionary = all()[id]
		var with := {}
		if PurrLowerData._covers(list + "/[]", d.place):
			with = {"loose": true, "stuck": d.stuck or d.place.count("/") > list.count("/") + 1 and not d.list.is_empty(), "place": _anywhere(d.place, list)}
		if d.to != "" and PurrLowerData._covers(list + "/[]", d.to):
			with["to"] = _anywhere(d.to, list)
		if not with.is_empty():
			_note(id, with)


# `slots/[0]/.gem` as `slots/[]/.gem`
static func _anywhere(place: String, list: String) -> String:
	var parts := place.split("/")
	parts[list.count("/") + 1] = "[]"
	return "/".join(parts)


## An object, or a list of them, that a local had alone is put in `into`, or handed on where that is ""
func moved(r: Dictionary, into: Dictionary) -> void:
	if r.path == "":
		return
	var to: String = into.get("to", "")
	if into.get("op", "") in ["append_array", "merge"]:
		to = to.trim_suffix("/[]")
	for id in all():
		var d: Dictionary = all()[id]
		if PurrLowerData._meets(r.path, d.place):
			_blame(id)
		elif d.to != "" and PurrLowerData._covers(r.path, d.to):
			if to == "":
				_blame(id)
			else:
				_note(id, {"to": to + "/".join([""] + Array(d.to.split("/")).slice(r.path.count("/") + 1))})


## What a line made (`[slots[0], slots[1]]`) is at `to` now
func made(to: String) -> void:
	for id in all():
		if all()[id].to == "":
			_note(id, {"to": to})


func _blame(id: int) -> void:
	data._err(all()[id].at, "PGD0124", all()[id].message)
	_forget(id)


## A loop's next turn, where each has another element: those of the ones before are others
func next(turn_of: int) -> void:
	if turn_of != 0:
		for id in all():
			if all()[id].turn == turn_of:
				_note(id, {"past": true})


## Other code may run, or the function ends, with these in two places
func told() -> void:
	for id in all():
		_blame(id)


# ---------------------------------------------------------------------------
# Given up

## `on = v`: what was there is nowhere now, but for those of its own that `v` has (`itself`)
func replaced(on: Dictionary, path: String, v: Dictionary, itself: bool) -> void:
	_own_now(on, v.get("asks", []) if itself else null)
	for id in all():
		var d: Dictionary = all()[id]
		var whole: bool = not d.loose and PurrLowerData._alike(d.node, on)
		if itself and whole:   # `last = hand`, `hand = hand.filter(...)`: those it keeps are in both
			_blame(id)
		elif whole or _under(d, on) and (not itself or opposite(d.tests, v.get("asks", []))):
			_given(id)
		elif itself and _under(d, on):
			shifted(path)


## `slots.remove_at(i)`, `slots.clear()`, alone on a line. `named`: the local that names what is taken out, `slots.erase(s)`
func removed(on: Dictionary, path: String, name: String, args: Array, named := 0) -> void:
	if name == "clear":
		_own_now(on, null)
	for id in all():
		var d: Dictionary = all()[id]
		if _under(d, on) if name == "clear" else (d.bind == named and not d.past if named != 0 else not d.loose and data._taken_by(d.node, on, name, args)):
			_given(id)
	if name != "clear":
		shifted(path)


# Whether it is one of the array's `on`, or in one
static func _under(d: Dictionary, on: Dictionary) -> bool:
	return not d.stuck and not d.list.is_empty() and (PurrLowerData._alike(d.list, on) or PurrLowerData._inside(d.list, on)) or d.list.is_empty() and PurrLowerData._inside(d.node, on)


func _given(id: int) -> void:
	var d: Dictionary = all()[id]
	_forget(id)
	data._effect("takes", d.place)
	for scope in data._scopes:
		for b in scope.values():
			if b.kind == "alias" and not data._gone.has(b.id) and PurrLowerData._covers(d.place, b.path):
				data._gone[b.id] = {"line": d.at.line, "why": "stored", "at": d.name}
			elif b.has("names") and PurrLowerData._covers(d.place, b.names.path):
				data._gone[-b.id] = {"line": d.at.line, "why": "stored"}
	_follow(d.place, d.to, d.at.line)


# What is read of copies of what was at `place` is of what is at `to` too from here on
func _follow(place: String, to: String, line: int) -> void:
	data._unseen(func(there): return PurrLowerData._meets(place, there))
	for scope in data._scopes:
		for b in scope.values():
			if data._gone.has(b.id):
				continue
			if b.kind == "shared" and data._from(b).any(func(from): return PurrLowerData._meets(place, from)):
				var whole: bool = b.get("whole", false)
				if to == "" or whole and not to.ends_with("/[]"):
					data._lose(b, line, "taken")
				elif not data._from(b).has(to):
					b.also = b.get("also", []) + [to.trim_suffix("/[]") if whole else to]
			elif b.copies.any(func(from): return PurrLowerData._meets(place, from)):
				data._lose(b, line, "taken")


# `var dead := foes.filter(func(f): return f.hp <= 0)`, where `foes` keeps the others, or none: `dead` has them alone now
func _own_now(on: Dictionary, asks: Variant) -> void:
	var found := []
	for b in data._scopes.back().values():
		if b.kind == "shared" and b.get("whole", false) and not data._gone.has(b.id) and b.get("also", []).is_empty() and not b.loose and not b.get("of", {}).is_empty() \
				and PurrLowerData._alike(b.of, on) and (asks == null or opposite(b.get("asks", []), asks)):
			found.append(b)
	for b in found:
		var place: String = b.path + "/[]"
		if found.any(func(other): return not is_same(other, b) and not opposite(other.get("asks", []), b.get("asks", []))) \
				or all().values().any(func(d): return PurrLowerData._meets(d.place, place) and not opposite(d.tests, b.get("asks", []))):
			continue   # (two of them may have one object)
		b.kind = "own"
		b.path = "@%d" % b.id
		b.whole = false
		b.erase("of")
		data._effect("takes", place)
		_follow(place, b.path + "/[]", 0)


# ---------------------------------------------------------------------------
# Locals

## After a line: one in a list only this function has, which no later line names, is in one place
func settle() -> void:
	for id in all():
		var d: Dictionary = all().get(id, {})
		if d.is_empty():
			continue
		if d.to == "":
			_blame(id)
		elif _dies(d.place):
			_given(id)
		elif _dies(d.to):
			_forget(id)
			_follow(d.to, "", d.at.line)


## A function gives `r` back, or ends
func ends(r: Dictionary) -> void:
	if r.get("path", "") != "" and r.get("cat", "") in ["own", "place", "shared", "picked"]:
		moved(r, {})
	rests.push_back({"depth": 0, "lines": [], "end": true})
	settle()
	rests.pop_back()
	told()


# Whether what is at `place` is a local's alone, and nothing after this line names it, or anything there
func _dies(place: String) -> bool:
	if not place.begins_with("@"):
		return false
	var root := place.get_slice("/", 0)
	for depth in data._scopes.size():
		for name in data._scopes[depth]:
			var b: Dictionary = data._scopes[depth][name]
			if (b.path == root and b.kind != "alias" or b.kind == "alias" and PurrLowerData._meets(b.path, place)) and _later(name, depth):
				return false
	return true


func _later(name: String, depth: int) -> bool:
	if not rests.is_empty() and rests.back().has("end"):
		return false
	return rests.any(func(rest): return rest.depth >= depth and PurrLowerOrder.names_in(rest.lines).has(name))
