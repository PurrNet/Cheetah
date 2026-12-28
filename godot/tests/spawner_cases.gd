## The addon's player spawners as the build reads them of a scene and the lowering writes them (PurrLowerSpawner): each case a
## scene made here, walked and lowered as the build does its main scene, and the lines the Purr must have, or the
## problems it must say. Run by purr_godot_lower.
extends SceneTree

const SPAWNER := "res://addons/purr/runtime/purr_player_spawner_%s.gd"
const BODY := "class_name %s\nextends %s\n\nvar steps := 0\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tsteps += 1\n"

var failed := 0
var cases := 0
var scripts := []


func _initialize() -> void:
	_scene("walker", _made("CaseWalker", "SimulatedCharacterBody3D", CharacterBody3D.new()))
	_scene("ghost", _made("CaseGhost", "SimulatedIdentity", Node3D.new()))
	_scene("bug", _made("CaseBug", "SimulatedCharacterBody2D", CharacterBody2D.new()))
	var plain := Node3D.new()
	_scene("plain", plain)

	_case("none of it in a game with no spawner", [Node3D.new()], [], [], ["GodotPlayerSpawner"])
	_case("a spawner with no points has an entity where it stands", [_spawner("3d", "walker", Vector3(1, 2, 3))],
		["Transform { localPosition = float3(1.0, 2.0, 3.0)", "GodotPlayerSpawner { scene = 0 }", "event(PlayerJoined e) Godot_SpawnPlayer(",
		"if (scene == 0) return Godot.Scenes.SpawnCaseWalker(0, position, rotation, ", "true, owner);"])

	var turned := _spawner("3d", "walker", Vector3(10, 0, 0))
	turned.rotation.y = PI / 2
	var door := Marker3D.new()
	door.position = Vector3(0, 0, -2)
	door.rotation.y = PI / 2
	turned.add_child(door)
	turned.spawn_points = [door, null] as Array[Node3D]
	turned.despawn_on_leave = false
	_case("points are from the spawner, one not set left out", [turned],
		["GodotPlayerSpawner { scene = 0, despawn = false, places = [float3(0.0, 0.0, -2.0)], turns = [quaternion(0.0, 0.70710677, 0.0, 0.70710677)] }"])

	_case("two spawners of two scenes, each its own", [_spawner("3d", "walker"), _spawner("3d", "ghost")],
		["scene = 0", "scene = 1", "if (scene == 0) return Godot.Scenes.SpawnCaseWalker(0", "if (scene == 1) return Godot.Scenes.SpawnCaseGhost(1"])
	_case("two spawners of one scene, made one way", [_spawner("3d", "walker"), _spawner("3d", "walker")],
		["if (scene == 0)"], [], ["if (scene == 1)"])

	var flat := _spawner("2d", "bug", Vector2(40, 30))
	var spot := Marker2D.new()
	spot.position = Vector2(5, 0)
	flat.add_child(spot)
	flat.spawn_points = [spot] as Array[Node2D]
	_case("a 2D one", [flat], ["places = [float3(5.0, 0.0, 0.0)]", "Godot.Scenes.SpawnCaseBug(0, flatPosition, flatRotation, "])

	_case("no Player Scene is a warning", [_spawner("3d", "")], ["GodotPlayerSpawner { scene = -1 }"], ["PGD0129 Spawner has no Player Scene"])
	_case("a scene with no simulated script on its root", [_spawner("3d", "plain")], [],
		["PGD0129 Spawner spawns res://tests/case_plain.tscn, whose root has no simulated script."])
	_case("a 2D scene in a 3D one", [_spawner("3d", "bug")], [], ["PGD0129 Spawner is a PurrPlayerSpawner3D, and res://tests/case_bug.tscn is a 2D scene.", "PGD0091 "])

	var room := Node3D.new()
	room.set_script(scripts[1].script)
	var within := _spawner("3d", "walker")
	room.add_child(within)
	within.owner = room
	_scene("room", room)
	_case("one in a scene that is made in the match", [_spawner("3d", "room")], [],
		["PGD0129 Spawner is in res://tests/case_room.tscn, which code or another spawner makes while the match runs."])

	var level := Node3D.new()
	var there := _spawner("3d", "walker")
	level.add_child(there)
	there.owner = level
	_scene("level", level)
	var door_to := _made("CaseGate", "SimulatedIdentity", Node3D.new(), "\tif steps == 5:\n\t\tget_tree().change_scene_to_file(\"res://tests/case_level.tscn\")\n")
	door_to.name = "Gate"
	_case("one in a level code changes to", [door_to], ["GodotPlayerSpawner { scene = 0 }", "if (scene == 0) return Godot.Scenes.SpawnCaseWalker(0"])
	print("%d of %d player spawner scenes as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# `node` with a simulated script of its own (`more`: the lines after its step's first), which the cases' scripts then have
func _made(cls: String, base: String, node: Node, more := "") -> Node:
	var path := "res://tests/case_%s.gd" % cls.to_lower()
	var text := BODY % [cls, base] + more
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
	var script := load(path) as Script
	node.set_script(script)
	if node is PhysicsBody3D or node is PhysicsBody2D:
		var shape: Node = CollisionShape2D.new() if node is PhysicsBody2D else CollisionShape3D.new()
		shape.set("shape", CircleShape2D.new() if node is PhysicsBody2D else SphereShape3D.new())
		node.add_child(shape)
		shape.owner = node
	scripts.append({"path": path, "text": text, "script": script})
	return node


func _scene(name: String, node: Node) -> void:
	node.name = name.to_pascal_case()
	var packed := PackedScene.new()
	packed.pack(node)
	ResourceSaver.save(packed, "res://tests/case_%s.tscn" % name)
	node.free()


func _spawner(kind: String, scene: String, at: Variant = null) -> Node:
	var node: Node = Node2D.new() if kind == "2d" else Node3D.new()
	node.name = "Spawner"
	node.set_script(load(SPAWNER % kind))
	if scene != "":
		node.set("player_scene", load("res://tests/case_%s.tscn" % scene))
	if at != null:
		node.set("position", at)
	return node


func _case(name: String, nodes: Array, want: Array, problems := [], unwanted := []) -> void:
	cases += 1
	var root: Node = Node2D.new() if nodes[0] is Node2D else Node3D.new()
	root.name = "Main"
	for n: Node in nodes:
		root.add_child(n)
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	var its := scripts.filter(func(s: Dictionary) -> bool: return ("2D" in s.text) == (root is Node2D))
	for s: Dictionary in scripts:
		simulated[s.path] = true
	if name.begins_with("a 2D scene"):
		its = scripts
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.level_reader = func(path: String) -> Variant: return build._scene_nodes(path, simulated)
	lower.lower(its, scene, {}, "Test")
	root.free()
	var said := (build.diagnostics + lower.errors + lower.warnings).map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message])
	var wrong := PackedStringArray()
	if said.size() != problems.size():
		wrong.append("wanted %d problems, and got %s" % [problems.size(), said])
	for p: String in problems:
		if not said.any(func(s: String) -> bool: return s.begins_with(p)):
			wrong.append("no problem says `%s`: %s" % [p, said])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr has no `%s`" % w)
	for w: String in unwanted:
		if w in lower.text:
			wrong.append("the Purr has `%s`" % w)
	# What purrc says of it (run.cmake)
	if problems.is_empty() and not OS.get_cmdline_user_args().is_empty():
		var out := OS.get_cmdline_user_args()[0]
		DirAccess.make_dir_recursive_absolute(out)
		FileAccess.open("%s/spawner_%02d.purr" % [out, cases], FileAccess.WRITE).store_string(lower.text)
	if wrong.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text if problems.is_empty() else ""])
