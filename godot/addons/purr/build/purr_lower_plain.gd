## Places under a plain node, one the match doesn't have: a Node3D or a Node2D with no simulated script, moved, turned or scaled
## in the scene, that a simulated node is under. The match has the simulated node where it is in the world, or on the nearest
## node above it that it does have. Where code asks for its place on the plain one (`position`, `rotation`, `scale`), a
## PlainParents.Parent beside it says where that stands, and the code goes through packages/plainparents. What's here is for
## both languages: what a scene says of such a node (describe, component), and what a script's words become (read, put).
## `lower` is a PurrLower and `ctx` a PurrLowerCtx, not named, as a cycle of names leaks the scripts at exit.
##
## C#'s words are lowered by purr-cs (Lowerer.Godot.Plain.cs), to the same calls.
##
## A game is lowered as if there were none. Where a scene has one whose class's code asks (`found`), the build lowers it once
## more with the classes (`plain`), so any other game's match is as if this weren't here.
@tool
class_name PurrLowerPlain
extends RefCounted

# What reads and sets each of a Transform's own places
const NAMES := {"localPosition": "Position", "localRotation": "Turn", "localScale": "Scale"}


## What a node with no body has above it, as its scene is read: {on: the path of its parent, stands: where that is in the world
## (a Transform3D or a Transform2D), position, turn, scale: its own there}. {} where nothing above it has a place.
## `world_of(node)`: where a node is in the world, by its scene
static func describe(root: Node, node: Node, world_of: Callable) -> Dictionary:
	var above := node.get_parent() if node != root and not node.get("top_level") else null
	if node is Node3D and above is Node3D:
		var its := node as Node3D
		return {"on": str(root.get_path_to(above)), "stands": world_of.call(above), "position": its.position, "turn": its.quaternion, "scale": its.scale}
	if node is Node2D and above is Node2D:
		var its := node as Node2D
		return {"on": str(root.get_path_to(above)), "stands": world_of.call(above), "position": its.position, "turn": its.rotation, "scale": its.scale}
	return {}


## From a scene's frame to its root's own place and turn (PurrBuild.from_root)
static func put_from(to_root: Variant, n: Dictionary) -> void:
	if not n.get("plain", {}).is_empty():
		n["plain"] = n.plain.merged({"stands": to_root * n.plain.stands}, true)


## The PlainParents.Parent of a node `n`, "" for none: where it's under what the match has, or that is where the match has its
## own, or no code asks. `above`: the node it is under in the match, {} for the world. `put`: where its Transform is on that
static func component(lower: RefCounted, n: Dictionary, above: Dictionary, put: Dictionary) -> String:
	var plain: Dictionary = n.get("plain", {})
	if plain.is_empty() or plain.on == above.get("path", "") or n.has("posed") or not n.get("body", {}).is_empty():
		return ""
	var on := _stands_2d(plain.stands, above) if n.get("flat", false) else _stands_3d(plain.stands, above)
	if on.is_empty() or not _asked(lower, n):
		return ""
	var flat: bool = n.get("flat", false)
	var turn := func(by: Variant) -> String: return lower._quat(Quaternion(Vector3.BACK, by) if flat else by)
	var size := func(by: Variant) -> String: return "float3(%s, %s, 1.0)" % [lower._float(by.x), lower._float(by.y)] if flat else lower._float3(by)
	var place := func(by: Variant) -> String: return "float3(%s, %s, 0.0)" % [lower._float(by.x), lower._float(by.y)] if flat else lower._float3(by)
	var said := PackedStringArray(["at = " + place.call(on.at), "turn = " + turn.call(on.turn), "scale = " + size.call(on.scale)])
	if on.skew != Vector3.ZERO:
		said.append("skew = " + lower._float3(on.skew))
	if flat:
		said.append("flat = true")
	said.append_array(["given = true", "givenAt = " + place.call(plain.position), "hasAt = " + place.call(put.position),
		"givenTurn = " + turn.call(plain.turn), "hasTurn = " + turn.call(put.angle if flat else put.rotation),
		"givenSize = " + size.call(plain.scale), "hasSize = " + size.call(put.scale)])
	return "PlainParents.Parent { %s }" % ", ".join(said)


# Where a plain node stands on the one the match has: a turn, and what's left of its basis, whose y may lean along x and whose z
# along both. {} for one that stands where that does, or that has no size
static func _stands_3d(stands: Transform3D, above: Dictionary) -> Dictionary:
	var at := stands if above.is_empty() else Transform3D(Basis(above.rotation).scaled_local(above.scale), above.position).affine_inverse() * stands
	if at.is_equal_approx(Transform3D.IDENTITY) or is_zero_approx(at.basis.determinant()):
		return {}
	var x := at.basis.x.normalized()
	var y := (at.basis.y - x * x.dot(at.basis.y)).normalized()
	var z := x.cross(y)
	return {"at": at.origin, "turn": Basis(x, y, z).get_rotation_quaternion(), "scale": Vector3(x.dot(at.basis.x), y.dot(at.basis.y), z.dot(at.basis.z)),
		"skew": _none_near(Vector3(x.dot(at.basis.y), x.dot(at.basis.z), y.dot(at.basis.z)))}


static func _stands_2d(stands: Transform2D, above: Dictionary) -> Dictionary:
	var at := stands if above.is_empty() else Transform2D(above.angle, above.scale, 0.0, above.position).affine_inverse() * stands
	if at.is_equal_approx(Transform2D.IDENTITY) or is_zero_approx(at.determinant()):
		return {}
	var x := at.x.normalized()
	var y := x.orthogonal() * -1.0   # (a quarter on from x: Godot's is a quarter back)
	return {"at": at.origin, "turn": x.angle(), "scale": Vector2(x.dot(at.x), y.dot(at.y)), "skew": _none_near(Vector3(x.dot(at.y), 0.0, 0.0))}


static func _none_near(skew: Vector3) -> Vector3:
	return Vector3.ZERO if skew.is_zero_approx() else skew


# Whether code asks for the place of a node of these classes, or of one whose class it doesn't say. The first time through,
# the classes are kept for the next
static func _asked(lower: RefCounted, n: Dictionary) -> bool:
	var classes: Array = lower.places_classes.call(n)
	var asked := classes.filter(func(c: String) -> bool: return lower.asks_places.has(c))
	if asked.is_empty() and not lower.asks_places.has(""):
		return false
	lower.found[""] = true
	for c: String in asked:
		lower.found[c] = true
	lower.found.merge(lower.put_beside)
	return not lower.plain.is_empty()


# ---------------------------------------------------------------------------
# A script's words

## One of the node's own places as its code has it: `place` is its Transform's, `transform.localPosition` or `.xy` of it.
## `cls`: the class whose code it is
static func read(ctx: RefCounted, place: String, cls: String) -> String:
	if not _is_own(ctx, place, cls):
		return place
	ctx.needs.world = maxi(ctx.needs.world, 1)
	ctx.needs.xf = maxi(ctx.needs.xf, 1)
	return _read(ctx.me(), place, "transform")


## ...given it: `value` is of the place's type. A statement with no `;`
static func put(ctx: RefCounted, place: String, value: String, cls: String) -> String:
	if not _is_own(ctx, place, cls):
		return "%s = %s" % [place, value]
	ctx.needs.world = 2
	ctx.needs.xf = 2
	return _put(ctx.me(), place, "transform", value)


## How the node is turned on the plain one it's under, of the turn `turn` it would have in the match
static func turn_on(ctx: RefCounted, turn: String, cls: String) -> String:
	return "PlainParents.GodotTurnBeside(world, %s, %s)" % [ctx.me(), turn] if _is_own(ctx, "transform.localRotation", cls) else turn


## Whether a place is one on what the node is under, which the match may not have
static func _is_own(ctx: RefCounted, place: String, cls: String) -> bool:
	if not place.trim_suffix(".xy") in ["transform.localPosition", "transform.localRotation", "transform.localScale"] or ctx.in_world:
		return false
	ctx.lower.asks_places[cls] = true
	return ctx.lower.plain.has(cls)


## Another node's place, read or set by packages/godot's names in _godot_helpers: `t.localPosition` of the entity `e`, whose
## Transform `t` is
static func read_of(lower: RefCounted, place: String) -> String:
	return place if lower.plain.is_empty() else _read("e", place, place.get_slice(".", 0))


static func put_of(lower: RefCounted, place: String, value: String) -> String:
	return "%s = %s;" % [place, value] if lower.plain.is_empty() else _put("e", place, place.get_slice(".", 0), value) + ";"


## A script names the place of another node, of the lowering's type `type`
static func note(lower: RefCounted, type: String) -> void:
	var cls := type.trim_prefix("Entity:")
	lower.asks_places[cls if lower._classes.has(cls) else ""] = true


## Code puts a node of class `cls` beside one of the lowering's type `type`
static func beside(lower: RefCounted, cls: String, type: String) -> void:
	note(lower, type)
	for c: String in lower._classes[cls].chain:
		lower.put_beside[c] = true


## A place from what the match has above it, `above`, of a node that's made beside another: that goes on the plain one the
## other is on, too
static func at_beside(lower: RefCounted, above: String, at: String) -> String:
	var other := ""
	if above.begins_with("world.Parent("):
		other = above.trim_prefix("world.Parent(").trim_suffix(")")
	elif above.begins_with("Godot.AboveOwner("):
		other = above.replace("AboveOwner", "OwnerOf")
	return at if other == "" or lower.plain.is_empty() else "PlainParents.GodotAtBeside(world, %s, %s)" % [other, at]


static func _read(entity: String, place: String, holder: String) -> String:
	return "PlainParents.Godot%s(world, %s, %s)%s" % [NAMES[place.get_slice(".", 1)], entity, holder, ".xy" if place.ends_with(".xy") else ""]


static func _put(entity: String, place: String, holder: String, value: String) -> String:
	return "PlainParents.GodotPut%s(world, %s, %s, %s)" % [NAMES[place.get_slice(".", 1)], entity, holder, value]
