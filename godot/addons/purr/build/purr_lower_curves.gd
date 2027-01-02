## What a PurrAnimator's animations set of the match beside bones, as the match plays it, in both of Godot's languages: a
## shape's `disabled`, position and size, an area's `monitoring`, and the numbers, bools, enums, vectors and colours of a
## simulated script. As the build reads a scene it finds what each such track sets (`found`), gives the animator's clips their
## keys of it (`bake`), and the entity an Animator.SetByClips (`component`). One system puts it there, after the animator's step
## and before the physics (`text`). What it comes to is packages/animator/curves.purr's, as Godot's AnimationTree has it:
## - A Deterministic tree puts back what nothing that plays sets: to RESET's value, or to 0 without one. Any other leaves it.
## - Two animations blend evenly, a whole number is rounded, and a bool is on from half.
## - A Discrete track is as the others, unless the tree's Callback Mode Discrete says it sets its keys alone.
@tool
class_name PurrLowerCurves
extends RefCounted

const AXES := {TYPE_VECTOR2: "xy", TYPE_VECTOR2I: "xy", TYPE_VECTOR3: "xyz", TYPE_VECTOR3I: "xyz", TYPE_VECTOR4: "xyzw", TYPE_VECTOR4I: "xyzw", TYPE_COLOR: "rgba"}
const SCALARS := [TYPE_BOOL, TYPE_INT, TYPE_FLOAT]
const TRACKS := [Animation.TYPE_VALUE, Animation.TYPE_BEZIER, Animation.TYPE_POSITION_3D]
const CLOSE := 0.000001
const SAMPLES := 60.0   # a second, of what isn't a straight line between its keys

## The lines that put each thing the animations set: {them: their number} (SetByClip's cases)
var things := {}
var monitors := false   # Whether an area's Monitoring is one of them
var unset := []         # the puts of fields the match turned out not to have


# ---------------------------------------------------------------------------
# Reading a scene

## How the match plays the tracks at `path` of a PurrAnimator's animations, which set `property` ("shape:size") of the node
## `at`: one for each number of it, [] where it doesn't. `by` is the path of the PurrAnimator's node, `tree` its AnimationTree,
## and `fields` the names of the node's fields that the match has:
## {by, curve (its name), path, part (its place in the track's value, -1 for a number's own), mixes, rest (where nothing sets it),
## kind, to (its axis, "" for none), field, hit (what a hitbox is on for)}
static func found(by: String, tree: AnimationTree, player: AnimationPlayer, path: NodePath, at: Node, property: String, fields: Array) -> Array:
	var tracks := _tracks(player, path)
	if tracks.is_empty():
		return []
	var first: Array = tracks[0]
	var target := _target(at, property, fields, _key(first[0], first[1], 0))
	if target.is_empty():
		return []
	var rest: Variant = _first_value(player, path, first)
	var axes: String = AXES.get(typeof(rest), "")
	if (axes == "" and not typeof(rest) in SCALARS) or axes.length() != (0 if target.axes.size() == 1 else target.axes.size()):
		return []
	var mixes := "Evenly"
	if tree.callback_mode_discrete != AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS and tracks.all(func(its: Array) -> bool: return _discrete(its[0], its[1])):
		mixes = "Keys"   # Each sets its keys alone, as it comes to them
	elif _turns(first[0], first[1]):
		mixes = "Angle"
	else:
		mixes = {TYPE_BOOL: "Half", TYPE_INT: "Whole", TYPE_VECTOR2I: "Whole", TYPE_VECTOR3I: "Whole", TYPE_VECTOR4I: "Whole"}.get(typeof(rest), "Evenly")
	var out := []
	for i: int in target.axes.size():
		var part: int = -1 if axes == "" else i
		out.append({"by": by, "curve": str(path) + ("" if part < 0 else "." + axes[i]), "path": path, "part": part, "mixes": mixes, "rest": _number(rest, part),
			"kind": target.kind, "to": target.axes[i], "field": target.get("field", ""), "hit": target.get("hit", "")})
	return out


# What a property is in the match: {kind, axes ([""] for a number), field (a script's), hit}. `like`: a key of its track
static func _target(at: Node, property: String, fields: Array, like: Variant) -> Dictionary:
	var names := property.split(":")
	var axes := func(type: int, from: int) -> Array:
		var all := Array(AXES.get(type, "").split("", false))
		if names.size() == from:
			return all if not all.is_empty() else [""]
		return [names[from]] if names.size() == from + 1 and names[from] in all else []
	var out := {}
	if names[0] in fields:
		var type := typeof(at.get(names[0]))
		if type == TYPE_NIL:   # (a C# class's own, which it has none of while it doesn't run: what the track sets, until _typed_puts)
			type = typeof(like) if names.size() == 1 else TYPE_COLOR if names[1] in ["r", "g", "b", "a"] else TYPE_VECTOR4
		if type in SCALARS or AXES.has(type):
			out = {"kind": "field", "field": names[0], "axes": axes.call(type, 1)}
	elif at is CollisionShape3D or at is CollisionShape2D or at is CollisionPolygon2D:
		var flat := at is Node2D
		if property == "disabled":
			return {"kind": "disabled", "axes": [""], "hit": "off"}
		if names[0] == "position":
			out = {"kind": "position", "axes": axes.call(TYPE_VECTOR2 if flat else TYPE_VECTOR3, 1)}
		elif names[0] == "shape" and names.size() > 1 and PurrLowerShape.SIZES.has(names[1]) and at.get("shape") != null \
				and PurrLowerShape.SHAPES.get(at.get("shape").get_class(), 0) in PurrLowerShape.SIZES[names[1]][0] and (flat or not names[1] in ["a", "b"]):
			out = {"kind": names[1], "axes": axes.call(TYPE_FLOAT if names[1] in ["radius", "height"] else TYPE_VECTOR2 if flat else TYPE_VECTOR3, 2)}
	elif property == "monitoring" and (at is Area3D or at is Area2D):
		return {"kind": "monitoring", "axes": [""], "hit": "on"}
	return out if not out.is_empty() and not out.axes.is_empty() else {}


## Whether a put moves or resizes a shape, which the match then needs to know the size of
static func sizes(put: Dictionary) -> bool:
	return not put.kind in ["disabled", "monitoring", "field"]


# The tracks at a path, as an AnimationTree has them: [[an animation, its track], ...] in the order of the player's animations
static func _tracks(player: AnimationPlayer, path: NodePath) -> Array:
	var out := []
	for called in player.get_animation_list():
		out.append_array(_tracks_of(player.get_animation(called), path))
	return out


static func _tracks_of(anim: Animation, path: NodePath) -> Array:
	return range(anim.get_track_count()).filter(func(t: int) -> bool:
		return anim.track_get_path(t) == path and anim.track_is_enabled(t) and anim.track_get_type(t) in TRACKS and anim.track_get_key_count(t) > 0) \
		.map(func(t: int) -> Array: return [anim, t])


# What a track's value is where nothing that plays sets it, in a Deterministic tree: RESET's, or else nothing at all of its kind
static func _first_value(player: AnimationPlayer, path: NodePath, first: Array) -> Variant:
	var reset := _resets(player, path, first[0].track_get_type(first[1]))
	if reset >= 0:
		return _key(player.get_animation("RESET"), reset, 0)
	var like: Variant = _key(first[0], first[1], 0)
	return type_convert(0, typeof(like)) if typeof(like) in SCALARS else Color(0, 0, 0, 0) if like is Color else like * 0 if AXES.has(typeof(like)) else null


# RESET's track at a path, -1 where it has none
static func _resets(player: AnimationPlayer, path: NodePath, type: int) -> int:
	var reset := player.get_animation("RESET") if player.has_animation("RESET") else null
	var t := reset.find_track(path, type) if reset != null else -1
	return t if t >= 0 and reset.track_is_enabled(t) and reset.track_get_key_count(t) > 0 else -1


static func _key(anim: Animation, t: int, k: int) -> Variant:
	return anim.bezier_track_get_key_value(t, k) if anim.track_get_type(t) == Animation.TYPE_BEZIER else anim.track_get_key_value(t, k)


static func _number(value: Variant, part: int) -> float:
	return float(value) if part < 0 else float(value[part])


static func _discrete(anim: Animation, t: int) -> bool:
	return anim.track_get_type(t) == Animation.TYPE_VALUE and anim.value_track_get_update_mode(t) == Animation.UPDATE_DISCRETE


static func _turns(anim: Animation, t: int) -> bool:
	return anim.track_get_interpolation_type(t) in [Animation.INTERPOLATION_LINEAR_ANGLE, Animation.INTERPOLATION_CUBIC_ANGLE]


## What the animations set of a scene's `nodes`, as described: [what has it (a node's description or a shape's), a put], ...
static func of(nodes: Array) -> Array:
	var out := []
	for n: Dictionary in nodes:
		for holder: Dictionary in [n] + n.get("body", {}).get("shapes", []) + n.get("body", {}).get("shapes_off", []):
			for put: Dictionary in holder.get("puts", []):
				out.append([holder, put])
	return out


## Gives the animator `d` (PurrBuildAnimator.describe), the one of the node at `path`, what its clips set of the scene's `nodes`,
## and says to each put its place there, `index`, or that no clip sets it, `idle`, and an animation that plays where neither
## it nor RESET does, `without`. What's to be said of it in a match of so many `ticks` a second: [[the animation, the warning], ...]
static func bake(d: Dictionary, path: String, nodes: Array, ticks := 60) -> Array:
	var said := []
	if d.get("controller", {}).is_empty():
		return said
	var puts := {}   # a curve's name: those that take it
	for its: Array in of(nodes):
		if its[1].by == path:
			puts.get_or_add(its[1].curve, []).append(its[1])
	var curves := []
	for called: String in puts:
		var put: Dictionary = puts[called][0]
		var any := false
		var without := ""
		var kind := Animation.TYPE_VALUE
		for i: int in d.clips.size():
			var anim := PurrBuildAnimator._lookup_animation(d.player, d.plays[i].animation)
			var tracks := _tracks_of(anim, put.path)
			if tracks.is_empty() and without == "":
				without = d.plays[i].animation
			for its: Array in tracks:
				kind = anim.track_get_type(its[1])
				var keys := _keys(anim, its[1], d.plays[i].pieces, d.clips[i].loop, put.part, put.mixes == "Keys")
				any = true
				d.clips[i].get_or_add("curves", []).append({"name": called, "keys": keys})
				if put.hit != "":
					var on := _shortest_on(keys, d.clips[i].length, d.clips[i].loop, put.hit == "on") / maxf(absf(d.speed), 0.001)
					var tick := 1.0 / ticks
					if on > 0 and on < tick - 0.0001:
						said.append([anim, "%s has %s on for %s s, less than a tick (%s s), so it can hit nothing. Make it longer, or raise the tick rate." % [
							d.plays[i].animation, str(put.path.get_concatenated_names()), String.num(on, 3), String.num(tick, 3)]])
				break
		if any or d.tree.deterministic:   # (which sets all that any of its player's animations does)
			curves.append({"name": called, "mixes": put.mixes})
		for one: Dictionary in puts[called]:
			if any or d.tree.deterministic:
				one["index"] = curves.size() - 1
				if d.tree.deterministic and without != "" and _resets(d.player, put.path, kind) < 0:
					one["without"] = without
			else:
				one["idle"] = true
	if curves.is_empty():
		return said
	d.controller.merge({"curves": curves, "curveSets": []})   # (by whose name the packages have what plays them)
	if d.tree.deterministic:
		d.controller["deterministic"] = true
	return said


# The keys of a part of a track's value, over a clip that plays its animation in `pieces`: [[when, the number, whether it's that until
# the next one], ...]. `alone`: its own keys and no more
static func _keys(anim: Animation, t: int, pieces: Array, loops: bool, part: int, alone: bool) -> Array:
	var type := anim.track_get_type(t)
	if alone:
		var met := []
		for k in anim.track_get_key_count(t):
			met.append_array(PurrBuildAnimator._met(pieces, anim.track_get_key_time(t, k), loops).map(func(at: float) -> Array: return [_reached(at), _number(_key(anim, t, k), part), true]))
		met.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
		return met
	var discrete := _discrete(anim, t)
	var value := func(time: float) -> Variant:
		var piece := PurrBuildAnimator._piece_at(pieces, time)
		var at := PurrBuildAnimator._time_in(piece, time)
		return anim.bezier_track_interpolate(t, at) if type == Animation.TYPE_BEZIER else anim.position_track_interpolate(t, at) if type == Animation.TYPE_POSITION_3D \
			else anim.value_track_interpolate(t, at, discrete and piece[3] < piece[2])
	var at_once: Variant = value.call(0.0)
	var number := func(time: float) -> float: return _number(value.call(time), part)
	var met := [0.0]   # where it may change its way
	for piece: Array in pieces:
		met.append(float(piece[1]))
	for k in anim.track_get_key_count(t):
		met.append_array(PurrBuildAnimator._met(pieces, anim.track_get_key_time(t, k), loops))
	met.sort()
	var cuts := [0.0]
	for at: float in met:
		if at - cuts[-1] >= CLOSE * 2:
			cuts.append(at)
	var steps := discrete or anim.track_get_interpolation_type(t) == Animation.INTERPOLATION_NEAREST
	var whole := typeof(at_once) in [TYPE_BOOL, TYPE_INT, TYPE_VECTOR2I, TYPE_VECTOR3I, TYPE_VECTOR4I]
	var straight := type != Animation.TYPE_BEZIER and anim.track_get_interpolation_type(t) in [Animation.INTERPOLATION_LINEAR, Animation.INTERPOLATION_LINEAR_ANGLE] \
		and range(anim.track_get_key_count(t)).all(func(k: int) -> bool: return anim.track_get_key_transition(t, k) == 1.0)
	var out := []
	for i in cuts.size() - 1:
		var from: float = cuts[i]
		var to: float = cuts[i + 1]
		if steps:
			_hold(out, _reached(from), number.call((from + to) * 0.5))
			continue
		var among := 1 if straight and not whole else maxi(ceili((to - from) * SAMPLES), 1)
		var near := minf(0.00001, (to - from) * 0.1)
		if whole:
			var was: float = number.call(from + near)
			_hold(out, from, was)
			var then := from + near
			for k in among:
				var at := lerpf(from + near, to - near, (k + 1.0) / among)
				var now: float = number.call(at)
				_change(out, number, then, was, at, now)
				then = at
				was = now
			continue
		for k in among:
			var at := lerpf(from, to, float(k) / among)
			out.append([at, number.call(at + near if k == 0 and _jumps(number, at, near) else at), false])
		if _jumps(number, to, near) or i == cuts.size() - 2:
			out.append([to - near, number.call(to - near), false])
	if steps or whole:
		if not loops:   # (what it stays at, which played backward may be a key it only comes to there)
			_hold(out, _reached(cuts[-1]), number.call(cuts[-1]))
		return out
	if _turns(anim, t):   # (the short way around, so no further on than half a turn)
		for i in range(1, out.size()):
			out[i][1] = out[i - 1][1] + angle_difference(out[i - 1][1], out[i][1])
	return _straightened(out)


# Whether a number is another just before a time than at it
static func _jumps(number: Callable, time: float, near: float) -> bool:
	return time > near and absf(number.call(time - near) - number.call(time)) > 0.001


# When Godot has come to a key: it takes one that's as good as there
static func _reached(time: float) -> float:
	return maxf(time - 0.00001, 0.0)


static func _hold(out: Array, time: float, value: float) -> void:
	if out.is_empty() or out[-1][1] != value:
		out.append([time, value, true])


# Where a whole number that goes evenly from one to another comes to each between them
static func _change(out: Array, number: Callable, from: float, was: float, to: float, now: float) -> void:
	if was == now:
		return
	if to - from < 0.00002:
		_hold(out, to, now)
		return
	var middle := (from + to) * 0.5
	var between: float = number.call(middle)
	_change(out, number, from, was, middle, between)
	_change(out, number, middle, between, to, now)


# The keys without those that lie on a line between the ones left
static func _straightened(keys: Array) -> Array:
	var out := [keys[0]]
	var low := -INF
	var high := INF
	for i in range(1, keys.size()):
		var from: Array = out[-1]
		var far: float = keys[i][0] - from[0]
		var gone: float = keys[i][1] - from[1]
		var slack := CLOSE * (1.0 + absf(keys[i][1]))
		if far <= 0 or gone / far < low or gone / far > high:
			out.append(keys[i - 1])
			from = keys[i - 1]
			far = keys[i][0] - from[0]
			gone = keys[i][1] - from[1]
			low = -INF
			high = INF
		if far > 0:
			low = maxf(low, (gone - slack) / far)
			high = minf(high, (gone + slack) / far)
	if out[-1] != keys[-1] and keys[-1][1] != out[-1][1]:
		out.append(keys[-1])
	return out


# The shortest that a hitbox is on for at once, by its keys: 0 for one that never goes on, or is all the way
static func _shortest_on(keys: Array, length: float, loops: bool, when: bool) -> float:
	var shortest := 0.0
	var since := -1.0
	var around := -1.0   # how long a loop begins with it on
	for key: Array in keys:
		var on: bool = (key[1] >= 0.5) == when
		if on and since < 0:
			since = key[0]
		if on or since < 0:
			continue
		if loops and since == 0:
			around = key[0]
		elif shortest == 0 or key[0] - since < shortest:
			shortest = key[0] - since
		since = -1.0
	if loops and (since >= 0 or around >= 0) and not (since == 0 and around < 0):
		var its := (length - since if since >= 0 else 0.0) + maxf(around, 0.0)
		if shortest == 0 or its < shortest:
			shortest = its
	return shortest


# ---------------------------------------------------------------------------
# Writing it

## The Animator.SetByClips of an entity: of what `holder` has, a node's description or a shape's, by the animators in `names`. ""
## where nothing of it is set. `own`: the path of the node whose entity it is, "" for a shape's
func component(lower: RefCounted, holder: Dictionary, names: Dictionary, own := "") -> String:
	var puts: Array = holder.get("puts", []).filter(func(put: Dictionary) -> bool: return put.has("index"))
	var sets := PackedStringArray()
	for put: Dictionary in puts:
		var does := _put(lower, put)
		if does == "":
			unset.append(put)
			continue
		if not things.has(does):
			things[does] = things.size()
		monitors = monitors or put.kind == "monitoring"
		sets.append("Animator.SetByClip { curve = %d, thing = %d%s }" % [put.index, things[does], "" if put.rest == 0 else ", rest = " + lower._float(put.rest)])
	return "" if sets.is_empty() else "Animator.SetByClips { %ssets = [%s] }" % ["" if puts[0].by == own else "animated = %s, " % names[puts[0].by], ", ".join(sets)]


## Whether what's set of a node itself, not of its shapes, is by its own animator
static func by_itself(n: Dictionary) -> bool:
	return n.get("puts", []).any(func(put: Dictionary) -> bool: return put.has("index") and put.by == n.path)


## The rest of what's set of these nodes and their shapes, once all have a name: [[the entity's, its Animator.SetByClips], ...]
func by_others(lower: RefCounted, nodes: Array, names: Dictionary) -> Array:
	var out := []
	for n: Dictionary in nodes:
		if n.has("joint"):
			continue
		if not by_itself(n) and names.has(n.path):
			out.append([names[n.path], component(lower, n, names)])
		for s: Dictionary in n.get("body", {}).get("shapes", []):
			if s.has("puts") and names.has(PurrLowerShape.path_of(n, s)):
				out.append([names[PurrLowerShape.path_of(n, s)], component(lower, s, names)])
	return out.filter(func(its: Array) -> bool: return its[1] != "")


## The paths of the nodes these need a name for: each that another's animator sets something of, and the animators
static func named(nodes: Array) -> Dictionary:
	var out := {}
	for n: Dictionary in nodes:
		for its: Array in of([n]):
			if its[1].has("index") and (its[0] != n or its[1].by != n.path):
				out[its[1].by] = true
				if its[0] == n:
					out[n.path] = true
	return out


# The lines that put `value` where it goes, "" where the match has none
static func _put(lower: RefCounted, put: Dictionary) -> String:
	match put.kind:
		"disabled":
			return "if (world.Get<Godot.CollisionShape>(entity).disabled != (value != 0)) Godot.DisableShape(world, entity, value != 0);"
		"monitoring":
			return "Godot.SetMonitoring(world, entity, value != 0);"
		"field":
			var of := _field(lower, put)
			var to := "" if of.is_empty() else _as(of[2], of[3], put.to)
			var at: String = "" if of.is_empty() else of[1] + ("" if put.to == "" else "." + put.to)
			return "" if to == "" else "if (world.TryGet<%s>(entity, out var its) && its.%s != %s) world.Edit<%s>(entity, set) { set.%s = %s; }" % [of[0], at, to, of[0], at, to]
	var does: Array = ["ShapePositionOf", "SetShapePosition"] if put.kind == "position" else PurrLowerShape.SIZES[put.kind].slice(1)
	if put.to == "":
		return "if (Godot.%s(world, entity) != value) Godot.%s(world, entity, value);" % does
	return "mut var its = Godot.%s(world, entity); if (its.%s != value) { its.%s = value; Godot.%s(world, entity, its); }" % [does[0], put.to, put.to, does[1]]


# The component a field of a script is in, its name there, its type and whether that's an enum: [] where the match has none. A C#
# game's build says it in the put (`is`)
static func _field(lower: RefCounted, put: Dictionary) -> Array:
	if put.has("is"):
		return put["is"]
	var on: String = put["class"]
	var name: String = put.field
	var cls: String = lower.declaring(on, "fields", name)
	if cls != "":
		var type: String = lower._classes[cls].fields[name].type
		return [cls, lower.word(name), lower._purr_type(type, cls), lower.resolve_enum(type, cls) != ""]
	for of: String in lower._classes.get(on, {}).get("chain", []):   # ...or one of a .purr struct, `stats__armor`
		for field: String in lower._classes[of].fields:
			var its: Array = _within(lower, lower._classes[of].fields[field].type, lower.word(field), name.trim_prefix(field)) if name.begins_with(field + "__") else []
			if not its.is_empty():
				return [of] + its
	return []


# What `rest`, `__armor` or `__bag__size`, is in a struct: [its name there, its type, whether that's an enum]
static func _within(lower: RefCounted, type: String, at: String, rest: String) -> Array:
	for field: String in lower.shared_types.get(type, {}).get("fields", {}):
		var of: String = lower.shared_types[type].fields[field]
		var its: String = at + "." + lower.word(field)
		if rest == "__" + field:
			return [its, lower._purr_type(of), lower._enums.has(of)]
		if rest.begins_with("__" + field + "__"):
			return _within(lower, of, its, rest.substr(2 + field.length()))
	return []


# `value` as a field's type, or as one axis of it: "" for one no animation's number is
static func _as(type: String, is_enum: bool, axis: String) -> String:
	if is_enum:
		return "%s(int(value))" % type if axis == "" else ""
	if axis != "":
		return "int(value)" if type in ["int2", "int3", "int4"] else "value" if type in ["float2", "float3", "float4", "Color"] else ""
	return {"bool": "(value != 0)", "float": "value", "double": "value", "int": "int(value)", "long": "long(value)"}.get(type, "")


## The system that puts it all there, "" for a game whose animations set none. `box`: the package of its physics, "" for none
func text(box: String) -> String:
	if things.is_empty():
		return ""
	var cases := PackedStringArray()
	for does: String in things:
		cases.append("        case %d:\n        {\n            %s\n            break;\n        }\n" % [things[does], does])
	return """
// What the animations set of the match beside bones, by what plays (Animator.SetByClips)
[Stage(Animator.AnimatorStages.Step, 4)%s]
system Godot_SetByClips(Animator.SetByClips by, mut World world)
{
    if (!world.TryGet<Animator.Animated>(by.animated == default ? this : by.animated, out var a)) return;
    foreach (var one in by.sets)
    {
        mut float value = one.rest;
        if (Animator.PlayedCurve(a, one.curve, value)) Godot_SetByClip(world, this, one.thing, value);
    }
}

void Godot_SetByClip(mut World world, Entity entity, int thing, float value)
{
    switch (thing)
    {
%s    }
}""".replace("\r", "") % ["" if box == "" else ", Before(%s.PhysicsStages.Step)" % box, "".join(cases)]
