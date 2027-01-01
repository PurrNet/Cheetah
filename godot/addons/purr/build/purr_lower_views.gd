## What the names in a `Simulated.view` lambda become (PurrLowerCtx._view_call). The game compiles the views in a script of their
## own (PurrRunner.views_source): it's handed the node and the match's values, and has none of the names the lambda's script has
@tool
class_name PurrLowerViews
extends RefCounted

# The names a view has as they stand: GDScript's types in small letters, and a `match`'s `_`
const _ITS_OWN := ["int", "float", "bool", "void", "_"]
const _TYPED := ["int", "float", "bool", "String", "Vector2", "Vector3"]
const _OPEN := ["(", "[", "{"]
const _CLOSE := [")", "]", "}"]

var _toks: Array
var _begins := {}    # the indexes of the tokens a line begins with
var _lambdas := []   # those in the view: [the index of its `(`, the one after its last, its parameters' names]
var _first := 0      # the number of the first `a0` that's free, and so are those after it


func _init(toks: Array, raw: String, body_start: int) -> void:
	_toks = toks
	var end := body_start   # of the one before
	for i in toks.size():
		var between := raw.substr(end - body_start, toks[i].pos - end)
		if "\n" in between and between.get_slice("\n", 0).strip_edges() != "\\":
			_begins[i] = true
		end = toks[i].end
		if toks[i].k == "ident" and toks[i].text.begins_with("a") and toks[i].text.substr(1).is_valid_int():
			_first = maxi(_first, toks[i].text.substr(1).to_int() + 1)
	for i in toks.size() - 2:
		if toks[i].text == "func" and toks[i].k == "kw":
			_read_lambda(i + 1 if _is_op(i + 1, ["("]) else i + 2)


func _read_lambda(open: int) -> void:
	var names := {}
	var i := open + 1
	while i < _toks.size() and not _is_op(i, [")"]):
		if _toks[i].k == "ident" and (_is_op(i - 1, ["(", ","]) or _is_op(i - 1, ["."]) and _is_op(i - 2, ["."])):   # `...rest`
			names[_toks[i].text] = true
		i = _closing(i) + 1
	while i < _toks.size() and not _is_op(i, [":"]):   # `-> int:`
		i = _closing(i) + 1
	# It ends where what it's written in goes on. So it does with its line, or if it has lines of its own, at one further out
	var col := 0
	i += 1
	var first := i
	while i < _toks.size() and not _is_op(i, _CLOSE) and (not _is_op(i, [","]) or is_pattern(i)):
		if _begins.has(i):
			if col == 0 and _is_op(i - 1, [":"]):
				col = _toks[i].col
			if (col == 0 or _toks[i].col < col) and not _is_else(i, first):
				break
		i = _closing(i) + 1
	_lambdas.append([open, i, names])


# Whether the line beginning at `i` is the `else:` of an `if` on a lambda's own line, `var f := func(n): if n > 2: a()`, which is
# written under that line. `first`: the index of what's first in the lambda
func _is_else(i: int, first: int) -> bool:
	if not _toks[i].text in ["elif", "else"] or _begins.has(first):
		return false
	var open := 0    # the `if`s on that line that have no `else:` yet
	var own := true  # whether `k` is on it, or on the line of an `else:` under it
	var k := first
	while k < i:
		if _begins.has(k):
			own = _toks[k].col == _toks[i].col
		if own and _toks[k].k == "kw":
			open += int(_toks[k].text == "if" and _is_op(k - 1, [":", ";"])) - int(_toks[k].text == "else" and _is_op(k + 1, [":"]))
		k = _closing(k) + 1
	while first > 0 and not _is_statement(first):
		first -= 1
	return open > 0 and _toks[i].col == _toks[first].col


func _is_op(i: int, ops: Array) -> bool:
	return i >= 0 and i < _toks.size() and _toks[i].k == "op" and _toks[i].text in ops


# The index of the bracket that closes the one at `i`, `i` where there is none
func _closing(i: int) -> int:
	var depth := 0
	for k in range(i, _toks.size()):
		depth += int(_is_op(k, _OPEN)) - int(k > i and _is_op(k, _CLOSE))
		if depth <= 0:
			return k
	return _toks.size() - 1


# The index of the bracket that what's at `i` is in, -1 for none
func _around(i: int) -> int:
	var depth := 0
	for k in range(i - 1, -1, -1):
		if depth == 0 and _is_op(k, _OPEN):
			return k
		depth += int(_is_op(k, _CLOSE)) - int(_is_op(k, _OPEN))
	return -1


# The index of the `match` that the line beginning at `i` is a branch of, -1 for none
func _match_of(i: int) -> int:
	var col: int = _toks[i].col
	var found := -1   # on the line it's at
	var at := i if _begins.has(i) else 0
	while at > 0:
		at -= 1
		if _is_op(at, _CLOSE):
			at = _around(at)
		elif _is_op(at, _OPEN):
			break
		if _toks[at].k == "kw" and _toks[at].text == "match" and not _is_op(at - 1, ["."]):
			found = at
		if _begins.has(at):
			if _toks[at].col < col:
				break
			found = -1
	return found


## Whether the `,` at `i` is between the patterns of a `match`'s branch, `1, 2:`
func is_pattern(i: int) -> bool:
	while i > 0 and not _begins.has(i):
		i -= 1
		if _is_op(i, _CLOSE):
			i = _around(i)
		elif _is_op(i, _OPEN + [":"]):
			return false
	return _match_of(i) >= 0


# Whether a line begins at `i` that doesn't go on with the one before, in a bracket of it
func _is_statement(i: int) -> bool:
	var around := _around(i)
	return _begins.has(i) and (around < 0 or _lambdas.any(func(of: Array) -> bool: return of[0] > around and i >= of[0] and i < of[1]))


# Whether a value ends at `i`
func _is_value(i: int) -> bool:
	return i >= 0 and (_toks[i].k in ["ident", "num", "str"] and not _is_when(i) or _is_op(i, _CLOSE) or _toks[i].text in ["self", "true", "false", "null"])


# Whether what's at `i` is the `when` of a `match`'s branch, `var n when n > 2:`
func _is_when(i: int) -> bool:
	return _toks[i].text == "when" and _toks[i].k == "ident" and not _begins.has(i) and _is_value(i - 1)


# Whether the name at `i` is a parameter of a lambda in the view, or the lambda's own
func _is_of_lambda(i: int) -> bool:
	return i > 0 and _toks[i - 1].text == "func" or _lambdas.any(func(of: Array) -> bool: return i >= of[0] and i < of[1] and of[2].has(_toks[i].text))


# Whether the name at `i` is a dictionary's key, `{hp = 3}`
func _is_key(i: int) -> bool:
	return _is_op(i + 1, ["="]) and _is_op(i - 1, ["{", ","]) and _is_op(_around(i), ["{"])


## Whether the name at `i` is one the view has as it stands
func is_its_own(i: int) -> bool:
	return _toks[i].text in _ITS_OWN or _is_when(i) or _is_of_lambda(i) or _is_key(i)


## The name of the view's value number `n`, which nothing in the view has
func value_name(n: int) -> String:
	return "a%d" % (_first + n)


## Whether what's at `i` is written as a type: `as Mood`, `var m: Mood`, `func(m: Mood)`, `Array[Mood]`. What's after the `var m:` of a
## `match`'s branch isn't
func is_type(i: int) -> bool:
	if i == 0:
		return false
	if _toks[i - 1].text in ["as", "is", "->"] or _is_op(i - 1, [":"]) and i > 2 and _toks[i - 3].text in ["var", "const", "for"] and _match_of(i - 3) < 0:
		return true
	var open := _around(i)
	if _is_op(open, ["["]):
		return open > 0 and _toks[open - 1].text in ["Array", "Dictionary"]
	return _is_op(open, ["("]) and _is_op(i - 1, [":"]) and _lambdas.any(func(of: Array) -> bool: return of[0] == open)


## The script's own enum at `i`: [what the view has for it, the index after it]. That's a member's number, `int` for the type, and
## a dictionary for anything else (`Mood.keys()`)
func enum_at(i: int, members: Dictionary) -> Array:
	if _is_op(i + 1, ["."]) and i + 2 < _toks.size() and members.has(_toks[i + 2].text):
		return [str(members[_toks[i + 2].text]), i + 3]
	if is_type(i):
		return ["int", i + 1]
	return ["{%s}" % ", ".join(members.keys().map(func(name: String) -> String: return "\"%s\": %d" % [name, members[name]])), i + 1]


## The node named by its path at `i` (`$Label`, `$"A b"`, `%Bar/Fill`): [what the view has for it, the index after it], [] for none
func node_at(i: int) -> Array:
	if not _is_op(i, ["$"]) and not (_is_op(i, ["%"]) and (not _is_value(i - 1) or _is_statement(i))):
		return []
	var path := "%" if _is_op(i, ["%"]) else ""
	i += 1
	if _is_op(i, ["/"]):   # `$/root/Main`
		path = "/"
		i += 1
	while i < _toks.size():
		if _is_op(i, ["%"]):
			path += "%"
			i += 1
		path += _toks[i].text
		i += 1
		if not _is_op(i, ["/"]):
			break
		path += "/"
		i += 1
	return ["_self.get_node(\"%s\")" % path.c_escape(), i]


## The type a view can give one of the match's values, "" where the runner hands it over without: a list, a node
static func type_of(type: String) -> String:
	return "int" if type.begins_with("Enum:") else type if type in _TYPED else ""


## The indexes of each `:=` that is a `=` in the view, as what it's given has a type in the script alone. `lost`: where something
## has none in the view, by its `pos`
func untyped(lost: Dictionary) -> Array:
	var out := []
	var names := {}   # the view's own variables that have none either
	for i in _toks.size() - 1:
		if _toks[i].text in ["var", "for"] and _toks[i].k == "kw":
			var name: String = _toks[i + 1].text
			var loses := false
			if _toks[i].text == "for":
				loses = i + 2 < _toks.size() and _toks[i + 2].text == "in" and _loses(i + 3, lost, names)
			elif _match_of(i) >= 0:   # `var n:`, all of what the `match` is of
				loses = _loses(_match_of(i) + 1, lost, names)
			else:   # `[var n, _]:`, a part of it
				loses = not _is_op(i + 2, ["=", ":=", ":"])
			names.erase(name)
			if loses:
				names[name] = true
		elif _is_op(i, [":="]) and i > 0 and _loses(i + 1, lost, names):
			names[_toks[i - 1].text] = true
			out.append(i)
	return out


# Whether the value that begins at `i` has no type for something in it that has none. What a call or an index is given, a list's
# elements and an `if`'s condition say nothing of the type, an `as` all of what's before it, and a text's `%` of what's after
func _loses(i: int, lost: Dictionary, names: Dictionary, in_bracket := false) -> bool:
	var from := i
	var loses := false
	while i < _toks.size() and not _is_op(i, _CLOSE + [",", ";", ":"]) and not (i > from and _begins.has(i) and not in_bracket):
		var t: Dictionary = _toks[i]
		if t.k == "kw" and t.text == "func":
			return false
		if t.k == "kw" and t.text == "as":
			loses = false
		elif t.k == "kw" and t.text == "if":
			while i < _toks.size() - 1 and _toks[i].text != "else":
				i = _closing(i) + 1
		elif _is_op(i, ["%"]) and _toks[i - 1].k == "str":
			while i + 1 < _toks.size() and (_is_value(i + 1) or _is_op(i + 1, _OPEN + ["."])) and (in_bracket or not _begins.has(i + 1)):
				i = _closing(i + 1)
		elif _is_op(i, _OPEN):
			loses = loses or _is_op(i, ["("]) and not _is_value(i - 1) and _loses(i + 1, lost, names, true)
			i = _closing(i)
		elif lost.has(t.pos) or t.k == "ident" and names.has(t.text) and not _is_op(i - 1, ["."]):
			loses = true
		i += 1
	return loses
