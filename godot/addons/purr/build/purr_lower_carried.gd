## A static body, a moving platform (AnimatableBody3D, AnimatableBody2D) or an area under a node that moves, or that code
## frees, goes with it, as in Godot, where a node's place is its parent's too: in the match a body's place is the world's, so
## before each step it's put where the node above it has it (GodotCarried). For a GDScript game's scenes (PurrLower) and a C# game's
## (PurrBuildCSharp), in 3D and 2D. A RigidBody and a CharacterBody go their own way. `lower` is a PurrLower, not named, as
## a cycle of names leaks the scripts at exit.
@tool
class_name PurrLowerCarried
extends RefCounted

const KINDS := ["Static", "Kinematic", "Area"]


## The path of the node that carries a body as it moves: the nearest above it that the match has a place of, a simulated
## script's, one a field is set to or a physics body. "" for none, or where Godot's own chain of places is broken between
## them (Top Level, or a plain Node). `simulated` and `pointed`: as PurrBuild has them
static func above(root: Node, node: Node, simulated: Dictionary, body: Dictionary, pointed := {}) -> String:
	if not body.get("type", "") in KINDS or node is RigidBody3D or node is RigidBody2D:   # (a frozen one is code's to let go)
		return ""
	return holder(root, node, simulated, pointed)


## The same of any node. `scenery`: whether a static body that no field is set to, which nothing moves but what it's under
## itself, is one
static func holder(root: Node, node: Node, simulated: Dictionary, pointed: Dictionary, scenery := true) -> String:
	var at := node
	while at != root and not at.get("top_level"):
		at = at.get_parent()
		if not (at is Node3D or at is Node2D):
			return ""
		var fixed := not scenery and (at is StaticBody3D or at is StaticBody2D) and not (at is AnimatableBody3D or at is AnimatableBody2D)
		if (at is PhysicsBody3D or at is PhysicsBody2D) and not fixed or pointed.has(at) or _simulated(at, simulated, true):
			return str(root.get_path_to(at))
		if _has_component(at, simulated):
			return str(root.get_path_to(at))
	return ""


const HAS_COMPONENT := &"purr_has_component"


# Whether a SimulatedComponent is right under a node. Every body under it asks, so it's looked for once and kept on the
# node, which the build made to read its scene and frees after: with a thousand walls under one node, looking through all
# of them for each froze the editor for seconds as a simulated script was saved
static func _has_component(node: Node, simulated: Dictionary) -> bool:
	if not node.has_meta(HAS_COMPONENT):
		node.set_meta(HAS_COMPONENT, node.get_children().any(func(c: Node) -> bool: return _simulated(c, simulated, "component")))
	return node.get_meta(HAS_COMPONENT)


static func _simulated(node: Node, simulated: Dictionary, kind: Variant) -> bool:
	var s := node.get_script() as Script
	var has: Variant = simulated.get(s.resource_path) if s != null else null
	return typeof(has) == typeof(kind) and has == kind


## How a body is made larger, where code sets the `scale` of one, which isn't its to set. `base`: its script's
static func scaled_how(base: String) -> String:
	if base.contains("Animatable") or base.contains("Area"):
		return " To resize it, put it under a SimulatedIdentity and scale that: the body goes with it."
	return " To resize it, give it a collision shape of each size, and set `disabled` on all but the one it has now."


## What a game's own code moves or takes away, read from the Purr it became: {names: the classes whose code changes the place of
## their own node, moved: which others some code changes the place of (nobody), freed: which nodes some frees, their own too,
## gives: whether any puts a node there is under another, under: whether any puts a node under another, scales: whether any
## scales a node, itself: the classes whose code surely moves or frees their own, leaves: those whose code frees their own node or
## keeps it when the scene changes, keeps: whether any keeps another}. One the same code has just made is no other, in a variable
## or in a field: it's where it begins that is changed. `typed`: PurrLowerWho's
static func moves(code: String, typed := {}) -> Dictionary:
	var out := {"names": {}, "moved": nobody(), "freed": nobody(), "gives": false, "under": false, "scales": false, "itself": {}, "leaves": {}, "keeps": false}
	var given := RegEx.create_from_string("\\b(?:var )?([A-Za-z_][\\w.]*) = (Spawn\\(|GodotScenes\\.Spawn\\w+\\()?|\\bvar (\\w+)")
	var sites := RegEx.create_from_string("world\\.Edit<(?:Transform|(Box[23]D\\.Body))>\\(|Godot\\.(?:Set\\w*(?:Position|Rotation|Angle)Of\\w*|(Put(?:Under|Beside)))\\(world, |\\.(?:(SetParent)|(Destroy))\\(")
	var places := RegEx.create_from_string("\\bmut (?:Transform|Box[23]D\\.Body)\\b")
	var who := PurrLowerWho.new(code, typed)
	for piece: Array in who.pieces():
		who.enter(piece[0], piece[1][0])
		if places.search(piece[1][0]) != null:
			for name in who.own:
				out.names[name] = true
				out.itself[name] = true
		var made := {}   # the variables and fields of what it has made, and how far in the line is
		var began := []   # whom it has said the place of as those begin
		var put_own := false   # ...by putting it under another
		var waits := false   # whether it has waited since: what it made is a node like any other
		for i: int in piece[1].size():
			var line: String = piece[1][i]
			var deep := line.length() - line.lstrip(" \t").length()
			if i > 0:
				who.read(line, deep)
			for one: String in made.keys():   # A field may have an old one past the block that sets it, and past a call that changes it
				var its := one.get_slice(".", 0)
				if one.contains(".") and (deep < made[one] or line.contains(its + ",") or line.contains(its + ")")):
					made.erase(one)
			var keeps := line.contains("Godot.KeepParts(")
			out.keeps = out.keeps or keeps and not line.contains("Godot.KeepParts(this)")
			for name in who.own if keeps else PackedStringArray():
				out.leaves[name] = true
			for gets in given.search_all(line):
				if gets.get_string(2) != "" and (not gets.get_string(1).contains(".") or gets.get_start() == deep):
					made[gets.get_string(1)] = deep
				else:
					made.erase(gets.get_string(1) + gets.get_string(3))
			for at in sites.search_all(line):
				var frees := at.get_string(4) != ""
				var put := at.get_string(2) + at.get_string(3) != ""
				var one := PurrLowerWho.before(line, at.get_start()) if frees or at.get_string(3) != "" else PurrLowerWho.first(line, at.get_end())
				var its := who.who(one, at.get_string(1) != "")
				out.under = out.under or put
				if frees:
					_adds(out.freed, its)
					for name in who.own if who.is_own(one) else PackedStringArray():
						out.itself[name] = true
						out.leaves[name] = true
					continue
				if one.ends_with("__ent") and at.get_string(2) != "":   # (GDScript's, put under a node as it's made)
					continue
				if made.has(one) and not waits:
					began.append(its)
					put_own = put_own or put
				else:
					out.gives = out.gives or put
					if not one.ends_with("__ent") or at.get_string(3) == "":   # (GDScript's own)
						_adds(out.moved, its)
			if line.contains("await "):
				waits = true
				out.gives = out.gives or put_own
				for its: Dictionary in began:   # (the line before the wait may be in a loop, and come again after it)
					_adds(out.moved, its)
	out.scales = RegEx.create_from_string("\\.localScale(\\.\\w+)?\\s*[-+*/]?=[^=]|PlainParents\\.GodotPutScale\\(").search(code) != null
	return out


## Which nodes something is done to, none yet: {any: whether any at all may be one, body: whether any that has a body may, of: the
## classes of those that may, fields: the "<Class>.<field>" whose nodes may, paths: those in the scene that is settled}
static func nobody() -> Dictionary:
	return {"any": false, "body": false, "of": {}, "fields": {}, "paths": {}}


# ...and those PurrLowerWho.who says too
static func _adds(all: Dictionary, its: Dictionary) -> void:
	all.any = all.any or its.get("any", false)
	all.body = all.body or its.get("body", false)
	for one: String in its.get("of", []):
		all.of[one] = true
	for one: String in its.get("fields", []):
		all.fields[one] = true


# Whether a node may be one of them
static func _among(n: Dictionary, all: Dictionary, classes: Callable) -> bool:
	return all.any or all.body and not n.get("body", {}).is_empty() or all.paths.has(n.path) \
		or not all.of.is_empty() and classes.call(n).any(func(c: String) -> bool: return all.of.has(c))


## Leaves `carried` on those of a scene's nodes alone that go with a node that moves, `grows` with it where code scales any,
## marks `moved` the static bodies code moves by a field, `goes` the nodes that may move in the match or leave it, `stands` those
## of them that code may only free, `leaves` those code may free or keep when the scene changes, by themselves or with what they're under,
## and `rigid` the 2D bodies on an animator's bone that none moves on it. `moves`: as above. `root`: a made scene's, {} for one the match opens. `classes(n)`: the names of
## a node's components of the game's own; `links(n)`: the paths of the nodes each
## of its fields is set to, by "<Class>.<field>". Returns what to warn of
static func settle(nodes: Array, root: Dictionary, moves: Dictionary, classes: Callable, links: Callable) -> PackedStringArray:
	var by := {}
	for n: Dictionary in nodes + ([root] if not root.is_empty() else []):
		if not n.has("joint") and not n.has("wheel"):
			by[n.path] = n
	moves = _here(by.values(), moves, links)
	var held: Dictionary = moves.held
	for n: Dictionary in by.values():
		if held.has(n.path) and n.get("body", {}).get("type", "") == "Static" and _among(n, moves.moved, classes):
			n["moved"] = true
	var still := []
	for n: Dictionary in by.values():
		if n.get("carried", "") != "" and not _goes(by, n.carried, root, moves, classes):
			still.append(n)
	for n: Dictionary in still:
		n.erase("carried")
	var kept := moves.merged({"freed": nobody()}, true)
	for n: Dictionary in by.values():
		if not _scenery(n) and _goes(by, n.path, root, moves, classes):
			n["goes"] = true
			if not _goes(by, n.path, root, kept, classes):
				n["stands"] = true
	for n: Dictionary in by.values():
		if _leaves(by, n.path, moves, classes):
			n["leaves"] = true
	for n: Dictionary in by.values():   # Nothing shows scenery, so what's under one is under what that is
		while _scenery(by.get(n.get("parent", ""), {})):
			n["parent"] = by[n.parent].get("above", "")
	for n: Dictionary in by.values():
		if moves.scales and n.get("carried", "") != "":
			n["grows"] = true
		if n.get("flat", false) and n.get("carried", "") != "" and classes.call(n).is_empty() and not (held.has(n.path) and _among(n, moves.moved, classes)):
			n["rigid"] = _on_rig(by, n.carried)
	return _apart(by, root)


## Where a plain Node breaks Godot's own chain of places between a node and the one it's under in the match, `up` ("": the
## scene's root): {by: that Node's path}, {} where none does. One with Top Level breaks it too, which PurrBuild says
## (_unplayed_top_level)
static func broken(root: Node, node: Node, up: String) -> Dictionary:
	var until := root if up == "" else root.get_node(up)
	var at := node
	while at != until:
		if at.get("top_level"):
			return {}
		at = at.get_parent()
		if at != until and not (at is Node3D or at is Node2D):
			return {"by": str(root.get_path_to(at))}
	return {}


## The paths of a scene's nodes that may leave the match with one above them, which some code may free; the rest as `settle` has it
static func freed(nodes: Array, moves: Dictionary, classes: Callable, links: Callable) -> Dictionary:
	var out := {}
	if moves.freed == nobody():
		return out
	moves = _here(nodes, moves, links)
	var by := {}
	for n: Dictionary in nodes:
		by[n.path] = n
	for n: Dictionary in nodes:
		var at := up(n)
		while by.has(at) and not out.has(n.path):
			if _among(by[at], moves.freed, classes):
				out[n.path] = true
			at = up(by[at])
	return out


# What code moves and frees, with the paths of whom that is of these nodes: `held` of any in a field
static func _here(nodes: Array, moves: Dictionary, links: Callable) -> Dictionary:
	var held := {}
	moves = moves.merged({"moved": moves.moved.merged({"paths": {}}, true), "freed": moves.freed.merged({"paths": {}}, true), "held": held}, true)
	for n: Dictionary in nodes:
		var its: Dictionary = links.call(n)
		for field: String in its:
			for path: String in its[field]:
				held[path] = true
				for all: Dictionary in [moves.moved, moves.freed]:
					if all.fields.has(field):
						all.paths[path] = true
	return moves


# What stays where it is in Godot as the node it's under goes, and goes along in the match: of a scene code makes everything
# does, as code says where its root is
static func _apart(by: Dictionary, root: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	for n: Dictionary in by.values():
		var its: Dictionary = n.get("apart", {})
		var over: String = n.get("parent", "")
		if its.is_empty() or (over == "" or not by.get(over, {}).get("goes", false)) and root.is_empty():
			continue
		var above := "the scene's root" if over in ["", "."] else over
		var said := "In Godot, what's under %s doesn't move with %s, as %s is a plain Node. In the match it does. Make %s a %s." % [
			its.by, above, its.by, its.by, "Node2D" if n.get("flat", false) else "Node3D"]
		if not out.has(said):
			out.append(said)
	return out


# Whether the node at a path is on a bone, or under one that is: what no code moves on it is drawn where Godot's own tree has
# it, on the pose this machine shows
static func _on_rig(by: Dictionary, path: String) -> bool:
	while by.has(path):
		if by[path].has("posed") or by[path].has("bone"):
			return true
		path = up(by[path])
	return false


# Whether a node is there in the match and nothing shows it (PurrLower._still)
static func _scenery(n: Dictionary) -> bool:
	return n.get("body", {}).get("type", "") == "Static" and n.get("class", "") == "" and n.get("components", []).is_empty() \
		and not n.has("moved") and not n.has("spawner")


# Whether the node at a path moves in the match, by itself or with one above it, or leaves it
static func _goes(by: Dictionary, path: String, root: Dictionary, moves: Dictionary, classes: Callable) -> bool:
	while by.has(path):
		var n: Dictionary = by[path]
		var type: String = n.get("body", {}).get("type", "")
		if n.has("moved") or n.has("posed") or n.has("bone") or not type in ["", "Static"] or _among(n, moves.freed, classes):
			return true
		if type == "" and (_among(n, moves.moved, classes) or n.get("animator_desc", n.get("animator", {})).get("apply_root_motion", false)):
			return true
		if moves.under and not root.is_empty() and path == root.path:
			return true
		if classes.call(n).any(func(c: String) -> bool: return moves.names.has(c) or moves.moved.of.has(c)):
			return true
		path = up(n)
	return false


# Whether code may free the node at a path, or keep it when the scene changes, or do so to one above it
static func _leaves(by: Dictionary, path: String, moves: Dictionary, classes: Callable) -> bool:
	if moves.keeps or moves.gives and not moves.leaves.is_empty():
		return by.has(path)
	while by.has(path):
		var n: Dictionary = by[path]
		if _among(n, moves.freed, classes) or classes.call(n).any(func(c: String) -> bool: return moves.leaves.has(c)):
			return true
		path = up(n) if up(n) != "" else n.get("above", "")
	return false


## The path of the node a body leaves the match with, and is kept with when the scene changes, as in Godot, where it's under
## that: in the match it stands in the world, under nothing. "" for one that's under it there too, and where no code frees or
## keeps what it's under. `by`: the scene's nodes by their paths, settled
static func leaves_with(by: Dictionary, n: Dictionary) -> String:
	var over: String = n.get("above", "") if not n.get("body", {}).is_empty() and up(n) == "" else ""
	return over if by.get(over, {}).get("leaves", false) else ""


## The path of what a node is under in the match, a body that's carried too
static func up(n: Dictionary) -> String:
	return n.get("carried", "") if n.get("carried", "") != "" else n.get("parent", "")


## Whether anything of these nodes is under the scene's root in the match
static func any_under_root(nodes: Array) -> bool:
	return nodes.any(func(n: Dictionary) -> bool: return up(n) == ".")


## What sizes a body's shapes by the scale it has as it grows, as components: none where it doesn't. `body`: the variable of
## the body, for a shape of its that is a Part
static func sized(lower: RefCounted, n: Dictionary, body := "") -> Array:
	if not n.has("grows"):
		return []
	var flat: bool = n.get("flat", false)
	return ["%s.FollowsScale { scale = %s%s }" % ["Box2D" if flat else "Box3D",
		"float3(%s, %s, 1.0)" % [lower._float(n.scale.x), lower._float(n.scale.y)] if flat else lower._float3(n.scale),
		"" if body == "" else ", of = " + body]]


## The Purr that takes them along, once in a game that has one. In the tick's order: code moves what it moves, what a body
## carries is put where that has the body, each carried one goes along, and then characters ride and the step runs
## `carries`: whether a body has something under it, or only nodes that are none do. `parted`: whether scenes code makes have
## nodes under their roots, whose bodies' `stepPosition` is where those had them from the spawn on (Godot.PartBody3D)
static func glue(flat: bool, carries: bool, parted: bool) -> String:
	var code := (GLUE_2D if flat else GLUE_3D).replace("\r", "")
	if parted:
		code = code.replace("body.id == 0 ?", "body.id == 0 && !world.Has<Godot.ScenePart>(this) ?")
	if carries:
		return code
	var from := code.find("// What carries them")
	return code.substr(0, from) + code.substr(code.find("}\n\n", from) + 3)


const GLUE_3D := """
// A static body, a platform or an area under a node that moves: before each step it goes where that node has it, and
// where its own code puts it, it goes on from there
component GodotCarried { float3 position; quaternion rotation = quaternion.identity; } // Where the node above last had it

event(EarlySpawned) Godot_CarriedFrom(mut GodotCarried carried, Box3D.Body body)
{
    carried.position = body.position;
    carried.rotation = body.rotation;
}

// What carries them, where this tick's code has it
[FixedStep, Stage(Box3D.PhysicsStages.Step, -3)]
system Godot_Carries(Box3D.Body body, mut Transform transform, without GodotCarried)
{
    transform.localPosition = body.position;
    transform.localRotation = body.rotation;
}

// The turn of a node placed by a matrix, a mirrored one's as Godot reads it
quaternion Godot_CarriedTurn(float4x4 at)
{
    float way = Math.Dot(Math.Cross(at.c0.xyz, at.c1.xyz), at.c2.xyz) < 0.0 ? -1.0 : 1.0;
    return quaternion.LookRotation(at.c2.xyz * way, at.c1.xyz * way);
}

// What its own code does this tick is from where it stood, whatever the node above does in it
[FixedStep, Stage(Box3D.PhysicsStages.Step, -2)]
system Godot_CarriedMoves(Box3D.Body body, mut Transform transform, GodotCarried carried, World world)
{
    var stood = body.id == 0 ? carried.position : body.stepPosition;
    var faced = body.id == 0 ? carried.rotation : body.stepRotation;
    if (body.position != stood) transform.position = world.LocalToWorld(this).c3.xyz + (body.position - stood);
    if (body.rotation.value != faced.value)
    {
        var above = world.ParentToWorld(this);
        transform.localRotation = Math.Inverse(Godot_CarriedTurn(above)) * (body.rotation * Math.Inverse(faced)) * Godot_CarriedTurn(world.LocalToWorld(this));
    }
}

// ...and then each goes where that has it: one under another that its own code moved is there in the same tick
[FixedStep, Stage(Box3D.PhysicsStages.Step, -2), After(Godot_CarriedMoves)]
system Godot_Carry(mut Box3D.Body body, with Transform, mut GodotCarried carried, World world)
{
    var at = world.LocalToWorld(this);
    quaternion turn = Godot_CarriedTurn(at);
    if (at.c3.xyz != carried.position)
    {
        carried.position = at.c3.xyz;
        body.position = at.c3.xyz;
    }
    if (turn.value != carried.rotation.value)
    {
        carried.rotation = turn;
        body.rotation = turn;
    }
}"""

const GLUE_2D := """
// A static body, a platform or an area under a node that moves: before each step it goes where that node has it, and
// where its own code puts it, it goes on from there
component GodotCarried { float2 position; float angle; } // Where the node above last had it

event(EarlySpawned) Godot_CarriedFrom(mut GodotCarried carried, Box2D.Body body)
{
    carried.position = body.position;
    carried.angle = body.angle;
}

// What carries them, where this tick's code has it
[FixedStep, Stage(Box2D.PhysicsStages.Step, -3)]
system Godot_Carries(Box2D.Body body, mut Transform transform, without GodotCarried)
{
    transform.localPosition = float3(body.position.x, body.position.y, 0.0);
    transform.localRotation = quaternion.AxisAngle(float3(0.0, 0.0, 1.0), body.angle);
}

// What its own code does this tick is from where it stood, whatever the node above does in it
[FixedStep, Stage(Box2D.PhysicsStages.Step, -2)]
system Godot_CarriedMoves(Box2D.Body body, mut Transform transform, GodotCarried carried, World world)
{
    var stood = body.id == 0 ? carried.position : body.stepPosition;
    var faced = body.id == 0 ? carried.angle : body.stepAngle;
    if (body.position != stood) transform.position = world.LocalToWorld(this).c3.xyz + float3(body.position.x - stood.x, body.position.y - stood.y, 0.0);
    if (body.angle != faced)
    {
        var above = world.ParentToWorld(this);
        float way = above.c0.x * above.c1.y < above.c0.y * above.c1.x ? -1.0 : 1.0; // Under a mirrored one it turns the other way
        transform.localRotation = quaternion.AxisAngle(float3(0.0, 0.0, 1.0), way * (body.angle - faced)) * transform.localRotation;
    }
}

// ...and then each goes where that has it: one under another that its own code moved is there in the same tick
[FixedStep, Stage(Box2D.PhysicsStages.Step, -2), After(Godot_CarriedMoves)]
system Godot_Carry(mut Box2D.Body body, with Transform, mut GodotCarried carried, World world)
{
    var at = world.LocalToWorld(this);
    float turn = Math.Atan2(at.c0.y, at.c0.x);
    if (at.c3.xy != carried.position)
    {
        carried.position = at.c3.xy;
        body.position = at.c3.xy;
    }
    if (turn != carried.angle)
    {
        carried.angle = turn;
        body.angle = turn;
    }
}"""
