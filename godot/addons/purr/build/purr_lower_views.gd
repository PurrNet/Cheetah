## What the names in a `Simulated.view` lambda become (PurrLowerCtx._view_call). The game compiles the views in a script of their
## own (PurrRunner.views_source): it's handed the node and the match's values, and has none of the names the lambda's script has
@tool
class_name PurrLowerViews
extends RefCounted

## The names a view has as they stand: GDScript's types in small letters, and a `match`'s `_`
const ITS_OWN := ["int", "float", "bool", "void", "_"]
const _TYPED := ["int", "float", "bool", "String", "Vector2", "Vector3"]
const _OPEN := ["(", "[", "{"]
const _CLOSE := [")", "]", "}"]

var _toks: Array
var _begins := {}    # the indexes of the tokens a line begins with
var _lambdas := []   # those in the view: [the index of its `(`, the one after its last, its parameters' names]


func _init(toks: Array, raw: String, body_start: int) -> void:
	_toks = toks
	for i in range(1, toks.size()):
		var between := raw.substr(toks[i - 1].end - body_start, toks[i].pos - toks[i - 1].end)
		if "\n" in between and between.get_slice("\n", 0).strip_edges() != "\\":
			_begins[i] = true
	for i in toks.size() - 2:
		if toks[i].text == "func" and toks[i].k == "kw":
			_read_lambda(i, i + 1 if _is_op(i + 1, ["("]) else i + 2)


func _read_lambda(from: int, open: int) -> void:
	var names := {}
	var i := open + 1
	while i < _toks.size() and not _is_op(i, [")"]):
		if _toks[i].k == "ident" and _is_op(i - 1, ["(", ","]):
			names[_toks[i].text] = true
		i = _closing(i) + 1
	# It ends where what it's written in goes on, or at a line that begins no further in than its own
	var first := from
	while first > 0 and not _begins.has(first):
		first -= 1
	i += 1
	while i < _toks.size() and not _is_op(i, _CLOSE + [","]) and not (_begins.has(i) and _toks[i].col <= _toks[first].col):
		i = _closing(i) + 1
	_lambdas.append([open, i, names])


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


# Whether a line begins at `i` that doesn't go on with the one before, in a bracket of it
func _is_statement(i: int) -> bool:
	var around := _around(i)
	return _begins.has(i) and (around < 0 or _lambdas.any(func(of: Array) -> bool: return of[0] > around and i >= of[0] and i < of[1]))


# Whether a value ends at `i`
func _is_value(i: int) -> bool:
	return i >= 0 and (_toks[i].k in ["ident", "num", "str"] or _is_op(i, _CLOSE) or _toks[i].text in ["self", "true", "false", "null"])


## Whether the name at `i` is a parameter of a lambda in the view, or the lambda's own
func is_of_lambda(i: int) -> bool:
	return i > 0 and _toks[i - 1].text == "func" or _lambdas.any(func(of: Array) -> bool: return i >= of[0] and i < of[1] and of[2].has(_toks[i].text))


## Whether the name at `i` is a dictionary's key, `{hp = 3}`
func is_key(i: int) -> bool:
	return _is_op(i + 1, ["="]) and _is_op(i - 1, ["{", ","]) and _is_op(_around(i), ["{"])


## Whether what's at `i` is written as a type: `as Mood`, `var m: Mood`, `func(m: Mood)`, `Array[Mood]`
func is_type(i: int) -> bool:
	if i == 0:
		return false
	if _toks[i - 1].text in ["as", "is", "->"] or _is_op(i - 1, [":"]) and i > 2 and _toks[i - 3].text in ["var", "const", "for"] and not _begins.has(i):
		return true
	var open := _around(i)
	if _is_op(open, ["["]):
		return open > 0 and _toks[open - 1].text in ["Array", "Dictionary"]
	return _is_op(open, ["("]) and _is_op(i - 1, [":"]) and _lambdas.any(func(of: Array) -> bool: return of[0] == open)


## The script's own enum at `i`: [what the view has for it, the index after it]. That's a member's number, `int` for the type, and
## a dictionary for anything else (`Mood.keys()`)
func enum_at(i: int, members: Dictionary) -> Array:
	if _is_op(i + 1, ["."]) and members.has(_toks[i + 2].text):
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
			names.erase(name)
			var bound: bool = _toks[i].text == "var" and not _is_op(i + 2, ["=", ":="]) and (not _is_op(i + 2, [":"]) or _begins.has(i + 3))
			if bound or _toks[i].text == "for" and _toks[i + 2].text == "in" and _loses(i + 3, lost, names):
				names[name] = true
		elif _is_op(i, [":="]) and i > 0 and _loses(i + 1, lost, names):
			names[_toks[i - 1].text] = true
			out.append(i)
	return out


# Whether the value that begins at `i` has no type for something in it that has none. What a call or an index is given, a list's
# elements and an `if`'s condition say nothing of the type, and an `as` and a text's `%` say all of it
func _loses(i: int, lost: Dictionary, names: Dictionary, in_bracket := false) -> bool:
	var from := i
	var loses := false
	while i < _toks.size() and not _is_op(i, _CLOSE + [",", ";", ":"]) and not (i > from and _begins.has(i) and not in_bracket):
		var t: Dictionary = _toks[i]
		if t.k == "kw" and t.text in ["as", "func"]:
			return false
		if t.k == "kw" and t.text == "if":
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
