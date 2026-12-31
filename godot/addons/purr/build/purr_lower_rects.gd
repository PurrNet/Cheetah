## GDScript's Rect2, Rect2i and AABB in the match: structs of packages/godot (rects.purr) with their methods beside them.
## PurrLowerCtx asks for a member, a call or a value made by its name.
@tool
class_name PurrLowerRects
extends RefCounted

const TYPES := {"Rect2": "Vector2", "Rect2i": "Vector2i", "AABB": "Vector3"}   # and what each is made of
const _MADE := {"Rect2": "Godot.RectOf", "Rect2i": "Godot.RectIntOf", "AABB": "Godot.BoxOf"}

# What a method takes (the type of each value, `=` before one that may be left out), its type and the Purr: {s} the
# rectangle, {0} on its values. `T`: the rectangle's own type, `V`: its corner's, `n`: what that is made of
const _BOTH := {
	"abs": [[], "T", "Godot.Upright({s})"], "encloses": [["T"], "bool", "Godot.Encloses({s}, {0})"],
	"expand": [["V"], "T", "Godot.Expand({s}, {0})"], "get_center": [[], "V", "Godot.Center({s})"],
	"grow": [["n"], "T", "Godot.Grow({s}, {0})"], "has_point": [["V"], "bool", "Godot.HasPoint({s}, {0})"],
	"intersection": [["T"], "T", "Godot.Intersection({s}, {0})"], "merge": [["T"], "T", "Godot.Merge({s}, {0})"],
	"intersects": [["T"], "bool", "Godot.Intersects({s}, {0})"]}
const _FLAT := {
	"get_area": [[], "n", "Godot.RectArea({s})"], "has_area": [[], "bool", "Godot.HasArea({s})"],
	"grow_individual": [["n", "n", "n", "n"], "T", "Godot.GrowEach({s}, {0}, {1}, {2}, {3})"],
	"grow_side": [["int", "n"], "T", "Godot.GrowSide({s}, {0}, {1})"]}
const _NEAR := {"is_equal_approx": [["T"], "bool", "Godot.IsEqualApprox({s}, {0})"]}
const _OPEN := {"intersects": [["T", "=bool"], "bool", "Godot.Intersects({s}, {0})", "Godot.Intersects({s}, {0}, {1})"]}
const _SOLID := {
	"get_volume": [[], "float", "Godot.Volume({s})"], "has_volume": [[], "bool", "Godot.HasVolume({s})"],
	"has_surface": [[], "bool", "Godot.HasSurface({s})"], "get_endpoint": [["int"], "V", "Godot.Endpoint({s}, {0})"],
	"get_support": [["V"], "V", "Godot.Support({s}, {0})"],
	"get_longest_axis": [[], "V", "Godot.AxisOf(Godot.LongestAxis({s}))"], "get_longest_axis_index": [[], "int", "Godot.LongestAxis({s})"],
	"get_longest_axis_size": [[], "float", "Godot.LongestSize({s})"],
	"get_shortest_axis": [[], "V", "Godot.AxisOf(Godot.ShortestAxis({s}))"], "get_shortest_axis_index": [[], "int", "Godot.ShortestAxis({s})"],
	"get_shortest_axis_size": [[], "float", "Godot.ShortestSize({s})"]}


static func _method(type: String, name: String) -> Array:
	match type:
		"Rect2": return _OPEN.get(name, _NEAR.get(name, _FLAT.get(name, _BOTH.get(name, []))))
		"Rect2i": return _FLAT.get(name, _BOTH.get(name, []))
	return _SOLID.get(name, _NEAR.get(name, _BOTH.get(name, [])))


static func _typed(word: String, type: String) -> String:
	match word.trim_prefix("="):
		"T": return type
		"V": return TYPES[type]
		"n": return "int" if type == "Rect2i" else "float"
	return word.trim_prefix("=")


# A value of the type wanted, a whole number where a float goes being one, as Godot takes it
static func _as(given: Array, want: String) -> String:
	if given[1] == want or (given[1] == "int" and want == "float"):
		return given[0]
	if given[1] == "Vector2i" and want == "Vector2" or given[1] == "Vector3i" and want == "Vector3":
		return "%s(%s)" % ["float2" if want == "Vector2" else "float3", given[0]]
	if given[1] == "Rect2i" and want == "Rect2":
		return "Godot.RectOf(%s)" % given[0]
	return ""


## `Rect2(position, size)` and its kin: [Purr, type], ["", ""] where it's no way to make one, which is said
static func made(ctx: PurrLowerCtx, e: Dictionary, type: String, args: Array) -> Array:
	for a in args:
		if a[0] == "":
			return ["", ""]
	if args.is_empty():
		return ["Godot.%s { }" % type, type]
	var corner: String = TYPES[type]
	var number := "int" if type == "Rect2i" else "float"
	var ways := [[corner, corner]]
	if type != "AABB":
		ways.append([number, number, number, number])
	if args.size() == 1 and (args[0][1] == type or type != "AABB" and args[0][1] in ["Rect2", "Rect2i"]):
		return ["%s(%s)" % [_MADE[type], args[0][0]], type]
	for way in ways:
		if way.size() != args.size():
			continue
		var texts := PackedStringArray()
		for i in args.size():
			texts.append(_as(args[i], way[i]))
		if not texts.has(""):   # A struct written out, which a field's first value and a constant can be
			var of := texts
			if way.size() == 4:
				var vector := "int2" if type == "Rect2i" else "float2"
				of = ["%s(%s, %s)" % [vector, texts[0], texts[1]], "%s(%s, %s)" % [vector, texts[2], texts[3]]]
			return ["Godot.%s { position = %s, size = %s }" % [type, of[0], of[1]], type]
	ctx.err(e, "PGD0022", "Make %s `%s` of its corner and its size: `%s`." % ["an" if type == "AABB" else "a", type,
		"AABB(Vector3(0, 0, 0), Vector3(1, 2, 1))" if type == "AABB" else "%s(%s(0, 0), %s(4, 2))` or `%s(0, 0, 4, 2)" % [type, corner, corner, type]])
	return ["", ""]


## Where one is in an array, or a packed array in an array of those, -1 for nowhere. Purr's own search takes neither
static func found(ctx: PurrLowerCtx, list: String, type: String, what: String) -> String:
	return "%s(%s, %s, 0)" % [PurrLowerLists._need(ctx, "FindFrom", ctx.lower.purr_of_ctx(type)), list, what]


## What `.position`, `.size` or `.end` of one is, [] for no member of it
static func member(o: Array, name: String) -> Array:
	match name:
		"position", "size":
			return ["%s.%s" % [o[0], name], TYPES[o[1]]]
		"end":
			return ["Godot.End(%s)" % o[0], TYPES[o[1]]]
	return []


## A method called on one: [Purr, type], ["", ""] where it isn't the match's, which is said
static func called(ctx: PurrLowerCtx, e: Dictionary, o: Array, name: String, args: Array) -> Array:
	var type: String = o[1]
	var m := _method(type, name)
	if m.is_empty():
		var fix := "Ask `box.has_point(point)` of points along the way, or cast a ray (`intersect_ray`)." if name in ["intersects_ray", "intersects_segment", "intersects_plane"] \
			else "Work it out from its `position` and `size`."
		ctx.err(e, "PGD0022", "`%s.%s` isn't in simulated code. %s" % [type, name, fix])
		return ["", ""]
	var takes: Array = m[0]
	var least := takes.filter(func(t: String) -> bool: return not t.begins_with("=")).size()
	if args.size() < least or args.size() > takes.size():
		return ctx._bad_arity(e, "%s.%s" % [type, name], least)
	var given := {"s": o[0]}
	for i in args.size():
		if args[i][0] == "":
			return ["", ""]
		var want := _typed(takes[i], type)
		var text := _as(args[i], want)
		if text == "":
			ctx.err(e.args[i], "PGD0022", "`%s.%s` takes %s `%s` here. This is %s %s." % [type, name, "an" if want in ["int", "AABB"] else "a", want, "an" if args[i][1] in ["int", "AABB"] else "a", args[i][1]])
			return ["", ""]
		given[str(i)] = text
	return [m[3 if args.size() > least else 2].format(given), _typed(m[1], type)]


## `area.end = corner`: its size, from where it is. False for any other statement
static func assign(ctx: PurrLowerCtx, s: Dictionary, pad: String, out: Array) -> bool:
	var axis := ""
	var end: Dictionary = s.target
	if end.k == "attr" and end.name in ["x", "y", "z"] and end.obj.k == "attr" and end.obj.name == "end":
		axis = "." + end.name
		end = end.obj
	if end.k != "attr" or end.name != "end":
		return false
	var quiet := ctx.lower.errors.size()
	var of := ctx.expr(end.obj)
	ctx.lower.errors.resize(quiet)
	if not TYPES.has(of[1]):
		return false
	var o := ctx.expr(ctx._settled_place(end.obj), true)
	var v := ctx.expr(s.value)
	if o[0] == "" or v[0] == "":
		return true
	var value: String = v[0]
	if s.op != "=":
		value = "%s.position%s + %s.size%s %s (%s)" % [o[0], axis, o[0], axis, s.op.trim_suffix("="), value]
	out.append({"text": "%s%s.size%s = %s - %s.position%s;" % [pad, o[0], axis, value if s.op in ["=", "+=", "-="] else "(%s)" % value, o[0], axis], "line": s.line})
	return true


## One as Purr reads it, for a value a scene holds
static func literal(v: Variant) -> String:
	match typeof(v):
		TYPE_RECT2: return "Godot.Rect2 { position = %s, size = %s }" % [PurrLower._float2(v.position), PurrLower._float2(v.size)]
		TYPE_RECT2I: return "Godot.Rect2i { position = %s, size = %s }" % [PurrLower._value(v.position), PurrLower._value(v.size)]
		TYPE_AABB: return "Godot.AABB { position = %s, size = %s }" % [PurrLower._float3(v.position), PurrLower._float3(v.size)]
	return ""
