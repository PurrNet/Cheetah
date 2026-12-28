## Nodes that simulated code turns off and on by Godot's own `process_mode`: `door.process_mode = Node.PROCESS_MODE_DISABLED`,
## `set_deferred("process_mode", ...)`, and `can_process()` read. A disabled node's ticks don't run, nor those of what is under
## it, and their bodies are out of the physics (Box3D.Off, Box2D.Off), till it's on again. A node saved Disabled, or under a
## node saved so that the match has nothing of, starts off.
## In a game that does none of that the Purr is what it was: what a line may need is a mark in the text till every line is
## read, and `resolve` writes them all or none. `ctx` is a PurrLowerCtx and `lower` a PurrLower, neither named, as a cycle of
## names leaks the scripts at exit
@tool
class_name PurrLowerOff
extends RefCounted

const MODES := {"PROCESS_MODE_INHERIT": 0, "PROCESS_MODE_PAUSABLE": 1, "PROCESS_MODE_WHEN_PAUSED": 2, "PROCESS_MODE_ALWAYS": 3,
	"PROCESS_MODE_DISABLED": 4}

## In a tick's parameters: it leaves out the nodes that are off
const AWAKE := "@@awake@@"


## After a line that puts a node under another: what it's under now says whether it's off
static func moved(node: String) -> String:
	return "@@moved:%s@@" % node


## `text` with its marks written, or taken out where no node of the game is ever disabled
static func resolve(lower: RefCounted, text: String) -> String:
	text = text.replace(", " + AWAKE, ", without GodotDisabled" if lower.turns else "")
	return RegEx.create_from_string("@@moved:(.*?)@@").sub(text, " Godot_Moved($1);" if lower.turns else "", true)


# ---------------------------------------------------------------------------
# What a line reads and sets

static func _is_const(e: Dictionary) -> bool:
	return e.k == "name" and MODES.has(e.id) or e.k == "attr" and e.obj.k == "name" and e.obj.id == "Node" and MODES.has(e.name)


## `Node.PROCESS_MODE_DISABLED` and `PROCESS_MODE_DISABLED`: [] for any other name
static func constant(ctx: RefCounted, e: Dictionary) -> Array:
	if not _is_const(e):
		return []
	var name: String = e.id if e.k == "name" else e.name
	if name == "PROCESS_MODE_WHEN_PAUSED":
		ctx.err(e, "PGD0131", "The match isn't paused by `get_tree().paused`, so `PROCESS_MODE_WHEN_PAUSED` has no meaning in it. Use `PROCESS_MODE_DISABLED` to turn a node off and `PROCESS_MODE_INHERIT` to turn it on.")
		return ["", ""]
	return [str(MODES[name]), "int"]


# Whether the match has a `process_mode` of a node of this type; what to write is said where it hasn't
static func _has(ctx: RefCounted, e: Dictionary, type: String) -> bool:
	var cls := type.trim_prefix("Entity:")
	if ctx.lower._classes.get(cls, {}).get("base", "") != "SimulatedComponent":
		return true
	ctx.err(e, "PGD0131", "%s extends SimulatedComponent, which runs with the node it is under and has no `process_mode` of its own in the match. Set it on that node." % cls)
	return false


## A node's `process_mode` as the match has it, `o` the node as [text, type]
static func read(ctx: RefCounted, e: Dictionary, o: Array, target := false) -> Array:
	if not _has(ctx, e, o[1]):
		return ["", ""]
	if target:
		ctx.err(e, "PGD0131", "Set `process_mode` on a line of its own: `node.process_mode = Node.PROCESS_MODE_DISABLED`.")
		return ["", ""]
	ctx.lower.turns = true
	ctx.needs.world = maxi(ctx.needs.world, 1)
	return ["world.Get<GodotProcess>(%s).process_mode" % o[0], "int"]


## A node's `can_process()`: whether it's on, itself and what it's under. [] for any other method
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if name != "can_process":
		return []
	if not _has(ctx, e, o[1]):
		return ["", ""]
	if not e.args.is_empty():
		ctx.err(e, "PGD0131", "`can_process()` takes no arguments.")
		return ["", ""]
	ctx.lower.turns = true
	ctx.needs.world = maxi(ctx.needs.world, 1)
	return ["!world.Has<GodotDisabled>(%s)" % o[0], "bool"]


## `node.process_mode = Node.PROCESS_MODE_DISABLED`: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var own: bool = t.k == "name" and t.id == "process_mode" and not ctx.locals.has(t.id) and not ctx.info.is_empty()
	if not own and not (t.k == "attr" and t.name == "process_mode"):
		return false
	if not own and t.obj.k == "name" and ctx._spawns.has(t.obj.id):
		return false   # one it is making (made)
	var of: Array = _own(ctx) if own else ctx.expr(t.obj)
	if of[0] == "" or not str(of[1]).begins_with("Entity"):
		return of[0] == ""
	if s.op != "=":
		ctx.err(s, "PGD0131", "Set `process_mode` whole: `process_mode = Node.PROCESS_MODE_DISABLED`.")
		return true
	_put(ctx, t, of, s.value, pad, s.line, out)
	return true


## `node.set_deferred("process_mode", Node.PROCESS_MODE_DISABLED)`, the same as the assignment: a node's ticks and its body
## go off once the tick's code has run, either way
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or e.args.size() != 2 or e.args[0].k != "str" or e.args[0].text != "process_mode":
		return false
	var own: bool = e.callee.k == "name" and e.callee.id == "set_deferred" and not ctx.info.is_empty()
	if not own and not (e.callee.k == "attr" and e.callee.name == "set_deferred"):
		return false
	var of: Array = _own(ctx) if own else ctx.expr(e.callee.obj)
	if of[0] != "" and str(of[1]).begins_with("Entity"):
		_put(ctx, e, of, e.args[1], pad, s.line, out)
	return true


static func _own(ctx: RefCounted) -> Array:
	return [ctx.me(), "Entity:" + ctx.info.get("name", "")]


static func _put(ctx: RefCounted, at: Dictionary, of: Array, value: Dictionary, pad: String, line: int, out: Array) -> void:
	if not _has(ctx, at, of[1]):
		return
	var v := _mode(ctx, value)
	if v == "":
		return
	ctx.needs.world = 2
	out.append({"text": "%sGodot_SetProcessMode(world, %s, %s);" % [pad, of[0], v], "line": line})


static func _mode(ctx: RefCounted, value: Dictionary) -> String:
	var v: Array = ctx.expr(value)
	if v[0] == "":
		return ""
	if v[1] != "int":
		ctx.err(value, "PGD0131", "`process_mode` is one of Node's: `Node.PROCESS_MODE_DISABLED` turns the node off, `Node.PROCESS_MODE_INHERIT` on.")
		return ""
	ctx.lower.turns = true
	return v[0]


## `made.process_mode = ...` of a node code instantiated and hasn't added yet, `sp` what is known of it: kept till it is
static func made(ctx: RefCounted, s: Dictionary, sp: Dictionary, pad: String, out: Array) -> void:
	if s.op != "=":
		ctx.err(s, "PGD0131", "Set `process_mode` whole: `process_mode = Node.PROCESS_MODE_DISABLED`.")
		return
	var v := _mode(ctx, s.value)
	if v != "":
		out.append({"text": "%s%s = %s;" % [pad, sp.mode, v], "line": s.line})


# ---------------------------------------------------------------------------
# A scene's nodes

## What the build says of a node for this: {mode (its own as saved), above ([[path, mode], ...], of each node above it to the
## scene's root, the nearest first), stays (whether its body is there while it's disabled, by its Disable Mode)}
static func describe(root: Node, node: Node) -> Dictionary:
	var above := []
	var at := node
	while at != root:
		at = at.get_parent()
		above.append([str(root.get_path_to(at)), at.process_mode])
	var stays := false
	if node is CollisionObject3D:
		stays = node.disable_mode != CollisionObject3D.DISABLE_MODE_REMOVE
	elif node is CollisionObject2D:
		stays = node.disable_mode != CollisionObject2D.DISABLE_MODE_REMOVE
	return {"mode": node.process_mode, "above": above, "stays": stays}


## Whether any of a scene's nodes the match has starts off: saved Disabled, or under a node that is
static func any(nodes: Array) -> bool:
	return nodes.any(func(n: Dictionary) -> bool:
		var its: Dictionary = n.get("off", {})
		return its.get("mode", 0) == Node.PROCESS_MODE_DISABLED \
			or its.get("above", []).any(func(a: Array) -> bool: return a[1] == Node.PROCESS_MODE_DISABLED))


## What each of a scene's nodes, by its path, is under for this: {mode, between (that of the nearest node above it the match has
## nothing of, before the first it has), under (that one's path, "" for none)}
static func placed(nodes: Array, under: bool) -> Dictionary:
	var there := {}
	for n: Dictionary in nodes:
		if n.has("off") and not n.has("joint") and not n.has("wheel"):
			there[n.path] = true
	if under:
		there["."] = true
	var out := {}
	for n: Dictionary in nodes:
		if not there.has(n.path) or n.path == ".":
			continue
		var its := {"mode": n.off.mode, "between": 0, "under": ""}
		for a: Array in n.off.above:
			if there.has(a[0]):
				its.under = a[0]
				break
			if its.between == 0:
				its.between = a[1]
		out[n.path] = its
	return out


## The components a node starts with: its mode where the runner shows it or it has one, that of what it's under, and whether its
## body stays
static func components(n: Dictionary, its: Dictionary, shown: bool) -> Array:
	var out := []
	if shown or its.mode != 0:
		out.append(process(its.mode))
	if its.between != 0:
		out.append("GodotBetween { mode = %d }" % its.between)
	if n.get("off", {}).get("stays", false):
		out.append("GodotStays")
	return out


static func process(mode: int) -> String:
	return "GodotProcess { process_mode = %d }" % mode if mode != 0 else "GodotProcess"


## Its lines once every node is there: what it's under where the match doesn't have it so already (`parent`: what it has), and
## that it's to be worked out where it may start off
static func links(name: String, its: Dictionary, parent: String, names: Dictionary) -> Array:
	var out := []
	if its.under != "" and its.under != parent and names.has(its.under):
		out.append("%s.Add(GodotUnder { above = %s });" % [name, names[its.under]])
	if its.mode != 0 or its.between != 0:
		out.append("%s.Send(GodotSettle { of = %s });" % [name, name])
	return out


# ---------------------------------------------------------------------------

## The Purr that turns them, once in a game that has any. `body`: the game's bodies' package, "" for a game with none.
## `made`: whether a scene code makes has a root saved with a mode of its own. `rays`: whether a scene has a RayCast code asks
static func glue(body: String, made: bool, rays: bool) -> String:
	var code := GLUE.replace("\r", "")
	var off := ("" if body == "" else OFF.replace("Box", body)) + (RAY_OFF if rays else "")
	var on := ("" if body == "" else ON.replace("Box", body)) + (RAY_ON if rays else "")
	code = code.replace("@@off@@", off.replace("\r", "")).replace("@@on@@", on.replace("\r", ""))
	return code + (MADE.replace("\r", "") if made else "")


const OFF := """
        if (world.Has<Box.Body>(node) && !world.Has<GodotStays>(node)) node.Add(Box.Off);"""

const ON := """
        if (world.Has<Box.Body>(node)) node.Remove(Box.Off);"""

const RAY_OFF := """
        if (world.Has<Godot.RayCast>(node)) node.Add(Godot.RayOff);"""

const RAY_ON := """
        if (world.Has<Godot.RayCast>(node)) node.Remove(Godot.RayOff);"""

const MADE := """

// A scene whose root is saved with a mode of its own, made by code
event(Spawned) Godot_MadeWithMode(GodotProcess process, with GodotScene)
{
    if (process.process_mode != 0) this.Send(GodotSettle { of = this });
}"""

const GLUE := """
// Nodes turned off and on by their `process_mode` (Node.ProcessMode: 0 Inherit, 1 Pausable, 2 When Paused, 3 Always, 4
// Disabled). One is off by the nearest mode that isn't Inherit, its own or one above it. A change sends GodotSettle, whose
// handler works that out for the node and all that's under it once the tick's code has run, in the order it ran
component GodotProcess { int process_mode; } // As the runner sets it on the node
[Sparse] component GodotBetween { int mode; } // That of the nearest node above it that the match has nothing of
[Sparse] component GodotUnder { Entity above; } // What it's under, where the match has no parent for it, as for a body
[Sparse] component GodotStays { } // Its body is there while it's off, as its Disable Mode says
[Sparse] component GodotDisabled { }
event GodotSettle { Entity of; }

void Godot_SetProcessMode(mut World world, Entity node, int mode)
{
    bool there = world.Exists(node);
    if (there && world.Get<GodotProcess>(node).process_mode == mode) return;
    world.Edit<GodotProcess>(Expected(node, "The node whose `process_mode` is set is null. Assign it in the Inspector, or check that it isn't null first."), its) { its.process_mode = mode; }
    if (there) node.Send(GodotSettle { of = node });
}

// A node that has been put under another
void Godot_Moved(Entity node)
{
    node.Remove(GodotBetween);
    node.Send(GodotSettle { of = node });
}

Entity Godot_Over(World world, Entity node)
{
    var parent = world.Parent(node);
    if (parent != default) return parent;
    return world.TryGet<GodotUnder>(node, out var under) ? under.above : default;
}

// (The steps are counted, as a world from bytes may hold parents that come back on themselves)
bool Godot_IsOff(World world, Entity node)
{
    mut var at = node;
    for (int steps = 0; at != default && steps < 4096; steps++)
    {
        if (world.TryGet<GodotProcess>(at, out var own) && own.process_mode != 0) return own.process_mode == 4;
        if (world.TryGet<GodotBetween>(at, out var between)) return between.mode == 4;
        at = Godot_Over(world, at);
    }
    return false;
}

void Godot_Settle(World world, Entity node)
{
    if (Godot_IsOff(world, node))
    {
        node.Add(GodotDisabled);@@off@@
    }
    else
    {
        node.Remove(GodotDisabled);@@on@@
    }
}

// `from` and every node under it by the match's own parents
void Godot_SettleAll(World world, Entity from)
{
    mut var at = from;
    for (int steps = 0; steps < 1000000; steps++)
    {
        Godot_Settle(world, at);
        mut var next = world.FirstChild(at);
        for (int up = 0; next == default && at != from && up < 4096; up++)
        {
            next = world.NextSibling(at);
            if (next == default) at = world.Parent(at);
        }
        if (next == default) return;
        at = next;
    }
}

bool Godot_IsUnder(World world, Entity node, Entity above)
{
    mut var at = Godot_Over(world, node);
    for (int steps = 0; at != default && steps < 4096; steps++)
    {
        if (at == above) return true;
        at = Godot_Over(world, at);
    }
    return false;
}

event(GodotSettle settle) Godot_Settled(World world, query (with GodotUnder) others)
{
    Godot_SettleAll(world, settle.of);
    foreach (var other in others)
        if (Godot_IsUnder(world, other.entity, settle.of)) Godot_SettleAll(world, other.entity);
}"""
