## The number each place that holds a player has for nobody. The match keeps a player and "none", and a script writes that
## none as a number of its own: 0, or -1 as in `var seeker := -1`. Each place keeps to one, so that every line that
## compares it is right: the runner gives this machine's code the place's own (`held`, `signals`), and code that asks for
## another is refused with what to write (PGD0135).
@tool
class_name PurrLowerNobody
extends RefCounted

const _OPS := ["==", "!=", "<", ">", "<=", ">="]
const _FLIPPED := {"==": "==", "!=": "!=", "<": ">", ">": "<", "<=": ">=", ">=": "<="}
const _BINDS := ["+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "~", ".", "[", "(", "as"]   # what makes the number or the name part of something more
const _ITEMS := ["get", "front", "back", "pop_back", "pop_front", "pop_at", "pick_random"]

## The owner of a node, which is nobody's as 0 in every game
const OWNER := "owner:.owner_id"

var _numbers := {OWNER: {"number": 0}}   # a place: {number, file, line} where a script first writes its nobody
var _names := {OWNER: "owner_id"}        # ...and the name it has there
var _guess_types := {}   # ...and what it holds there
var _joined := []    # [place, place, file, line, col]: the one is given to the other, or compared with it
var _of := {}        # a place: one that has the same nobody (_root)
var _asked := []     # this machine's lines that compare one with a number: {slot, op, number, said, arm, file, line, col}
var _shown := []     # [a view, its parameter, the parameter's type, place]
var _written := []   # the places whose nobody the game's code has, each by its number there (written)
var _handed := {}    # "<Class>.<function>": the place each parameter of a handler of this machine's comes from
var _guessed := {}   # "any:<name>": the places it can be, where nothing says whose field `<name>` is (_guess)
var _fields := {}     # a name: the fields of the match that have it, [[place, the field], ...] (_find_fields)
var _elsewhere := {}  # ...and what else in the project does (_find_elsewhere)
var held := {}       # for godot.json: {a script's path: {field: type}}, with the nobody in the type (`Player:-1`)
var signals := {}    # ...{signal, or a field's change: {the value's place: type}}
var returns := {}    # ...{worker: type}
var objects := Callable()   # whether a value of a type is one the runner makes, or finds, an object for (PurrLowerData.object_of)
var takes := {}      # ...{worker: {the parameter's place: type}}, those a player is passed in


## A script writes `number` for nobody at `slot`, which it calls `name`
func note(lower: PurrLower, slot: String, name: String, number: int, line: int, col: int) -> void:
	if slot == "" or number > 0:
		return
	if not _numbers.has(slot):
		_numbers[slot] = {"number": number, "file": lower._file, "line": line}
		_names[slot] = name
	elif _numbers[slot].number != number:
		_wrong(lower, slot, name, number, line, col)


## The two hold the same players, so they have one nobody
func join(lower: PurrLower, a: String, b: String, line: int, col: int) -> void:
	if a != "" and b != "" and a != b and OWNER not in [a, b]:
		_joined.append([a, b, lower._file, line, col])


## A view's parameter holds what `slot` does
func shown(view: String, param: String, type: String, slot: String) -> void:
	_shown.append([view, param, type, slot])


## The number that is nobody at `slot`, for the game's code: known once every script is read (settle)
func written(slot: String) -> String:
	if slot in ["", OWNER]:
		return "0"
	if not slot in _written:
		_written.append(slot)
	return "nobody__%d" % _written.find(slot)


## A handler of this machine's is handed what these places hold, in its parameters' order
func hands(cls: String, fn: String, slots: Array) -> void:
	var key := "%s.%s" % [cls, fn]
	_handed[key] = slots if _handed.get(key, slots) == slots else []   # one that hears two of them: neither's


## The parameters of a function of this machine's that hold a player, by name: [place, type]. Its text alone is read,
## `tokens` from its parameters on
func handed(cls: String, fn: String, tokens: Array) -> Dictionary:
	var out := {}
	var slots: Array = _handed.get("%s.%s" % [cls, fn], [])
	var depth := 0
	var next := 0
	for i in tokens.size():
		if next >= slots.size():
			break
		if tokens[i].k == "op":
			depth += 1 if tokens[i].text in ["(", "[", "{"] else -1 if tokens[i].text in [")", "]", "}"] else 0
			if depth == 0:
				break
		elif depth == 1 and tokens[i].k == "ident" and tokens[i - 1].text in ["(", ","]:
			if slots[next] != "":
				out[tokens[i].text] = [slots[next], "PlayerID"]
			next += 1
	return out


## What a script names that reads a player of the match: a node's owner, and the match's fields that hold one
func holders(lower: PurrLower) -> Array:
	var out := ["owner_id"]
	for of: Dictionary in lower._classes.values():
		for table: Dictionary in [of.fields, of.statics]:
			out.append_array(table.keys().filter(func(name: String) -> bool: return str(table[name].type).contains("PlayerID")))
	return out


## `var now := node.holder` in this machine's code: `now` holds what the field does. `at` is the name's token
func names(lower: PurrLower, cls: String, tokens: Array, at: int, looped: bool, in_scope: Array, known: Dictionary) -> void:
	var name: String = tokens[at].text
	known.erase(name)
	var i := at + 1
	while i < tokens.size() and not tokens[i].k in ["newline", "indent", "dedent"] and not tokens[i].text in ["=", ":=", "in", ";"]:
		i += 1
	if i + 1 >= tokens.size() or not tokens[i].text in ["=", ":=", "in"]:
		return
	i += 1
	while i + 2 < tokens.size() and tokens[i].k in ["ident", "kw"] and tokens[i + 1].text == ".":
		i += 2
	var found := _place(lower, cls, tokens, i, in_scope, known)
	if found.is_empty() or found[2] < tokens.size() and not tokens[found[2]].k in ["newline", "indent", "dedent"] and not tokens[found[2]].text in [";", ":"]:
		return
	if looped:
		var g := PurrLower.parse_generic(found[1])
		if g.size() == 2:
			known[name] = [found[0] + "[]", g[1]]
		elif g.size() == 3:
			known[name] = [found[0] + "{}", g[1]]
	else:
		known[name] = [found[0], found[1]]


## The name at `at` in this machine's code: where it holds a player and is compared with a number, the line is looked at
## once the whole game is read (settle). `in_scope`: the scope's names, then the inner scope's, as PurrLower's are
func compared(lower: PurrLower, cls: String, tokens: Array, at: int, in_scope: Array, known: Dictionary) -> void:
	var found := _place(lower, cls, tokens, at, in_scope, known)
	if found.is_empty() or found[1] != "PlayerID":
		return
	var end: int = found[2]
	var first := _start(tokens, at)
	var said := ""
	for i in range(first, end):
		said += {"as": " as ", ",": ", "}.get(tokens[i].text, tokens[i].text) if tokens[i].k != "str" else "\"%s\"" % tokens[i].text
	var before: String = tokens[first - 1].text if first > 0 else ""
	if end < tokens.size() and tokens[end].k == "op" and tokens[end].text in _OPS and not before in _BINDS:
		var right := _number(lower, cls, tokens, end + 1)
		if not right.is_empty() and (right[1] >= tokens.size() or not tokens[right[1]].text in _BINDS):
			_ask(lower, found[0], tokens[end].text, right[0], said, false, tokens[first])
	elif before in _OPS and first >= 2 and (end >= tokens.size() or not tokens[end].text in _BINDS):
		var from := first - 2
		if tokens[from].k == "num" and from > 0 and tokens[from - 1].text == "-":
			from -= 1
		var left := _number(lower, cls, tokens, from)
		if not left.is_empty() and left[1] == first - 1 and (from == 0 or not tokens[from - 1].text in _BINDS):
			_ask(lower, found[0], _FLIPPED[before], left[0], said, false, tokens[from])
	elif before == "match" and end + 2 < tokens.size() and tokens[end].text == ":" and tokens[end + 1].k == "newline":
		var depth := 0
		var i := end + 1
		var starts := false   # at a pattern: a line of the match's own, or after a comma there
		while i < tokens.size():
			if tokens[i].k == "indent":
				depth += 1
				starts = depth == 1
			elif tokens[i].k == "dedent":
				depth -= 1
				starts = depth == 1
				if depth <= 0:
					return
			elif tokens[i].k == "newline":
				starts = depth == 1
			elif starts:
				var arm := _number(lower, cls, tokens, i)
				starts = false
				if not arm.is_empty() and arm[1] < tokens.size() and tokens[arm[1]].text in [",", ":"]:
					_ask(lower, found[0], "==", arm[0], said, true, tokens[i])
					starts = tokens[arm[1]].text == ","
					i = arm[1]
			i += 1


## Once every script is lowered: joins the places, says each line that asks for a number its place never has, and writes
## what the runner gives this machine's code
func settle(lower: PurrLower) -> void:
	for j in _joined:
		var a := _root(j[0])
		var b := _root(j[1])
		if a == b:
			continue
		if _numbers.has(a) and _numbers.has(b) and _numbers[a].number != _numbers[b].number:
			lower._file = j[2]
			lower._error(j[3], j[4], "PGD0135", "`%s` and `%s` hold the same players here, and nobody is %d in the one (%s) and %d in the other (%s). Write one number for nobody in both, for example 0." % [
				_name(a), _name(b), _numbers[a].number, _where(lower, a), _numbers[b].number, _where(lower, b)])
			continue
		if _numbers.has(a):
			_of[b] = a
		else:
			_of[a] = b
	for q in _asked:
		# (where it can be one of several places, the line is wrong only if it is for each)
		var places := [q.slot]
		if _guessed.has(q.slot.trim_suffix("[]")):
			places = _guessed[q.slot.trim_suffix("[]")].map(func(slot: String) -> String: return slot + ("[]" if q.slot.ends_with("[]") else ""))
		if places.any(func(slot: String) -> bool: return _holds(number_of(slot), q.op, q.number) != _holds(1, q.op, q.number)) \
				or places.any(func(slot: String) -> bool: return number_of(slot) != number_of(places[0])):
			continue
		var nobody := number_of(places[0])
		lower._file = q.file
		var root := _root(places[0])
		var why := "`%s` holds a player, and nobody is %d there%s" % [q.said, nobody, " (%s)" % _where(lower, root) if _numbers.has(root) and _numbers[root].has("line") else ""]
		if q.arm:
			lower._error(q.line, q.col, "PGD0135", "%s, so this is never matched. Write `%d`." % [why, nobody])
		else:
			lower._error(q.line, q.col, "PGD0135", "%s, so `%s %s %d` is %s. Write `%s %s %d`." % [why, q.said, q.op, q.number,
				"always true" if _holds(1, q.op, q.number) else "never true", q.said, "!=" if _holds(1, q.op, q.number) else "==", nobody])
	lower._file = ""
	for i in range(_written.size() - 1, -1, -1):   # (nobody__12 before nobody__1)
		lower.text = lower.text.replace("nobody__%d" % i, str(number_of(_written[i])))
	for cls: String in lower._classes:
		var c: Dictionary = lower._classes[cls]
		for table in ["fields", "statics"]:
			for name: String in c[table]:
				var type := _typed(lower.field_ctx_type(c[table][name], cls), "%s:%s.%s" % [table.trim_suffix("s"), cls, name])
				_hold(PurrSchema.NODES.path_join(cls + ".gd") if c.has("purr") else c.file, name, type)
				if type.begins_with("Player:") or type.begins_with("Entity:") or lower.resources.is_one(type):
					signals["Changed<%s%s.%s>" % [cls, "Statics" if table == "statics" else "", name]] = {"0": type, "1": type}
	for type: String in lower.data.types:   # a data class's own
		for name: String in lower.data.types[type].fields:
			_hold(type, name, _typed(lower.data.types[type].fields[name].type, "data:%s.%s" % [type, name]))
	for cls: String in lower._classes:
		for f in lower._classes[cls].funcs:
			var key := "%s.%s" % [cls, f.name]
			if not lower._workers.has(key):
				continue
			var worker := "%s_%s" % [cls, f.name]
			var type := _typed(lower.ret_ctx_type(cls, f.name, f.ret), "ret:" + key)
			if type != "":
				returns[worker] = type
			for i in f.params.size():
				var given := lower.param_ctx_type(cls, f.name, i, f.params[i].type)
				if given.contains("PlayerID") or lower.data.types.keys().any(func(one: String) -> bool: return held.has(one) and given.contains(one)):
					takes[worker] = takes.get(worker, {}).merged({str(i): given})

	for sig: String in lower._signals:
		var params: Array = lower._signals[sig].params
		for i in params.size():
			var type := _typed(lower._ctx_type(params[i].type), "signal:%s.%d" % [sig, i])
			if type != "":
				if not signals.has(sig):
					signals[sig] = {}
				signals[sig][str(i)] = type
	for s in _shown:
		var type := _typed(s[2], s[3])
		if type != "":
			var view: Dictionary = lower.views[s[0]]
			if not view.has("held"):
				view.held = {}
			view.held[s[1]] = type


## The number that is nobody at `slot`: 0 where no script writes one
func number_of(slot: String) -> int:
	return _numbers.get(_root(slot), {}).get("number", 0)


func _hold(of: String, name: String, type: String) -> void:
	if type != "":
		if not held.has(of):
			held[of] = {}
		held[of][name] = type


func _root(slot: String) -> String:
	while _of.has(slot):
		slot = _of[slot]
	return slot


# What the runner makes of a value of `type`, with each player's nobody in it, "" where that's 0 in all of it and it has
# no object of the script's own
func _typed(type: String, slot: String) -> String:
	if type == "PlayerID":
		return "Player:%d" % number_of(slot) if number_of(slot) != 0 else ""
	var g := PurrLower.parse_generic(type)
	if g.size() == 2:
		var one := _typed(g[1], slot + "[]")
		return "Array[%s]" % one if one != "" else ""
	if g.size() == 3:
		var by := _typed(g[1], slot + "{}")
		var one := _typed(g[2], slot + "[]")
		return "Dictionary[%s, %s]" % [by if by != "" else g[1], one if one != "" else g[2]] if by != "" or one != "" else ""
	return type if objects.is_valid() and objects.call(type) else ""


func _wrong(lower: PurrLower, slot: String, name: String, number: int, line: int, col: int) -> void:
	var first: Dictionary = _numbers[slot]
	lower._error(line, col, "PGD0135", "`%s` holds a player, and nobody is %d there%s, so it can't be %d too. Write %d here, and keep anything else in a field of its own." % [
		name, first.number, " (%s)" % _where(lower, slot) if first.has("line") else "", number, first.number])


func _name(slot: String) -> String:
	return _names.get(slot, slot.get_slice(".", slot.get_slice_count(".") - 1).trim_suffix("[]").trim_suffix("{}"))


func _where(lower: PurrLower, slot: String) -> String:
	var at: Dictionary = _numbers[slot]
	if at.line == 0:
		return "in %s" % at.file.get_file()
	return "line %d" % at.line if at.file == lower._file else "line %d of %s" % [at.line, at.file.get_file()]


func _ask(lower: PurrLower, slot: String, op: String, number: int, said: String, arm: bool, at: Dictionary) -> void:
	if number <= 0:
		_asked.append({"slot": slot, "op": op, "number": number, "said": said, "arm": arm, "file": lower._file, "line": at.line, "col": at.col})


static func _holds(a: int, op: String, b: int) -> bool:
	match op:
		"==": return a == b
		"!=": return a != b
		"<": return a < b
		">": return a > b
		"<=": return a <= b
	return a >= b


# What the name at `at` holds: [place, type, the token after it], with the `[i]` or the `.front()` that takes one of a
# list's; [] for what isn't a place of the match's that holds players
func _place(lower: PurrLower, cls: String, tokens: Array, at: int, in_scope: Array, known: Dictionary) -> Array:
	if at >= tokens.size() or tokens[at].k != "ident":
		return []
	var name: String = tokens[at].text
	var slot := ""
	var type := ""
	var alone: bool = at == 0 or tokens[at - 1].text != "."
	if alone and known.has(name):
		slot = known[name][0]
		type = known[name][1]
	elif at > 0 and tokens[at - 1].text in ["$", "%"]:
		return []
	else:
		var of := lower._receiver(cls, tokens, at, in_scope[0], in_scope[1])
		if of == "":
			if alone:
				return []
			var guess := _guess(lower, name)
			slot = guess[0]
			type = guess[1]
		elif name == "owner_id":
			slot = OWNER
			type = "PlayerID"
		for table in ["fields", "statics"]:
			var owner := lower.declaring(of, table, name)
			if owner != "" and slot == "":
				slot = "%s:%s.%s" % [table.trim_suffix("s"), owner, name]
				type = lower._classes[owner][table][name].type
	if not type.contains("PlayerID"):
		return []
	var end := at + 1
	var g := PurrLower.parse_generic(type)
	if g.size() > 1 and end < tokens.size():
		if tokens[end].text == "[":
			end = _closed(tokens, end)
		elif tokens[end].text == "." and end + 2 < tokens.size() and tokens[end + 1].text in _ITEMS and tokens[end + 2].text == "(":
			end = _closed(tokens, end + 2)
		else:
			return [slot, type, end]
		return [slot + "[]", g.back(), end]
	return [slot, type, end]


# Whose field `node.<name>` is where the script doesn't say what `node` is (`$Player.holder`, `get_node(path).holder`):
# a simulated class's, where nothing else of the project or of Godot has the name. [place, type], ["", ""] where it can't be told
func _guess(lower: PurrLower, name: String) -> Array:
	var key := "any:" + name
	if not _guessed.has(key):
		var places := []
		var types := {}
		if name == "owner_id":
			places.append(OWNER)
			types["PlayerID"] = true
		if _fields.is_empty():
			_find_fields(lower)
		for of: Array in _fields.get(name, []):
			places.append(of[0])
			types[of[1].type] = true
		if types.size() != 1 or not str(types.keys()[0]).contains("PlayerID") \
				or Array(ClassDB.get_class_list()).any(func(cls: String) -> bool: return ClassDB.class_get_property_getter(cls, name) != &"") \
				or _is_elsewhere(lower, name):
			places = []
		_guessed[key] = places
		_guess_types[key] = types.keys()[0] if not places.is_empty() else ""
	return [key, _guess_types[key]] if not _guessed[key].is_empty() else ["", ""]


# ...both of every name at once, as the first is asked for: all classes are declared by then
func _find_fields(lower: PurrLower) -> void:
	for cls: String in lower._classes:
		for table in ["fields", "statics", "local_fields"]:
			for name: String in lower._classes[cls].get(table, {}):
				_fields.get_or_add(name, []).append(["%s:%s.%s" % [table.trim_suffix("s"), cls, name], lower._classes[cls][table][name]])
	for type: String in lower.data.types:
		for name: String in lower.data.types[type].fields:
			_fields.get_or_add(name, []).append(["data:%s.%s" % [type, name], lower.data.types[type].fields[name]])


# Whether a script that isn't simulated has a field of this name, or a dictionary with such a key
func _is_elsewhere(lower: PurrLower, name: String) -> bool:
	if _elsewhere.is_empty():
		var its := RegEx.create_from_string("\\b(?:var|const|func|signal|enum)(?=\\s+(\\w+))|[\"'](?=(\\w+)[\"'])|[{,](?=\\s*(\\w+)\\s*=)")
		_elsewhere[""] = true
		for s: Dictionary in lower.plain_scripts + lower.other_scripts:
			for m in its.search_all(s.text):
				_elsewhere[m.get_string(1) + m.get_string(2) + m.get_string(3)] = true
	return _elsewhere.has(name)


# Where what the name at `at` is a field of starts: `$Player.holder`'s $, `get_node("Player").holder`'s get_node
static func _start(tokens: Array, at: int) -> int:
	var first := at
	while first >= 2 and tokens[first - 1].text == ".":
		first -= 2
		while tokens[first].k == "op" and tokens[first].text in [")", "]"]:
			var depth := 0
			while first > 0:
				depth += 1 if tokens[first].text in [")", "]"] else -1 if tokens[first].text in ["(", "["] else 0
				if depth == 0:
					break
				first -= 1
			if first == 0 or tokens[first - 1].k != "ident" and not tokens[first - 1].text in [")", "]"]:
				break
			first -= 1
	var path := first   # `$Level/Player`
	while path >= 2 and tokens[path - 1].text == "/" and tokens[path - 2].k in ["ident", "kw"]:
		path -= 2
	return path - 1 if path > 0 and tokens[path - 1].text in ["$", "%"] else first


# The token after the bracket that closes the one at `at`
static func _closed(tokens: Array, at: int) -> int:
	var depth := 0
	for i in range(at, tokens.size()):
		if tokens[i].k == "op":
			depth += 1 if tokens[i].text in ["(", "[", "{"] else -1 if tokens[i].text in [")", "]", "}"] else 0
			if depth == 0:
				return i + 1
	return tokens.size()


# The whole number written at `at`, or a script's constant that is one: [number, the token after it], [] for neither
func _number(lower: PurrLower, cls: String, tokens: Array, at: int) -> Array:
	var minus: bool = at < tokens.size() and tokens[at].text == "-"
	if minus:
		at += 1
	if at >= tokens.size():
		return []
	if tokens[at].k == "num" and not tokens[at].get("is_float", false):
		return [-tokens[at].text.to_int() if minus else tokens[at].text.to_int(), at + 1]
	if tokens[at].k != "ident":
		return []
	var of := cls
	if at + 2 < tokens.size() and tokens[at + 1].text == "." and lower._classes.has(tokens[at].text):
		of = tokens[at].text
		at += 2
	var n = constant(lower, of, tokens[at].text)
	return [-n if minus else n, at + 1] if n is int else []


## What the constant `name` of a class is where it's a whole number written there, null for any other
static func constant(lower: PurrLower, cls: String, name: String) -> Variant:
	var consts = lower._systems[cls].consts if lower._systems.has(cls) else {}
	var owner := lower.declaring(cls, "consts", name)
	if owner != "":
		consts = lower._classes[owner].consts
	return whole(consts[name].value) if consts.has(name) and consts[name].get("value") is Dictionary else null


static func whole(e: Dictionary) -> Variant:
	match e.k:
		"num":
			return null if e.is_float else e.text.to_int()
		"paren":
			return whole(e.e)
		"unary":
			var n = whole(e.e)
			return -n if n is int and e.op == "-" else null
	return null
