## The addon's PurrPlayerSpawner3D and PurrPlayerSpawner2D, which give each player who joins a scene of their own, for a
## GDScript game (PurrLower) and a C# game (PurrBuildCSharp). No script of the game's is on one: the build reads it as it
## reads a body, and the match has a GodotPlayerSpawner on its entity and the two handlers below.
@tool
class_name PurrLowerSpawner
extends RefCounted

const SCRIPTS := ["res://addons/purr/runtime/purr_player_spawner_3d.gd", "res://addons/purr/runtime/purr_player_spawner_2d.gd"]
const CODE := "PGD0129"

## A spawn point's place is from the spawner, by its axes and its scale, so they go where it goes. 2D is in the plane of the
## Transform, as a 2D node's is
const TEXT := """// Spawns a scene for each player who joins (PurrPlayerSpawner3D, PurrPlayerSpawner2D)
component GodotPlayerSpawner
{
    int scene = -1;
    bool despawn = true;
    int next;
    List<float3> places = [];
    List<quaternion> turns = [];
}
component GodotSpawnedPlayer { Entity by; PlayerID player; } // Which spawner made a node, and for whom

[Each]
event(PlayerJoined e) Godot_SpawnPlayer(mut GodotPlayerSpawner spawner, World world, query (GodotSpawnedPlayer made) bodies)
{
    if (spawner.scene < 0) return;
    foreach (var body in bodies)
    {
        if (body.made.by != this || body.made.player != e.player) continue;
        if (e.rejoined) return; // They still have theirs
        // It was somebody else's, who had their number before them
        if (spawner.despawn) body.entity.Destroy();
        else
        {
            body.entity.Remove(Owner);
            body.entity.Remove(GodotSpawnedPlayer);
        }
    }
    var at = world.LocalToWorld(this);
    mut var position = at.c3.xyz;
    mut var rotation = Godot.TurnOf(at);
    if (spawner.places.count > 0)
    {
        var point = spawner.next % spawner.places.count;
        var place = spawner.places[point];
        position = at.c3.xyz + at.c0.xyz * place.x + at.c1.xyz * place.y + at.c2.xyz * place.z;
        rotation = Math.Mul(rotation, spawner.turns[point]);
        spawner.next = point + 1;
    }
    var made = Godot_PlayerScene(spawner.scene, position, rotation, e.player);
    made.Add(GodotSpawnedPlayer { by = this, player = e.player });
}

[Each]
event(PlayerLeft e) Godot_DespawnPlayer(GodotPlayerSpawner spawner, query (GodotSpawnedPlayer made) bodies)
{
    if (!spawner.despawn) return; // It is theirs still, should they come back
    foreach (var body in bodies)
    {
        if (body.made.by == this && body.made.player == e.player) body.entity.Destroy();
    }
}

Entity Godot_PlayerScene(int scene, float3 position, quaternion rotation, PlayerID owner)
{
    // @scenes
    return default;
}"""


## Whether a node is a spawner: of the addon's script, or of one that extends it
static func is_spawner(node: Node) -> bool:
	var script := node.get_script() as Script
	while script != null:
		if script.resource_path in SCRIPTS:
			return true
		script = script.get_base_script()
	return false


## What the match has of a spawner at `at` in its scene: {path (its Player Scene's, "" for none), despawn, places, turns};
## `world_of` gives a node's Transform3D or Transform2D there
static func describe(node: Node, at: Variant, world_of: Callable) -> Dictionary:
	var scene := node.get("player_scene") as PackedScene
	var out := {"path": scene.resource_path if scene != null else "", "despawn": node.get("despawn_on_leave") == true, "places": [], "turns": []}
	for point: Variant in node.get("spawn_points"):
		if not is_instance_valid(point):
			continue
		var from: Variant = at.affine_inverse() * world_of.call(point)
		if from is Transform2D:
			out.places.append(Vector3(from.origin.x, from.origin.y, 0.0))
			out.turns.append(Quaternion(Vector3.BACK, from.get_rotation()))
		else:
			out.places.append(from.origin)
			out.turns.append(from.basis.get_rotation_quaternion())
	return out


## The component on a spawner's entity, its Player Scene the match's scene number `scene`
static func component(lower: RefCounted, spawner: Dictionary) -> String:
	var parts := PackedStringArray(["scene = %d" % spawner.get("scene", -1)])
	if not spawner.despawn:
		parts.append("despawn = false")
	if not spawner.places.is_empty():
		parts.append("places = [%s]" % ", ".join(spawner.places.map(func(p: Vector3) -> String: return lower._float3(p))))
		parts.append("turns = [%s]" % ", ".join(spawner.turns.map(func(t: Quaternion) -> String: return lower._quat(t))))
	return "GodotPlayerSpawner { %s }" % ", ".join(parts)


## The match's code, `made` the scenes spawners make: {number, spawn (the text that spawns it at `position` and `rotation` and
## gives it to `owner`), flat}
static func text(made: Array) -> String:
	var cases := ""
	for scene: Dictionary in made:
		var spawn: String = scene.spawn
		if scene.flat:
			spawn = "{\n        var flatPosition = position.xy;\n        var flatRotation = 2.0 * Math.Atan2(rotation.value.z, rotation.value.w);\n        %s\n    }" % spawn
		cases += "    if (scene == %d) %s\n" % [scene.number, spawn]
	return TEXT.replace("\r", "").replace("    // @scenes\n", cases)


## What's wrong with a spawner's scene, "" for nothing: `cls` its root's simulated class, `flat` whether that is a 2D one
static func problem(n: Dictionary, cls: String, flat: bool) -> String:
	if cls == "":
		return "%s spawns %s, whose root has no simulated script. Attach one to its root, like a script that extends %s." % [
			n.path, n.spawner.path, "SimulatedCharacterBody2D" if n.get("flat", false) else "SimulatedCharacterBody3D"]
	if flat != n.get("flat", false):
		return "%s is a PurrPlayerSpawner%s, and %s is a %s scene. Use a PurrPlayerSpawner%s." % [
			n.path, "3D" if flat else "2D", n.spawner.path, "2D" if flat else "3D", "2D" if flat else "3D"]
	return ""


## ...said once in a build of one with no Player Scene
static func empty(n: Dictionary) -> String:
	return "%s has no Player Scene, so no player gets a node. Drag the player's .tscn into it in the Inspector." % n.path


## One in a scene code makes, `scene`: the players who joined before it was made would have nothing
static func misplaced(n: Dictionary, scene: String) -> String:
	return "%s is in %s, which code or another spawner makes while the match runs. Put the player spawner in the main scene or in a level, so that it hears every player join." % [n.path, scene]
