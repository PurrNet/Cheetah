## What the functions that only simulated code has do when this machine's own code calls one: each says where to call it
## instead, once a call, as C#'s and TypeScript's do. What a mesh or its bounds holds is answered anywhere.
##   godot --headless --path <project> --script res://tests/plain_calls.gd
extends SceneTree


class Heard extends Logger:
	var errors: Array[String] = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		errors.append(code + rationale)


var heard := Heard.new()
var failed := false


func check(good: bool, what: String) -> void:
	if not good:
		printerr("FAIL: " + what)
		failed = true


func says(what: String, line: Callable) -> void:
	heard.errors.clear()
	line.call()
	check(heard.errors.size() == 1 and heard.errors[0].begins_with("Purr: %s only works in simulated code" % what)
		and heard.errors[0].contains("Simulated.on"), "%s said %s" % [what, heard.errors])


func _initialize() -> void:
	OS.add_logger(heard)
	var mesh := Geometry.MeshData.new()
	var of := "Geometry.MeshData."
	says(of + "add_box", func(): mesh.add_box(Vector3.ZERO, Vector3.ONE))
	says(of + "add_grid", func(): mesh.add_grid(Vector3.ZERO, Vector2.ONE, Vector2i.ONE))
	says(of + "add_sphere", func(): mesh.add_sphere(Vector3.ZERO, 1.0, 8, 4))
	says(of + "add_cylinder", func(): mesh.add_cylinder(Vector3.ZERO, 1.0, 2.0, 8))
	says(of + "append", func(): mesh.append(Geometry.MeshData.new()))
	says(of + "weld", func(): mesh.weld(0.01))
	says(of + "recalculate_normals", func(): mesh.recalculate_normals())
	says(of + "recalculate_tangents", func(): mesh.recalculate_tangents())
	says(of + "transform", func(): mesh.transform(Vector3.ONE, Quaternion.IDENTITY, Vector3.ONE))
	says(of + "flip_winding", func(): mesh.flip_winding())
	says(of + "get_bounds", func(): mesh.get_bounds())
	says(of + "valid", func(): mesh.valid())
	var nav := Navigation.NavMesh.new()
	of = "Navigation.NavMesh."
	says(of + "from_mesh", func(): Navigation.NavMesh.from_mesh(mesh))
	says(of + "build", func(): nav.build())
	says(of + "nearest", func(): nav.nearest(Vector3.ZERO))
	says(of + "find_path", func(): nav.find_path(Vector3.ZERO, Vector3.ONE, [] as Array[Vector3]))
	says(of + "raycast", func(): nav.raycast(Vector3.ZERO, Vector3.ONE))
	says("BehaviorTree.run", func(): BehaviorTree.new().run(null))
	says("BehaviorTree.reset", func(): BehaviorTree.new().reset(null))
	says("StateMachine.run", func(): StateMachine.new().run(null))
	says("StateMachine.restart", func(): StateMachine.new().restart(null))
	says("StateMachine.ticks_in", func(): StateMachine.new().ticks_in(null))
	var node := Node.new()
	says("Chunks.set_viewer", func(): Chunks.set_viewer(node, 1))
	says("Chunks.remove_viewer", func(): Chunks.remove_viewer(node))
	says("Chunks.attach", func(): Chunks.attach(node, Chunks.Chunk.new()))
	says("PurrMeshCollider.set_mesh", func(): PurrMeshCollider.set_mesh(node, mesh))
	says("PurrMeshCollider.set_triangles", func(): PurrMeshCollider.set_triangles(node, [] as Array[Vector3], [] as Array[int]))
	says("PurrMeshCollider.clear", func(): PurrMeshCollider.clear(node))
	says("Audience.only", func(): Audience.only(1))
	says("Audience.from", func(): Audience.from([1, 2] as Array[int]))
	says("Audience.add", func(): Audience.all.add(1))
	says("Audience.remove", func(): Audience.all.remove(1))
	says("Audience.contains", func(): Audience.all.contains(1))
	says("Visibility.create_group", func(): Visibility.create_group(Audience.none))
	says("Visibility.update_group", func(): Visibility.update_group(VisibilityGroup.new(), Audience.all))
	says("Visibility.destroy_group", func(): Visibility.destroy_group(VisibilityGroup.new()))
	says("Visibility.set_group", func(): Visibility.set_group(node, VisibilityGroup.new()))
	says("Visibility.set_component", func(): Visibility.set_component(node, null, Audience.none))
	says("Visibility.reset_component", func(): Visibility.reset_component(node, null))
	says("Simulated.snap", func(): Simulated.snap(node))
	says("Simulated.view", func(): Simulated.view(func(): pass))
	says("Simulated.view_verified", func(): Simulated.view_verified(func(): pass))
	says("Simulated.rewind_3d", func(): Simulated.rewind_3d())
	says("Simulated.rewind_2d", func(): Simulated.rewind_2d())
	node.free()
	# A simulated node's owner is the match's to change: every base says so
	for base: String in ["identity", "identity_2d", "animatable_body_2d", "animatable_body_3d", "area_2d", "area_3d",
		"character_body_2d", "character_body_3d", "rigid_body_2d", "rigid_body_3d", "vehicle_body_3d"]:
		var body: Node = load("res://addons/purr/runtime/simulated_%s.gd" % base).new()
		says("give_ownership", func(): body.give_ownership(1))
		says("remove_ownership", func(): body.remove_ownership())
		body.free()

	# What they hold is there to read
	heard.errors.clear()
	mesh.vertices = [Vector3.ZERO, Vector3.RIGHT, Vector3.BACK] as Array[Vector3]
	mesh.indices = [0, 1, 2, 2, 1, 0] as Array[int]
	nav.indices = [0, 1, 2] as Array[int]
	var bounds := Geometry.Bounds.new()
	bounds.min = Vector3(1, 1, 1)
	bounds.max = Vector3(3, 5, 7)
	bounds.empty = false
	check(mesh.triangle_count() == 2 and nav.triangle_count() == 1, "triangles are counted")
	check(bounds.center() == Vector3(2, 3, 4) and bounds.extents() == Vector3(1, 2, 3), "bounds have a center and extents")
	mesh.clear()
	check(mesh.triangle_count() == 0 and mesh.vertices.is_empty(), "a mesh is cleared")
	check(heard.errors.is_empty(), "nothing is said of what they hold: %s" % [heard.errors])
	print("FAILED" if failed else "passed: the packages outside simulated code")
	quit(1 if failed else 0)
