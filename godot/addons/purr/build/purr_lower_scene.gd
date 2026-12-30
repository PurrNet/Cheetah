## A scene's nodes as the lines that spawn them, for a GDScript game's scenes (PurrLower) and a C# game's
## (PurrBuildCSharp): the fill of a scene the match opens, and what is under the root of a scene code makes. Which node
## needs a variable, what is a part of what, what is under what and in which order is worked out here, once; a language
## says only what its classes are and how the runner finds a node (`says`). `lower` is a PurrLower, not named, as a cycle of
## names leaks the scripts at exit.
@tool
class_name PurrLowerScene
extends RefCounted


## The lines, each a whole statement. `lower`: the PurrLower that writes bodies, shapes and joints. `nodes`: as PurrBuild
## describes them, a node after the one it is under. `root`: {} for a scene's fill; for what is under the root of a scene
## code makes, {name: the root's variable, node: the root as described, owner: the text of who it was given to, size: the
## scale its Transform has in the match}. A node of that is put from what it's under, and a body from where the root is in
## the world, which the lines have as `position` and `rotation`, in 2D its axes as `across` and `down`, and as `owned`
## whether anyone was given it. Their places are as described from the root's own (PurrBuild.from_root).
## `says`, of each node `n` (a Callable each):
##   held(n)          whether the match has it; what it can't have of it is said there
##   values(n)        the components of its classes, of its SimulatedComponent children and of its animator
##   node_of(n)       the component that names it to the runner, a GodotSource, a GodotFixed or a GodotPart; "" for none
##   shape_of(path)   the same of a collision shape code reaches; "" for one with no node (PurrLowerShape.spawns)
##   fields(n)        the paths of the nodes in its fields
##   links(n, names)  the lines that give those to it, `names` each path's variable
##   joint(j, bodies, over)  the lines of a joint (PurrLowerJoints), `over` the variable of the node it goes with, "" for none.
##                    `j.number` tells it from the others
##   owned(n)         whether it goes to who the root is given to
##   done(n, lines, alone)   once it is spawned: its lines, and whether they stand without any other's
static func lines(lower: RefCounted, nodes: Array, says: Dictionary, root := {}) -> PackedStringArray:
	var under: bool = not root.is_empty()
	var joined := {}   # the paths of bodies a joint names, or with wheels
	var above := {}    # the paths of nodes a simulated node is nested under
	var linked := {}   # the paths of nodes in another's field, or with one in a field of theirs
	var ties := {}     # the paths of nodes a joint goes with
	var ours := {}     # the paths of all a joint may go with
	for n: Dictionary in nodes:
		# None in a sharded match: the joint would be on the server that has the node, and its bodies may be on another
		if not lower.sharded and not n.has("joint") and not n.has("wheel"):
			ours[n.path] = true
	for n: Dictionary in nodes:
		if n.has("joint"):
			joined[n.joint.a] = true
			joined[n.joint.b] = true
			if n.joint.a != "" or n.joint.b != "":   # (one that joins nothing has no lines)
				ties[_goes_with(n, ours)] = true
			continue
		if n.has("wheel"):
			joined[n.wheel.car] = true
		if n.has("ray"):
			joined[n.ray.parent] = true
		if n.get("region", {}).get("on", "") != "":
			linked[n.region.on] = true
		var over := PurrLowerCarried.up(n)
		if over != "":
			above[over] = true
		if n.has("bone"):
			linked[n.bone.animator] = true
		if n.has("posed"):
			linked[n.posed.animator] = true
	for n: Dictionary in nodes + ([root.node] if under else []):
		if not n.has("joint"):
			for path: String in says.fields.call(n):
				linked[n.path] = true
				linked[path] = true
	# In a game that disables nodes, what each is under for that (PurrLowerOff): each it takes a line to say of has a name
	var turned: Dictionary = PurrLowerOff.placed(nodes, under) if lower.turns else {}
	var parent_of := func(n: Dictionary) -> String:
		var up := PurrLowerCarried.up(n)
		return "." if up == "" and under and n.get("body", {}).is_empty() else up
	for n: Dictionary in nodes:
		var its: Dictionary = turned.get(n.path, {})
		if its.is_empty():
			continue
		if its.mode != 0 or its.between != 0:
			linked[n.path] = true
		if its.under != "" and its.under != parent_of.call(n):
			linked[n.path] = true
			linked[its.under] = true
	var names := {}    # path: its entity's variable
	var bodies := {}   # path: {name (its entity's variable), node}
	var out := PackedStringArray()
	var carried := []   # [the variable of a body that goes with the node above it, that node's path]
	var held := {}     # the variables of those that others go with, once told
	var by := {}       # path: the node there, for what is under it
	if under:
		by["."] = root.node.merged({"position": Vector2.ZERO, "angle": 0.0, "scale": root.size} if root.node.get("flat", false)
			else {"position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": root.size}, true)
		names["."] = root.name
		if not root.node.get("body", {}).is_empty():
			bodies["."] = {"name": root.name, "node": {"position": Vector2.ZERO, "angle": 0.0, "body": root.node.body} if root.node.get("flat", false)
				else {"position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "body": root.node.body}}
		out.append_array(PurrLowerShape.spawns(lower, root.node, root.name, names, func(path: String) -> String: return _held_by(says.shape_of.call(path), root.name)))
	for k in nodes.size():
		var n: Dictionary = nodes[k]
		if n.has("joint") or not says.held.call(n):
			continue
		var owned: bool = under and says.owned.call(n)
		if n.has("wheel"):   # A part of its car's body, spawned after it: the scene has a wheel under its car
			if names.has(n.wheel.car):
				var on_car := PurrLowerVehicle.parts(lower, n, names[n.wheel.car])
				on_car.append_array(says.values.call(n))
				on_car.append(_held_by(says.node_of.call(n), root.get("name", "")))
				var wheel := ""
				if owned or linked.has(n.path):
					wheel = ("part_%d" if under else "wheel_%d") % k
					names[n.path] = wheel
				_spawned(out, says, n, ["%sSpawn(%s); // %s" % ["" if wheel == "" else "var %s = " % wheel, ", ".join(on_car), n.path]], false)
				if owned:
					out.append(_given(wheel, root))
			continue
		var flat: bool = n.get("flat", false)
		var at: String = (under_2d(lower, n.position) if flat else "position + rotation * " + lower._float3(n.position)) if under else lower._float2(n.position) if flat else lower._float3(n.position)
		var turn: String = "%s%s" % [("rotation + " if flat else "rotation * ") if under else "", lower._float(n.angle) if flat else lower._quat(n.rotation)]
		var parts: Array = lower._place(n, at, turn)
		if parts.is_empty():
			continue
		var has_body: bool = not n.get("body", {}).is_empty()
		var goes: bool = has_body and n.get("carried", "") != ""
		by[n.path] = n
		var from := n   # where its Transform puts it: under a made root, from what it's under, wherever code puts the root
		var from_at := at
		var from_turn := turn
		if under and (goes or not has_body):
			from = _from(n, by.get(PurrLowerCarried.up(n), by["."]))
			from_at = lower._float2(from.position) if flat else lower._float3(from.position)
			from_turn = lower._float(from.angle) if flat else lower._quat(from.rotation)
			if not has_body:
				parts = lower._place(from, from_at, from_turn)
		# Its height maps, a body each, which go with this one where it goes anywhere
		var takes: bool = (goes or n.has("moved") or has_body and turned.has(n.path) and linked.has(n.path)) and not under and n.body.shapes.any(func(s: Dictionary) -> bool: return s.kind == "HeightField")
		if not flat and not under:   # (one under a made root is refused: PurrLower._shapes_held)
			var heights: PackedStringArray = lower._height_fields(n, takes, "heights_%d" % k)
			for i in heights.size() if takes else 0:
				carried.append(["heights_%d_%d" % [k, i], n.path])
			out.append_array(heights)
		# A body a node is nested under has a Transform too, for it to be under, and one with a NavMesh, which is where that has
		# it: where the body is after each step (Godot_FollowBody). So has one that goes with the node it's under itself (PurrLowerCarried), which says where
		var walked: String = lower.navigation.component(n.get("navigation", ""))
		if has_body and (goes or takes or above.has(n.path) or walked != ""):
			parts.insert(1, lower._carried_at(from, from_at, from_turn))
			lower._carries = lower._carries or not goes
		if goes:
			parts.append_array(["GodotCarried"] + PurrLowerCarried.sized(lower, n))
		lower.carried = lower.carried or goes or takes
		if goes:   # (its Transform is its place, which its body goes to)
			var plays: Variant = n.get("animator_desc", n.get("animator"))
			if plays is Dictionary:
				plays["own_place"] = false
		parts.append_array(says.values.call(n))
		if walked != "":
			parts.append(walked)
		var told: String = lower.navigation.agent(n)
		if told != "":
			parts.append(told)
		if n.has("spawner"):
			parts.append(PurrLowerSpawner.component(lower, n.spawner))
		if n.has("ray"):
			parts.append(PurrLowerRay.component(lower, n.ray, names))
		if n.has("obstacle"):
			parts.append(PurrLowerObstacle.component(lower, n.obstacle))
		if n.has("region"):
			var on: String = n.region.get("on", n.path)
			parts.append(PurrLowerObstacle.region(lower.navigation.numbered(n.region), "" if on == n.path else names[on] if on != "" else "this"))
		var on_bone: bool = n.has("bone") and names.has(n.bone.animator)   # (above it in the scene, so spawned before)
		if on_bone:
			parts.append("Animator.OnBone { animated = %s, %s }" % [names[n.bone.animator], n.bone.on])
		if n.has("posed") and names.has(n.posed.animator) and names.has(n.posed.above):
			parts.append("Animator.Posed { animated = %s, above = %s, %s }" % [names[n.posed.animator], names[n.posed.above], n.posed.on])
			if n.posed.kept != "":
				parts.append("Animator.Kept { %s }" % n.posed.kept)
		var up: String = names.get(n.get("parent", ""), root.get("name", ""))
		# What it goes with where it isn't under that in the match: the root, or in a game whose code gives nodes other
		# parents the one it's under here
		var holder := ""
		if under and has_body and not goes:
			holder = up if lower.moves.gives else root.name
			_holds(lower, out, holder, root, held)
		var shown_by: String = _held_by(says.node_of.call(n), holder)
		if shown_by != "":
			parts.append(shown_by)
		if turned.has(n.path):
			parts.append_array(PurrLowerOff.components(n, turned[n.path], shown_by.begins_with("GodotSource") or shown_by.begins_with("GodotPart") and not lower._still(n)))
		var beside: Array = lower._parts(n)
		var shaped := PurrLowerShape.any(n)
		var name := ""
		if under:
			if not has_body or not beside.is_empty() or shaped or joined.has(n.path) or goes or above.has(n.path) or linked.has(n.path) or ties.has(n.path) or owned:
				name = "part_%d" % k
		elif has_body and (not beside.is_empty() or shaped or joined.has(n.path) or goes or takes):
			name = "body_%d" % k
		elif above.has(n.path) or up != "" or linked.has(n.path) or ties.has(n.path):
			name = "node_%d" % k
		if name != "":
			names[n.path] = name
			if has_body:
				bodies[n.path] = {"name": name, "node": n}
		var its := ["%sSpawn(%s); // %s" % ["" if name == "" else "var %s = " % name, ", ".join(parts), n.path]]
		var of: String = root.get("name", "")   # what its shapes past the first of a kind go with
		if under and lower.moves.gives and holder != root.name:
			of = name
			if not beside.is_empty() or shaped:
				its.append("%s.Add(GodotHolds { });" % name)
				lower.parts_hold = true
				held[name] = true
		for part: Array in beside:
			its.append("Spawn(%s.Part { of = %s }, %s%s);" % ["Box2D" if flat else "Box3D", name, ", ".join(part + PurrLowerCarried.sized(lower, n, name)),
				"" if not under else ", GodotPart { root = %s, node = -1, holder = %s }" % [root.name, of]])
		its.append_array(PurrLowerShape.spawns(lower, n, name, names, func(path: String) -> String: return _held_by(says.shape_of.call(path), of)))
		for field: Array in n.get("linked_fields", []) if takes else []:
			carried.append([names[PurrLowerShape.path_of(n, field[0])], n.path])
		# One that nothing else needs, and that needs nothing else
		_spawned(out, says, n, its, up == "" and not n.has("region") and not goes and not on_bone and not above.has(n.path) and not joined.has(n.path) and not linked.has(n.path) and not ties.has(n.path) and
			not shaped and not n.get("body", {}).get("shapes", []).any(func(s: Dictionary) -> bool: return s.kind == "HeightField"))
		if not has_body and up != "":   # (a body is where it is in the world)
			out.append("%s.SetParent(%s);%s" % [name, up + ", false" if under else up, "" if under else " // where it is, under " + n.parent])
		if goes:
			carried.append([name, n.carried])
		if owned:
			out.append(_given(name, root))
	for its: Array in carried:   # Once all are there: a C# game's scenery is spawned before what carries it
		if names.has(its[1]):
			out.append("%s.SetParent(%s);%s" % [its[0], names[its[1]] + ", false" if under else names[its[1]], "" if under else " // it goes with " + its[1]])
	for n: Dictionary in ([root.node] if under else []) + nodes:
		if not n.has("joint") and names.has(n.path):
			out.append_array(says.links.call(n, names))
	for path: String in turned:
		if names.has(path):
			out.append_array(PurrLowerOff.links(names[path], turned[path], parent_of.call(by[path]), names))
	if under and root.node.get("off", {}).get("mode", 0) != 0 and not turned.is_empty():   # (its own is before these)
		out.append("%s.Send(Godot.ProcessChanged { of = %s });" % [root.name, root.name])
	for k in nodes.size():
		var j: Dictionary = nodes[k]
		if j.has("joint"):
			out.append_array(says.joint.call(j.merged({"number": k}), bodies, names.get(_goes_with(j, ours), "")))
	return out


# The node a joint goes with when code frees that, as in Godot: the nearest above it in the scene of those in `ours`. "" for
# none, for the root of a scene code makes, which takes all along, and for a body it joins, without which it holds nothing
static func _goes_with(j: Dictionary, ours: Dictionary) -> String:
	var at: String = j.path
	while at != ".":
		at = at.get_base_dir() if at.contains("/") else "."
		if ours.has(at):
			return "" if at in [j.joint.a, j.joint.b] else at
	return ""


# A GodotPart with what it goes with
static func _held_by(part: String, holder: String) -> String:
	return part.trim_suffix(" }") + ", holder = %s }" % holder if holder != "" and part.begins_with("GodotPart {") else part


static func _holds(lower: PurrLower, out: PackedStringArray, holder: String, root: Dictionary, held: Dictionary) -> void:
	if holder != root.name and not held.has(holder):
		held[holder] = true
		out.append("%s.Add(GodotHolds { });" % holder)
		lower.parts_hold = true


static func _spawned(out: PackedStringArray, says: Dictionary, n: Dictionary, its: Array, alone: bool) -> void:
	out.append_array(its)
	if says.has("done"):
		says.done.call(n, its, alone)


static func _given(name: String, root: Dictionary) -> String:
	return "if (owned) %s.Add(Owner { player = %s });" % [name, root.owner]


# A node of a made scene as it's put from another of its, `above`, both described from the scene's root
static func _from(n: Dictionary, above: Dictionary) -> Dictionary:
	if above.get("path", "") == "." and above.scale == (Vector2.ONE if n.get("flat", false) else Vector3.ONE):
		return n
	if n.get("flat", false):
		var at := Transform2D(above.angle, above.scale, 0.0, above.position).affine_inverse() * Transform2D(n.angle, n.scale, 0.0, n.position)
		return n.merged({"position": at.origin, "angle": at.get_rotation(), "scale": at.get_scale()}, true)
	var at := Transform3D(Basis(above.rotation).scaled_local(above.scale), above.position).affine_inverse() \
		* Transform3D(Basis(n.rotation).scaled_local(n.scale), n.position)
	return n.merged({"position": at.origin, "rotation": at.basis.get_rotation_quaternion(), "scale": at.basis.get_scale()}, true)


## Where a 2D node under a made scene's root goes, by the root's axes
static func under_2d(lower: RefCounted, at: Vector2) -> String:
	return "position + across * %s + down * %s" % [lower._float(at.x), lower._float(at.y)]


## The lines that say those axes, where the root is put at `position`, turned by `rotation`
const AXES := ["var across = float2(Math.Cos(rotation), Math.Sin(rotation));", "var down = float2(-across.y, across.x);"]

## Where what code makes under another node is in the world, as Godot's tree has it: a body is placed there. `above` a node
## with no Transform (none, or a body) puts it nowhere else
static func put_under(flat: bool) -> String:
	return (PUT_UNDER_2D if flat else PUT_UNDER_3D).replace("\r", "")


const PUT_UNDER_3D := """// Where what is put at `position` and turned by `rotation` under another node is in the world
void Godot_PutUnder(World world, Entity above, float3 position, quaternion rotation, out float3 at, out quaternion turn)
{
    at = position;
    turn = rotation;
    if (!world.Has<Transform>(above)) return;
    var over = world.LocalToWorld(above);
    float way = Math.Dot(Math.Cross(over.c0.xyz, over.c1.xyz), over.c2.xyz) < 0.0 ? -1.0 : 1.0;
    at = over.c0.xyz * position.x + over.c1.xyz * position.y + over.c2.xyz * position.z + over.c3.xyz;
    turn = quaternion.LookRotation(over.c2.xyz * way, over.c1.xyz * way) * rotation;
}"""

const PUT_UNDER_2D := """// Where what is put at `position` and turned by `rotation` under another node is in the world
void Godot_PutUnder(World world, Entity above, float2 position, float rotation, out float2 at, out float turn)
{
    at = position;
    turn = rotation;
    if (!world.Has<Transform>(above)) return;
    var over = world.LocalToWorld(above);
    float2 across = over.c0.xy * Math.Cos(rotation) + over.c1.xy * Math.Sin(rotation);
    at = over.c0.xy * position.x + over.c1.xy * position.y + over.c3.xy;
    turn = Math.Atan2(across.y, across.x);
}"""


## Box2D's world in Godot's 2D units: a meter is PurrLower.PIXELS_PER_METER of them, told before every step, and not in the
## scene's fill: a start that calls C is refused a Consensus room, and a machine that joins from a snapshot never had it
const PIXELS := """// Box2D's world in Godot's 2D units: a meter is %s pixels, told before each step (a machine that joins from a
// snapshot never had the scene's fill)
[Before(Box2D.PhysicsStages.Step)]
system Godot_Pixels()
{
    Box2D.UseLengthUnits(%s);
}"""


static func pixels(lower: RefCounted) -> String:
	var meter: String = lower._float(lower.PIXELS_PER_METER)
	return PIXELS.replace("\r", "") % [meter, meter]


## What the main scene's fill says to the world: Godot's gravity (a Vector2's already in pixels), and in 2D the world's
## speeds, Box2D's own a meter
static func world(lower: RefCounted, gravity: Variant) -> PackedStringArray:
	if gravity is Vector3:
		return ["physics.gravity = %s;" % lower._float3(gravity)]
	var meter: String = lower._float(lower.PIXELS_PER_METER)
	return ["physics.gravity = %s;" % lower._float2(gravity), "physics.contactSpeed = %s;" % lower._float(3.0 * lower.PIXELS_PER_METER),
		"physics.bounceSpeed = %s;" % meter, "physics.hitSpeed = %s;" % meter]


## What the scene at `path` has of its own to be walked, before anything of it is spawned: a node's code may ask as it spawns
static func walked(lower: RefCounted, path: String) -> PackedStringArray:
	var surfaces: String = lower.navigation.of_scene(path)
	return PackedStringArray([] if surfaces == "" else ["this.Add(%s); // its NavigationRegion3Ds" % surfaces])


## The scene simulated code changes to as number `k`, its file at `path`, and the head of its fill
static func level(k: int, path: String) -> String:
	return "[SceneNumber(%d)] scene GodotLevel%d { } // %s, which simulated code changes to\n\nevent(EarlySpawned) FillGodotLevel%d(with GodotLevel%d)" % [k, k, path, k, k]


## The mark of the scene's own entity, whose number says which it is: the runner shows the scene it stands for
static func stands_for(k: int) -> String:
	return "this.Add(GodotSource { node = %d }); // the runner shows the scene this stands for" % (-2 - k)
