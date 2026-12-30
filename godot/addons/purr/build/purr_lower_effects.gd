## ...and nothing in a line is lost either (PurrLowerCtx.LOST). A line can be written and a call inside it dropped: its text
## was made, and what was made of it left it out. So each call that does something is held to account by itself. Its Purr
## carries a mark, which every line of the function is searched for and rid of: a call whose mark came out in none is lost,
## at its own line and column, unless it is known to do nothing (acts).
## (GDScript's other changes, an assignment and an await, are statements, which PurrLowerCtx._end_stmt sees to.)
@tool
class_name PurrLowerEffects
extends RefCounted

# A mark is a call's place in the script between these two characters, which no text has: Unicode has none there
const OPEN := "\uFDD0"
const CLOSE := "\uFDD1"

# Godot's own methods that only look something up or work it out, by how their names begin, and by name. Any other may
# do something
const LOOKS_UP := ["get_", "is_", "has_", "find", "to_", "intersect_", "distance_", "angle", "direction_", "project_", "unproject_", "from_", "looking_at", "rotated", "limit_"]
const ASKS := ["get", "has", "size", "length", "length_squared", "count", "keys", "values", "duplicate", "slice", "new", "create", "create_timer", "instantiate",
	"back", "front", "max", "min", "map", "filter", "any", "all", "reduce", "hash", "normalized", "dot", "cross", "abs", "floor", "ceil", "round", "sign",
	"lerp", "slerp", "clamp", "snapped", "move_toward", "bounce", "slide", "reflect", "orthogonal", "inverse", "xform", "contains", "begins_with", "ends_with",
	"split", "join", "substr", "left", "right", "strip_edges", "replace", "format", "pad_zeros", "pad_decimals", "rfind", "bsearch", "cast_motion", "collide_shape",
	"rest_info", "load", "aspect", "test_move", "translated", "translated_local", "scaled", "scaled_local", "affine_inverse", "orthonormalized", "conjugated"]
# A node's own that does something, called with no name before it
const NODES := ["CharacterBody3D", "RigidBody3D", "AnimatableBody3D", "VehicleBody3D", "Area3D", "CharacterBody2D", "RigidBody2D", "AnimatableBody2D", "Area2D"]
const SAYS := ["assert", "push_error", "push_warning", "printerr"]

static var _of_nodes := {}   # a function's name: whether a node of Godot's has it

var on := false    # a function's body is being written
var wrote := 0     # lines that the calls inside the one being lowered needed ahead of theirs
var _tried := {}   # the place of each call an expression was made of
var _came := {}    # ...of each that is in a line, or that a reason was given for


static func place_of(e: Dictionary) -> String:
	return "%d_%d" % [e.get("line", 0), e.get("col", 0)]


## What the call `e` is in Purr, `r`, with its mark in it where it does something. One with no place for a mark came where it
## wrote lines of its own
func marked(ctx: PurrLowerCtx, e: Dictionary, r: Array, own_lines: bool) -> Array:
	if not on:
		return r
	var place := place_of(e)
	if not acts(ctx.lower, e):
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


## The calls in `stmts` that do something and came to nothing
func lost(lower: PurrLower, stmts: Array) -> Array:
	return _calls(stmts, func(e: Dictionary) -> bool: return not _came.has(place_of(e)) and acts(lower, e))


## Whether a call anywhere in `node` may do something
static func act_in(lower: PurrLower, node) -> bool:
	return not PurrLowerEffects.new()._calls(node, func(e: Dictionary) -> bool: return acts(lower, e)).is_empty()


## Whether a call may do something, so that it isn't the same whether it's made or not
static func acts(lower: PurrLower, e: Dictionary) -> bool:
	var c: Dictionary = e.callee
	var fn: String = c.id if c.k == "name" else (c.name if c.k == "attr" else "")
	if fn == "super" or lower.has_function(fn):
		return true
	if c.k == "name" and not _of_nodes.has(fn):
		_of_nodes[fn] = NODES.any(func(of: String) -> bool: return ClassDB.class_has_method(of, fn))
	if c.k == "name" and not _of_nodes[fn]:
		return fn in SAYS or PurrLowerCtx.PRINTS.has(fn)   # another is GDScript's own function, or makes a value of a type
	return not fn in ASKS and not LOOKS_UP.any(func(start: String) -> bool: return fn.begins_with(start))


# The calls in `node` that are `wanted`. A function written in it is the match's where some call in it was lowered, or a
# list's method takes it
func _calls(node, wanted: Callable, had := []) -> Array:
	if node is Array:
		for part in node:
			_calls(part, wanted, had)
	elif node is Dictionary:
		var k: String = node.get("k", "")
		if k == "lambda" and not _calls([node.get("body"), node.get("value")], func(e: Dictionary) -> bool: return _tried.has(place_of(e))).size():
			return had
		if k == "call" and wanted.call(node):
			had.append(node)
		for key in node:
			if node[key] is Array or node[key] is Dictionary:
				_calls(node[key], wanted, had)
	return had
