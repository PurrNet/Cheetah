## ...and nothing in a line is lost either (PurrLowerCtx.LOST). A line can be written and a call inside it dropped: its text
## was made, and what was made of it left it out. So each call that does something is held to account by itself. Its Purr
## carries a mark, which every line of the function is searched for and rid of: a call whose mark came out in none is lost,
## at its own line and column, unless it is known to do nothing (acts).
## (GDScript's other changes, an assignment and an await, are statements, which PurrLowerCtx._end_stmt sees to.)
@tool
class_name PurrLowerEffects
extends RefCounted

# A mark is a call's place in the script between these two: control characters, which Purr's text can't hold and the lowering
# refuses in the game's (PGD0029), so no text is taken for one
const OPEN := "\u0002"
const CLOSE := "\u0003"

var on := false    # a function's body is being written
var wrote := 0     # lines that the calls inside the one being lowered needed ahead of theirs
var _tried := {}   # the place of each call an expression was made of
var _came := {}    # ...of each that is in a line, or that a reason was given for
var _does := {}    # ...and whether each does something, as what it's asked of is known while its line is lowered


static func place_of(e: Dictionary) -> String:
	return "%d_%d" % [e.get("line", 0), e.get("col", 0)]


## What the call `e` is in Purr, `r`, with its mark in it where it does something. One with no place for a mark came where it
## wrote lines of its own
func marked(ctx: PurrLowerCtx, e: Dictionary, r: Array, own_lines: bool) -> Array:
	if not on:
		return r
	var place := place_of(e)
	_does[place] = acts(ctx, e)
	if not _does[place]:
		_tried[place] = true
		return r
	var stated: bool = r[0] != "" and r[0] == "(%s)" % ctx._at_call
	var text: String = ctx._at_call if stated else r[0]
	var at := text.rfind(")")
	if at < 0:   # (one that is its whole statement comes with it: came_with)
		if own_lines:
			_came[place] = true
		return r
	_tried[place] = true
	text = text.insert(at, OPEN + place + CLOSE)
	if stated:
		ctx._at_call = text
		text = "(%s)" % text
	return [text, r[1]]


## `text` without the marks in it, which came out
func out(text: String) -> String:
	if not text.contains(OPEN):
		return text
	var parts := text.split(OPEN)
	for i in range(1, parts.size()):
		var end := parts[i].find(CLOSE)
		_came[parts[i].left(end)] = true
		parts[i] = parts[i].substr(end + 1)
	return "".join(parts)


## `text` without the marks in it, for what is said of it
static func plain(text: String) -> String:
	return PurrLowerEffects.new().out(text)


## The call that the statement `s` is, or keeps the value of: what the statement wrote is that one's, where no expression was
## made of it. `why`: it gave no line, for a reason
func came_with(s: Dictionary, why := false) -> void:
	var e = s.get("value") if s.k in ["var", "assign", "return"] else s.get("e")
	while e is Dictionary and e.k in ["paren", "await"]:
		e = e.e
	if e is Dictionary and e.k == "call" and (why or not _tried.has(place_of(e))):
		_came[place_of(e)] = true


## All in `node`, which is lost whole or never run: nothing more is said of it
func let_be(node) -> void:
	for e in _calls(node, func(_e: Dictionary) -> bool: return true):
		_came[place_of(e)] = true


## What each call in the statement `s` that no expression was made of is, while its locals are known
func settle(ctx: PurrLowerCtx, s: Dictionary) -> void:
	for e: Dictionary in _calls(s, func(e: Dictionary) -> bool: return not _does.has(place_of(e)) and not _came.has(place_of(e))):
		_does[place_of(e)] = acts(ctx, e)


## The calls in `stmts` that do something and came to nothing
func lost(stmts: Array) -> Array:
	return _calls(stmts, func(e: Dictionary) -> bool: return not _came.has(place_of(e)) and _does.get(place_of(e), true))


## Whether a call anywhere in `node` may do something
func act_in(ctx: PurrLowerCtx, node) -> bool:
	return not _calls(node, func(e: Dictionary) -> bool: return acts(ctx, e)).is_empty()


## Whether a call may do something, so that it isn't the same whether it's made or not: any but those of the one list
func acts(ctx: PurrLowerCtx, e: Dictionary) -> bool:
	var place := place_of(e)
	return _does[place] if _does.has(place) else not PurrLowerHarmless.has(ctx, e)


## The first call in `stmts`, which are lowered, that does something to more than what the function made (`whose`): {} for none.
## What a function of the game's does is that one's to say, but for a view call, which shows something. A line in the log
## (`print`, `assert`) changes nothing of the match
func first_act(ctx: PurrLowerCtx, stmts: Array, whose: PurrLowerWhose) -> Dictionary:
	var found := _calls(stmts, func(e: Dictionary) -> bool: return _does.get(place_of(e), false) and _reaches(ctx, e, whose))
	found.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line or a.line == b.line and a.col < b.col)
	return {} if found.is_empty() else found[0]


func _reaches(ctx: PurrLowerCtx, e: Dictionary, whose: PurrLowerWhose) -> bool:
	var c: Dictionary = e.callee
	var name := PurrLowerWhose.name_of(e)
	if name == "super":
		return false
	if ctx.lower.has_function(name):
		return (ctx.lower._classes.values() + ctx.lower._systems.values()).any(func(of: Dictionary) -> bool: return of.view_calls.has(name))
	if c.k != "attr":
		return not (PurrLowerCtx.PRINTS.has(name) or name == "assert")
	var base := PurrLower._place_base(c.obj)
	if base.k == "name" and ctx.locals.has(base.id):
		return ctx.locals[base.id].begins_with("Signal:") or whose.of(c.obj) & PurrLowerWhose.ITSELF != 0
	if base.k == "call" and (PurrLowerWhose.name_of(base) in PurrLowerWhose.NEW_LISTS or ctx.lower.has_function(PurrLowerWhose.name_of(base))):
		return whose.of(c.obj) & PurrLowerWhose.ITSELF != 0
	return not base.k in ["array", "dictionary", "str"]


# The calls in `node` that are `wanted`, those of the functions written in it too: a list's method runs them there
static func _calls(node, wanted: Callable, had := []) -> Array:
	if node is Array:
		for part in node:
			if part is Dictionary or part is Array:
				_calls(part, wanted, had)
	elif node is Dictionary:
		if node.get("k", "") == "call" and wanted.call(node):
			had.append(node)
		for part in node.values():
			if part is Array or part is Dictionary:
				_calls(part, wanted, had)
	return had
