## A scene's nodes as the match has them, for a GDScript game's scenes (PurrLower) and a C# game's (PurrBuildCSharp): the
## lines that spawn them, for the fill of a scene the match opens (lines), and the prefab of a scene that code spawns (tree).
## What is a part of what, what is under what and in which order is worked out here, once; a language says only what its
## classes are and how the runner finds a node (`says`). `lower` is a PurrLower, not named, as a cycle of names leaks the
## scripts at exit.
@tool
class_name PurrLowerScene
extends RefCounted


## The lines, each a whole statement. `lower`: the PurrLower that writes bodies, shapes and joints. `nodes`: as PurrBuild
## describes them, a node after the one it is under.
## `says`, of each node `n` (a Callable each):
##   held(n)          whether the match has it; what it can't have of it is said there
##   values(n)        the components of its classes, of its SimulatedComponent children and of its animator
##   node_of(n)       the component that names it to the runner, a GodotSource, a GodotFixed or a Godot.ScenePart; "" for none
##   shape_of(path)   the same of a collision shape code reaches; "" for one with no node (PurrLowerShape.made)
##   fields(n)        the paths of the nodes in its fields
##   links(n, names)  what gives those to it, `names` each path's name here: a line each, or in a prefab [component, [[field, value], ...]] each
##   joint(j, bodies, world)   the entities of a joint (PurrLowerJoints.made)
##   done(n, lines, alone)     once it is spawned: its lines, and whether they stand without any other's
static func lines(lower: RefCounted, nodes: Array, says: Dictionary) -> PackedStringArray:
	var joined := {}   # the paths of bodies a joint names, or with wheels
	var above := {}    # the paths of nodes a simulated node is nested under
	var linked := {}   # the paths of nodes in another's field, or with one in a field of theirs
	var ties := {}     # the paths of nodes a joint goes with, or a body that stands in the world, with that body's own
	var ours := _ours(lower, nodes)
	var placed := {}   # path: the node there
	for n: Dictionary in nodes:
		if n.has("joint"):
			joined[n.joint.a] = true
			joined[n.joint.b] = true
			if n.joint.a != "" or n.joint.b != "":   # (one that joins nothing has no lines)
				ties[_goes_with(n, ours)] = true
			continue
		if n.has("wheel"):
			joined[n.wheel.car] = true
		else:
			placed[n.path] = n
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
	for n: Dictionary in nodes:
		if not n.has("joint"):
			for path: String in says.fields.call(n):
				linked[n.path] = true
				linked[path] = true
			if lower.asks_owner:
				linked[n.get("owner", "")] = true
	for n: Dictionary in placed.values():
		var over := PurrLowerCarried.leaves_with(placed, n)
		if over != "":
			ties[n.path] = true
			ties[over] = true
		elif n.get("leaves", false) and _has_heights(n):
			ties[n.path] = true
	linked.merge(PurrLowerCurves.named(nodes))
	# In a game that disables nodes, what each is under for that (PurrLowerOff): each it takes a line to say of has a name
	var turned: Dictionary = PurrLowerOff.placed(nodes, false) if lower.turns else {}
	for n: Dictionary in nodes:
		var its: Dictionary = turned.get(n.path, {})
		if its.is_empty():
			continue
		if its.mode != 0 or its.between != 0:
			linked[n.path] = true
		if its.under != "" and its.under != PurrLowerCarried.up(n):
			linked[n.path] = true
			linked[its.under] = true
	var names := {}    # path: its entity's variable
	var bodies := {}   # path: {name (its entity's variable), node}
	var out := PackedStringArray()
	var carried := []   # [the variable of a body that goes with the node above it, that node's path]
	var loose := []    # [the variable of what stands in the world in the match, the path of the node it leaves with]
	var by := {}       # path: the node there, for what is under it
	for k in nodes.size():
		var n: Dictionary = nodes[k]
		if n.has("joint") or not says.held.call(n):
			continue
		if n.has("wheel"):   # A part of its car's body, spawned after it: the scene has a wheel under its car
			if names.has(n.wheel.car):
				var on_car := PurrLowerVehicle.parts(lower, n, names[n.wheel.car])
				on_car.append_array(says.values.call(n))
				on_car.append(says.node_of.call(n))
				var wheel := ""
				if linked.has(n.path):
					wheel = "wheel_%d" % k
					names[n.path] = wheel
				_spawned(out, says, n, ["%sSpawn(%s); // %s" % ["" if wheel == "" else "var %s = " % wheel, ", ".join(on_car), n.path]], false)
			continue
		var flat: bool = n.get("flat", false)
		var at: String = lower._float2(n.position) if flat else lower._float3(n.position)
		var turn: String = lower._float(n.angle) if flat else lower._quat(n.rotation)
		var up: String = names.get(n.get("parent", ""), "")
		var parts: Array = lower._place(n, at, turn, up != "")
		if parts.is_empty():
			continue
		# Under a plain node, where code asks for its place on that: it's put on what the match has above it as that has it
		var over_it: Dictionary = by.get(n.get("parent", ""), {})
		var put := _from(n, over_it) if not over_it.is_empty() else n
		var plain := PurrLowerPlain.component(lower, n, over_it, put)
		if plain != "":
			put = put.merged({"on_plain": true}, true)
			parts = _placed(lower, put, put) + [plain]
		var has_body: bool = not n.get("body", {}).is_empty()
		var goes: bool = has_body and n.get("carried", "") != ""
		by[n.path] = n
		# Its height maps, a body each, which go with this one where it goes anywhere
		var takes: bool = (goes or n.has("moved") or has_body and turned.has(n.path) and linked.has(n.path)) and _has_heights(n)
		var apart: bool = not takes and n.get("leaves", false) and _has_heights(n)   # ...or only leave with it
		var with_it := carried if takes else loose
		if not flat:
			var heights: PackedStringArray = lower._height_fields(n, takes, "heights_%d" % k if takes or apart else "")
			for i in heights.size() if takes or apart else 0:
				with_it.append(["heights_%d_%d" % [k, i], n.path])
			out.append_array(heights)
		# A body a node is nested under has a Transform too, for it to be under, and one with a NavMesh, which is where that has
		# it: where the body is after each step (Godot_FollowBody). So has one that goes with the node it's under itself (PurrLowerCarried), which says where
		if has_body and (goes or takes or above.has(n.path) or _walked(lower, n) != ""):
			parts.insert(1, lower._carried_at(n, at, turn))
			lower._carries = lower._carries or not goes
		if goes:
			_goes(lower, n, parts)
		lower.carried = lower.carried or goes or takes
		_beside(lower, says, n, names, parts, true)
		var on_bone: bool = n.has("bone") and names.has(n.bone.animator)   # (above it in the scene, so spawned before)
		var shown_by: String = says.node_of.call(n)
		if shown_by != "":
			parts.append(shown_by)
		if turned.has(n.path):
			parts.append_array(PurrLowerOff.components(n, turned[n.path], shown_by.begins_with("GodotSource")))
		var beside: Array = lower._parts(n)
		var shaped := PurrLowerShape.any(n)
		var name := ""
		if has_body and (not beside.is_empty() or shaped or joined.has(n.path) or goes or takes):
			name = "body_%d" % k
		elif above.has(n.path) or up != "" or linked.has(n.path) or ties.has(n.path):
			name = "node_%d" % k
		if name != "":
			names[n.path] = name
			if has_body:
				bodies[n.path] = {"name": name, "node": n}
		var its := [_spawn(name, parts, n.path)]
		for part: Array in beside.map(func(its: Array) -> Array: return PurrBuildTiles.of(its, name)):
			its.append("Spawn(%s.Part { of = %s }, %s);" % ["Box2D" if flat else "Box3D", name, ", ".join(part + PurrLowerCarried.sized(lower, n, name))])
		for shape: Dictionary in PurrLowerShape.made(lower, n, name, names, says.shape_of, name + "_shape_"):
			its.append(_spawn(shape.name, shape.parts, shape.note))
		var by_shapes := PurrLowerShape.moves_by(n, names)
		if by_shapes != "":
			its.append("%s.Add(%s);" % [name, by_shapes])
		for field: Array in n.get("linked_fields", []) if takes or apart else []:
			with_it.append([names[PurrLowerShape.path_of(n, field[0])], n.path])
		# One that nothing else needs, and that needs nothing else
		_spawned(out, says, n, its, up == "" and not n.has("region") and not goes and not on_bone and not above.has(n.path) and not joined.has(n.path) and not linked.has(n.path) and not ties.has(n.path) and
			not shaped and not _has_heights(n))
		if n.get("region", {}).has("loses"):   # (the packages have what does so where a game's own Purr names it)
			out.append("// Freed with what it's under, its ground is closed by Navigation.SetLayers")
		if not has_body and up != "":   # (a body is where it is in the world)
			out.append("%s.SetParent(%s%s); // where it is, under %s" % [name, up, ", false" if plain != "" else "", n.parent])
		if goes:
			carried.append([name, n.carried])
		elif PurrLowerCarried.leaves_with(placed, n) != "":
			loose.append([name, PurrLowerCarried.leaves_with(placed, n)])
	for its: Array in carried:   # Once all are there: a C# game's scenery is spawned before what carries it
		if names.has(its[1]):
			out.append("%s.SetParent(%s); // it goes with %s" % [its[0], names[its[1]], its[1]])
	for n: Dictionary in nodes:
		if not n.has("joint") and names.has(n.path):
			out.append_array(says.links.call(n, names))
	for its: Array in lower.curves.by_others(lower, nodes, names):
		out.append("%s.Add(%s);" % its)
	for path: String in turned:
		if names.has(path):
			out.append_array(PurrLowerOff.links(names[path], turned[path], PurrLowerCarried.up(by[path]), names))
	for k in nodes.size():
		if not nodes[k].has("joint"):
			continue
		var over: String = names.get(_goes_with(nodes[k], ours), "")
		var up := _above(nodes[k], ours)
		var leaves: bool = placed.get(up, {}).get("leaves", false) and names.has(up)
		for one: Dictionary in says.joint.call(nodes[k], bodies, "world_%d" % k):
			var goes: bool = one.name == "" and over != ""
			var name: String = "joint_%d" % k if one.name == "" and (goes or leaves) else one.name
			out.append(_spawn(name, one.parts, one.note))
			if goes:
				out.append("%s.SetParent(%s, false); // it goes with the node it's under" % [name, over])
			elif leaves:
				loose.append([name, up])
	var takes_along := {}
	for its: Array in loose:   # (packages/godot/scenes.purr)
		if names.has(its[1]):
			if not takes_along.has(its[1]):
				takes_along[its[1]] = true
				out.append("%s.Add(Godot.TakesAlong { });" % names[its[1]])
			out.append("%s.Add(Godot.GoesWith { node = %s }); // it leaves with %s" % [its[0], names[its[1]], its[1]])
	return out


# Whether a body has height maps, each a body of its own in the match
static func _has_heights(n: Dictionary) -> bool:
	return n.get("body", {}).get("shapes", []).any(func(s: Dictionary) -> bool: return s.kind == "HeightField")


# The paths of all a joint may go with: none in a sharded match, where the joint would be on the server that has the node, and
# its bodies may be on another
static func _ours(lower: RefCounted, nodes: Array) -> Dictionary:
	var ours := {}
	for n: Dictionary in nodes:
		if not lower.sharded and not n.has("joint") and not n.has("wheel"):
			ours[n.path] = true
	return ours


# The node a joint goes with when code frees that, as in Godot: the nearest above it in the scene of those in `ours`. "" for
# none, for the root of a scene code makes, which takes all along, and for a body it joins, without which it holds nothing
static func _goes_with(j: Dictionary, ours: Dictionary) -> String:
	var at := _above(j, ours)
	return "" if at in [j.joint.a, j.joint.b] else at


# The nearest node above a joint in the scene of those in `ours`, "" for none
static func _above(j: Dictionary, ours: Dictionary) -> String:
	var at: String = j.path
	while at != ".":
		at = at.get_base_dir() if at.contains("/") else "."
		if ours.has(at):
			return at
	return ""


## The scene at `path` that simulated code spawns, as the prefab `called`: its root with `root.parts`, `root.node` as described,
## its place left out, which is the spawn's to say, and under it what `nodes` has, each from the root (PurrBuild.from_root).
## Every node is an entity of the text by a name of its own, so what's in its fields is said there. A node is under what it is
## in the scene, and so is a joint, for it to go with that. A body, with its wheels and further shapes, is loose: it stands in
## the world, where the root has it (packages/godot/scenes.purr). `says`: as in lines
static func tree(lower: RefCounted, called: String, path: String, nodes: Array, says: Dictionary, root: Dictionary) -> PackedStringArray:
	const ROOT := "this.root"
	var turned: Dictionary = PurrLowerOff.placed(nodes, true) if lower.turns else {}
	var top := {"name": called, "parts": root.parts.duplicate(), "note": path, "under": [], "node": root.node}
	var there := {".": top}   # path: {name, parts, note, loose, under: [the same of what's under it], node, from}
	var names := {".": ROOT}   # path: what the text names it by
	var bodies := {}   # path: {name, node}, for the joints
	var by := {".": root.node.merged(_nowhere(root.node), true)}
	var root_body: bool = not root.node.get("body", {}).is_empty()
	# What's loose is as far from the root as the scene's scale has it, which is the root's Transform's by the match, and code's
	# to change; a body's own is the scene's for good
	var scale: Variant = root.node.scale if not root_body else Vector2.ONE if root.node.get("flat", false) else Vector3.ONE
	if root_body:
		bodies["."] = {"name": ROOT, "node": by["."]}
	var each := []
	for k in nodes.size():
		var n: Dictionary = nodes[k]
		if n.has("joint") or not says.held.call(n):
			continue
		var has_body: bool = not n.get("body", {}).is_empty()
		var goes: bool = has_body and n.get("carried", "") != ""
		var one := {"name": "part_%d" % k, "parts": [], "note": n.path, "loose": n.has("wheel") or has_body and not goes, "under": [], "node": n, "from": n}
		var up: String = n.wheel.car if n.has("wheel") else PurrLowerCarried.up(n)
		if not n.has("wheel"):
			if not one.loose:   # put from what it's under, wherever code puts the root
				one.from = _from(n, by.get(up, by["."]))
			var put: Dictionary = n.merged(_nowhere(n), true) if goes else one.from   # (one that goes with a node is where its Transform is)
			if one.loose:
				put = _at_scale(put, scale)
			var plain := PurrLowerPlain.component(lower, n, by.get(up, by["."]), put)
			if plain != "":
				put = put.merged({"on_plain": true}, true)
			one.parts = _placed(lower, put, put)
			if one.parts.is_empty():
				continue
			if plain != "":
				one.parts.append(plain)
			by[n.path] = n
		elif not there.has(up):
			continue
		if not there.has(up):
			up = "."
		names[n.path] = _within(names, up) + one.name
		if has_body:
			bodies[n.path] = {"name": names[n.path], "node": n}
		there[up].under.append(one)
		there[n.path] = one
		each.append(one)
	_more(lower, says, top, names, ROOT)
	if root_body and (root.get("walked", false) or top.under.any(func(one: Dictionary) -> bool: return not one.get("loose", true))):
		_stands(lower, top, by["."], scale)
	for one: Dictionary in each:
		var n: Dictionary = one.node
		var parts: Array = one.parts
		if n.has("wheel"):
			parts.append_array(PurrLowerVehicle.parts(lower, n, names[n.wheel.car]) + says.values.call(n) + [_held_by(says.node_of.call(n), ROOT)])
			continue
		var has_body: bool = not n.get("body", {}).is_empty()
		if has_body and not one.loose:
			parts.insert(1, _transform(lower, one.from))
			_goes(lower, n, parts)
			lower.carried = true
		elif has_body and (_walked(lower, n) != "" or one.under.any(func(o: Dictionary) -> bool: return not o.loose)):
			_stands(lower, one, n, scale)
		_beside(lower, says, n, names, parts)
		# What it goes with where it isn't under that in the match: the root, or in a game whose code frees that or gives
		# nodes other parents the one it's under here
		var holder := ""
		if one.loose:
			var over: String = n.get("above", "")
			holder = names.get(over, ROOT) if lower.moves.gives or by.get(over, {}).get("leaves", false) else ROOT
		var shown_by := _held_by(says.node_of.call(n), holder)
		parts.append(shown_by)
		if turned.has(n.path):
			var its: Dictionary = turned[n.path]
			parts.append_array(PurrLowerOff.components(n, its, not lower._still(n)))
			var parent := PurrLowerCarried.up(n)
			if its.under != "" and its.under != ("." if parent == "" and not has_body else parent) and names.has(its.under):
				parts.append("Godot.ProcessUnder { above = %s }" % names[its.under])
		if has_body:
			_more(lower, says, one, names, names[n.path] if one.loose and holder != ROOT else ROOT)   # (what its shapes past the first of a kind go with)
	for its: Array in lower.curves.by_others(lower, [by["."]] + nodes, names):
		_entity(top, its[0].trim_prefix(ROOT)).append(its[1])
	var held := []   # what goes where the root is put after the spawn, its bodies and then its joints: [its name, its parts]
	for its: String in bodies:
		held.append([bodies[its].name, there[its].parts])
	for n: Dictionary in [root.node] + nodes:
		if not n.has("joint") and there.has(n.path):
			for given: Array in says.links.call(n, names):
				_give(there[n.path].parts, given[0], given[1])
	var ours := _ours(lower, nodes)
	for k in nodes.size():
		if nodes[k].has("joint"):
			nodes[k].joint["root_scale"] = scale
			var over := _goes_with(nodes[k], ours)
			for one: Dictionary in says.joint.call(nodes[k], bodies, "world_%d" % k):
				var its := {"name": one.name, "parts": one.parts, "note": one.note, "loose": true, "under": []}
				if one.name == "":
					its.name = "joint_%d" % k
					its.loose = not there.has(over)
				var up: String = "." if its.loose else over
				its.parts.append(_held_by(says.shape_of.call(""), ROOT if its.loose else ""))
				if one.name == "":
					its.parts.append("Godot.PartJoint")
				there[up].under.append(its)
				held.append([_within(names, up) + its.name, its.parts])
	if not root_body and not held.is_empty():
		top.parts.append("Godot.HoldsBodies { first = %s }" % held[0][0])
		for i in held.size() - 1:
			held[i][1].append("Godot.HeldBody { next = %s }" % held[i + 1][0])
	var taken := {ROOT: []}   # a holder's name: the names of all that go with it, in the tree's order
	_taken(top, "", taken)
	var further := []
	for its: String in there:
		if its != "." and taken.has(names[its]):
			there[its].parts.append("Godot.TakesParts { parts = [%s] }" % ", ".join(taken[names[its]]))
			further.append_array(taken[names[its]])
	if not taken[ROOT].is_empty() or not further.is_empty():
		top.parts.append("Godot.TakesParts { parts = [%s]%s }" % [", ".join(taken[ROOT]), "" if further.is_empty() else ", further = [%s]" % ", ".join(further)])
	return _written(top, "prefab " + called, "")


# The parts of the entity of a prefab's text that is named `part_1.shape_0` from its root: "" for the root's own
static func _entity(one: Dictionary, name: String) -> Array:
	for its in name.split(".", false):
		one = one.under[one.under.find_custom(func(under: Dictionary) -> bool: return under.name == its)]
	return one.parts


# A node described from the scene's root, as far from it as it is where the root has no scale
static func _at_scale(n: Dictionary, scale: Variant) -> Dictionary:
	return n if scale == scale / scale else n.merged({"position": n.position / scale}, true)


# What a node has beside its place, its classes' components first
static func _beside(lower: RefCounted, says: Dictionary, n: Dictionary, names: Dictionary, parts: Array, placed := false) -> void:
	parts.append_array(says.values.call(n))
	for said: String in [lower.curves.component(lower, n, names, n.path) if PurrLowerCurves.by_itself(n) else "", _walked(lower, n), lower.navigation.agent(n)]:
		if said != "":
			parts.append(said)
	parts.append_array(owner(lower, n, names, placed))
	parts.append_array(lower.tiles.components(lower, n))
	if n.has("spawner"):
		parts.append(PurrLowerSpawner.component(lower, n.spawner))
	if n.has("ray"):
		parts.append(PurrLowerRay.component(lower, n.ray, names))
	if n.has("obstacle"):
		parts.append(PurrLowerObstacle.component(lower, n.obstacle))
	if n.has("link"):
		parts.append(PurrLowerObstacle.link(lower, n.link))
	if n.has("region"):
		var on: String = n.region.get("on", n.path)
		parts.append(PurrLowerObstacle.region(lower.navigation.numbered(n.region), "" if on == n.path else names[on] if on != "" else "this"))
	if n.has("bone") and names.has(n.bone.animator):
		parts.append("Animator.OnBone { animated = %s, %s }" % [names[n.bone.animator], n.bone.on])
	if n.has("posed") and names.has(n.posed.animator) and names.has(n.posed.above):
		parts.append("Animator.Posed { animated = %s, above = %s, %s }" % [names[n.posed.animator], names[n.posed.above], n.posed.on])
		if n.posed.kept != "":
			parts.append("Animator.Kept { %s }" % n.posed.kept)


## The root of the scene each node was placed in (Godot's `owner`), in a game that adds nodes to one or beside one: what has none
## here is added at the top of its scene. `placed`: the scene is one the match changes to, not one that code makes
static func owner(lower: RefCounted, n: Dictionary, names: Dictionary, placed := false) -> Array:
	if not lower.asks_owner or n.get("class", "") == "" and n.get("components", []).is_empty():
		return []
	var its := PackedStringArray()
	if names.has(n.get("owner", "")):
		its.append("root = " + names[n.owner])
	var parts: bool = n.get("owns", false) and not n.get("components", []).is_empty()
	if parts:
		its.append("parts = true")
	if placed and lower.keeps_beside_owner:
		if n.get("owner", "") == ".":
			its.append("placed = true")
		elif parts and n.path == ".":
			its.append("partsPlaced = true")
	return [] if its.is_empty() else ["Godot.SceneOwner { %s }" % ", ".join(its)]


# The NavMesh of a node, "" for none
static func _walked(lower: RefCounted, n: Dictionary) -> String:
	return lower.navigation.component(n.get("navigation", ""))


# A body that goes with the node it's under (PurrLowerCarried): its Transform is its place, which its body goes to
static func _goes(lower: RefCounted, n: Dictionary, parts: Array) -> void:
	parts.append_array(["GodotCarried"] + PurrLowerCarried.sized(lower, n))
	var plays: Variant = n.get("animator_desc", n.get("animator"))
	if plays is Dictionary:
		plays["own_place"] = false


static func _spawn(name: String, parts: Array, note: String) -> String:
	return "%sSpawn(%s); // %s" % ["" if name == "" else "var %s = " % name, ", ".join(parts), note]


static func _spawned(out: PackedStringArray, says: Dictionary, n: Dictionary, its: Array, alone: bool) -> void:
	out.append_array(its)
	if says.has("done"):
		says.done.call(n, its, alone)


# ---------------------------------------------------------------------------
# A prefab's text

# What the text names an entity in the block of the one at `path` begins with
static func _within(names: Dictionary, path: String) -> String:
	return "" if path == "." else names[path] + "."


# No place of its own, over a node's
static func _nowhere(n: Dictionary) -> Dictionary:
	return {"position": Vector2.ZERO, "angle": 0.0} if n.get("flat", false) else {"position": Vector3.ZERO, "rotation": Quaternion.IDENTITY}


static func _placed(lower: RefCounted, n: Dictionary, at: Dictionary) -> Array:
	return lower._place(n, lower._float2(at.position), lower._float(at.angle)) if n.get("flat", false) else lower._place(n, lower._float3(at.position), lower._quat(at.rotation))


static func _transform(lower: RefCounted, n: Dictionary) -> String:
	return lower._carried_at(n, lower._float2(n.position), lower._float(n.angle)) if n.get("flat", false) else lower._carried_at(n, lower._float3(n.position), lower._quat(n.rotation))


# A body that something is under, or with a NavMesh: its Transform is where the body is, from its spawn on (Godot.BodyStands)
# and after each step (Godot_FollowBody)
static func _stands(lower: RefCounted, one: Dictionary, n: Dictionary, scale: Variant) -> void:
	one.parts.insert(1, _transform(lower, _at_scale(n, scale)))
	var its: Variant = n.scale / scale
	one.parts.append("Godot.BodyStands" if its == its / its else "Godot.BodyStands { scale = %s }" % (
		"float3(%s, %s, 1.0)" % [lower._float(its.x), lower._float(its.y)] if n.get("flat", false) else lower._float3(its)))
	lower._carries = true


# A body's shapes past its first of a kind, and those code can reach: entities in its block, which go with `of`
static func _more(lower: RefCounted, says: Dictionary, one: Dictionary, names: Dictionary, of: String) -> void:
	var n: Dictionary = one.node
	if n.get("body", {}).is_empty():
		return
	var its: String = names[n.path]
	var within := _within(names, n.path)
	var beside: Array = lower._parts(n)
	for i in beside.size():
		one.under.append({"name": "more_%d" % i, "parts": ["%s.Part { of = %s }" % ["Box2D" if n.get("flat", false) else "Box3D", its]] + PurrBuildTiles.of(beside[i], its)
			+ PurrLowerCarried.sized(lower, n, its) + [_held_by(says.shape_of.call(""), of)], "note": n.path, "loose": true, "under": []})
	for shape: Dictionary in PurrLowerShape.made(lower, n, its, names, func(path: String) -> String: return _held_by(says.shape_of.call(path), of), "shape_", within):
		one.under.append(shape.merged({"loose": true, "under": []}))
	var by_shapes := PurrLowerShape.moves_by(n, names)
	if by_shapes != "":
		one.parts.append(by_shapes)


# A Godot.ScenePart with what it goes with
static func _held_by(part: String, holder: String) -> String:
	return part.trim_suffix(" }") + ", holder = %s }" % holder if holder != "" and part.begins_with("Godot.ScenePart {") else part


# What is under `one` that goes with a holder, by that: its name, `within` being what those under it start with
static func _taken(one: Dictionary, within: String, taken: Dictionary) -> void:
	for under: Dictionary in one.under:
		for part: String in under.parts:
			if part.begins_with("Godot.ScenePart {") and part.contains(", holder = "):
				taken.get_or_add(part.get_slice(", holder = ", 1).trim_suffix(" }"), []).append(within + under.name)
		_taken(under, within + under.name + ".", taken)


# Says more fields of one of an entity's components
static func _give(parts: Array, component: String, fields: Array) -> void:
	for i in parts.size():
		if parts[i] == component or parts[i].begins_with(component + " {"):
			var had: String = parts[i].trim_prefix(component).strip_edges().trim_prefix("{").trim_suffix("}").strip_edges()
			var said := fields.map(func(field: Array) -> String: return "%s = %s" % [field[0], field[1]])
			parts[i] = "%s { %s }" % [component, ", ".join(([] if had == "" else [had]) + said)]
			return


static func _written(one: Dictionary, head: String, pad: String) -> PackedStringArray:
	var out := PackedStringArray(["%s%s // %s" % [pad, head, one.note], pad + "{"])
	for part: String in one.parts:
		out.append("%s    %s;" % [pad, part])
	for under: Dictionary in one.under:
		out.append_array(_written(under, ("loose entity " if under.loose else "entity ") + under.name, pad + "    "))
	out.append(pad + "}")
	return out


## The name of the prefab a scene is, by its file: letters and digits as they are, `/` as `__`, anything else by its code, and
## a `_` that could be read as one of those too, so that no two files have one name (Lowerer.Godot.Prefabs.cs has the same)
static func prefab_of(path: String) -> String:
	return name_of(path, "Scene_", ".tscn")


## The same of any file: a name that begins with `starts`, and leaves out the file's usual ending, `ends`
static func name_of(path: String, starts: String, ends: String) -> String:
	const PLAIN := "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
	const HEX := "0123456789abcdef"
	var its := path.trim_prefix("res://").trim_suffix(ends)
	var out := starts
	for i in its.length():
		var c := its[i]
		var between: bool = i > 0 and i + 1 < its.length() and its[i - 1] in PLAIN and its[i + 1] in PLAIN
		if c == "/":
			out += "__"
		elif c in PLAIN or c == "_" and between and not (its[i + 1] == "x" and i + 2 < its.length() and its[i + 2] in HEX):
			out += c
		else:
			out += "_x%x_" % c.unicode_at(0)
	return out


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


## What the main scene's fill says to the world: Godot's gravity (a Vector2's already in pixels), that a touch is a node's,
## once whatever CollisionShapes it has, as `body_entered` is, that a body is damped as the step starts, that two materials rub
## by the lower Friction and bounce by both together, in 3D how fast it may spin and must meet another to bounce, where the project
## says, and in 2D that a body keeps its speed whatever is done to it, and the world's speeds, Box2D's own a meter
static func world(lower: RefCounted, gravity: Variant, top_spin := -1.0) -> PackedStringArray:
	var flat := gravity is Vector2
	var mix := "Box2D.Mix" if flat else "Box3D.Mix"
	var out: PackedStringArray = ["physics.gravity = %s;" % (lower._float2(gravity) if flat else lower._float3(gravity)), "physics.touchesPerBody = true;",
		"physics.dampFirst = true;", "physics.frictionMix = %s.Minimum;" % mix, "physics.bounceMix = %s.Added;" % mix]
	if not flat:
		if top_spin >= 0.0:
			out.append("Box3D.SetSpinLimit(physics, %s);" % lower._float(top_spin))
		if not is_equal_approx(PurrBuild.bounce_speed_3d(), 1.0):
			out.append("physics.bounceSpeed = %s;" % lower._float(PurrBuild.bounce_speed_3d()))
		return out
	var meter: String = lower._float(lower.PIXELS_PER_METER)
	out.append_array(["physics.keepsSpeed = true;", "physics.contactSpeed = %s;" % lower._float(3.0 * lower.PIXELS_PER_METER), "physics.bounceSpeed = %s;" % meter, "physics.hitSpeed = %s;" % meter])
	return out


## What the scene at `path` has of its own to be walked, before anything of it is spawned: a node's code may ask as it spawns
static func walked(lower: RefCounted, path: String) -> PackedStringArray:
	var surfaces: String = lower.navigation.of_scene(path)
	return PackedStringArray([] if surfaces == "" else ["this.Add(%s); // its NavigationRegion3Ds" % surfaces])


## The scene simulated code changes to as number `k`, its file at `path`
static func level(k: int, path: String) -> String:
	return "[SceneNumber(%d, \"%s\", \"%s\")] scene GodotLevel%d { } // %s, which simulated code changes to\n\n%s" % [
		k, _text(key_of(path)), _text(path), k, path, numbered_level(k, path)]


## Which scene the number of its own entity stands for (stands_for)
static func numbered_level(k: int, path: String) -> String:
	return "[Numbered(\"GodotSource\", %d, \"%s\", \"%s\")]" % [-2 - k, _text(key_of(path)), _text(path)]


## ...and the head of its fill
static func level_fill(k: int, reaches := false) -> String:
	return "event(EarlySpawned) FillGodotLevel%d(with GodotLevel%d%s)" % [k, k, ", mut %s reached" % PurrLowerNode.REACHED if reaches else ""]


static func _text(said: String) -> String:
	return said.c_escape()


## What a scene file keeps while other scenes come and go, and while it is moved: its UID, or its path where it has none
static func key_of(path: String) -> String:
	if path.begins_with("uid://"):
		return path
	var id := ResourceLoader.get_resource_uid(path)
	if id == ResourceUID.INVALID_ID and path.ends_with(".tscn"):   # Godot knows those the editor saw last: one moved since says it itself
		var head := FileAccess.open(path, FileAccess.READ)
		var said := head.get_line().get_slice(" uid=\"", 1) if head else ""
		id = ResourceUID.text_to_id(said.get_slice("\"", 0)) if said.begins_with("uid://") else ResourceUID.INVALID_ID
		if ResourceUID.has_id(id) and FileAccess.file_exists(ResourceUID.get_id_path(id)):   # a copy of the one that has it
			id = ResourceUID.INVALID_ID
	return ResourceUID.id_to_text(id) if id != ResourceUID.INVALID_ID else path


## Which scene code made is number `i` (GodotScene), and the nodes under its root in the order of their numbers (Godot.ScenePart):
## a match saved in a build with one scene more or less finds each by these (purrc's numberings.c)
static func numbered_scene(i: int, path: String, parts: Array) -> String:
	var its := PackedStringArray([_text(key_of(path)), _text(path)])
	for part: Dictionary in parts:
		its.append_array([_text(part.path), _text(part.path)])
	return "[Numbered(\"GodotScene\", %d, \"%s\")]" % [i, "\", \"".join(its)]


## Which node of a scene is number `id` (GodotSource): the one at `path` in the main scene, or in the level whose file is at
## `level`. The number is made of both paths, and a level's file can be moved: its own key says which it is
static func numbered_node(id: int, path: String, level := "") -> String:
	var key := path if level == "" else "%s::%s" % [key_of(level), path]
	return "[Numbered(\"GodotSource\", %d, \"%s\", \"%s\")]" % [id, _text(key), _text(path if level == "" else "%s::%s" % [level, path])]


## The components that say which node an entity stands for. A node's number is its path's, and a scene's its place among the
## build's: a scene that's gone from a later build is none, -1
const SOURCE := "component GodotSource { [Number(\"GodotSource\", -1)] int node = -1; }"
const SCENE := "component GodotScene { [Number(\"GodotScene\")] int scene = -1; }"


## The mark of the scene's own entity, whose number says which it is: the runner shows the scene it stands for
static func stands_for(k: int) -> String:
	return "this.Add(GodotSource { node = %d }); // the runner shows the scene this stands for" % (-2 - k)
