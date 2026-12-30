## How rig.tscn and crew.tscn were made: ground baked round walls, a pool of mud, a ledge no one can get to, who walks it, and a
## raft whose ground code makes, with a rider in the scene and one that code makes. And who meets whom off the ground. Run again in a project with the addon and this folder at res://tests/agents, and commit what it writes:
##   godot --headless --path <project> --script res://tests/agents/make_rig.gd
## (without the unique_id that a newer Godot gives each node)
extends SceneTree

const HERE := "res://tests/agents/"

var _root: Node3D


func _initialize() -> void:
	_crew()
	_root = Node3D.new()
	_root.name = "Rig"
	var ground := NavigationMeshSourceGeometryData3D.new()
	_box(ground, Vector3(0, -0.5, 0), Vector3(40, 1, 40))
	_box(ground, Vector3(-4, 1, -6), Vector3(1, 3, 26))
	_box(ground, Vector3(6, 1, 6), Vector3(1, 3, 26))
	_box(ground, Vector3(12, 1, -2), Vector3(11, 3, 1))
	_box(ground, Vector3(-12, 1, 6), Vector3(12, 3, 1))
	_box(ground, Vector3(14, 3, 14), Vector3(6, 0.5, 6))
	# (the mud is a region of its own, across the way between the walls)
	_region("Ground", _baked(ground, AABB(Vector3(-20, -1, -20), Vector3(40, 8, 18))))
	_region("Yard", _baked(ground, AABB(Vector3(-20, -1, 4), Vector3(40, 8, 16))))
	var mud := _region("Mud", _baked(ground, AABB(Vector3(-20, -1, -2), Vector3(40, 8, 6))))
	mud.navigation_layers = 1 << 3
	mud.travel_cost = 3
	var floor_ := _add(StaticBody3D.new(), "Floor", _root) as StaticBody3D
	floor_.position = Vector3(0, -0.5, 0)
	_shape(floor_, Vector3(40, 1, 40))

	var there := [Vector3(-15, 0, -15), Vector3(1, 0, 15), Vector3(15, 0, -15), Vector3(-15, 0, 12), Vector3(1, 0, -17)]
	_walker("Plain", Vector3(-8, 0, 1), there, {"navigation_layers": 9})
	_walker("Fine", Vector3(-8, 0.4, 1), there, {"navigation_layers": 9, "path_desired_distance": 0.3, "target_desired_distance": 0.5, "path_height_offset": -0.4})
	_walker("Ledge", Vector3(0, 0, -10), [Vector3(14, 3.3, 14), Vector3(1, 0, -17), Vector3(60, 0, 0), Vector3(1, 0, 0)], {"navigation_layers": 0xffffffff})
	_walker("Stray", Vector3(-15, 0, -17), [Vector3(-6, 0, -17), Vector3(1, 0, -17), Vector3(1, 0, -5)], {"path_max_distance": 2.0}).strays = 60
	_walker("Dry", Vector3(1, 0, -17), [Vector3(1, 0, 15)], {"navigation_layers": 9}).narrows = 90
	var guard := _add(CharacterBody3D.new(), "Guard", _root) as CharacterBody3D
	guard.set_script(load(HERE + "guard.gd"))
	guard.position = Vector3(-15, 1, -15)
	guard.goal = Vector3(1, 1, -15)
	var capsule := _add(CollisionShape3D.new(), "Shape", guard) as CollisionShape3D
	capsule.shape = CapsuleShape3D.new()
	_agent(guard, {"path_height_offset": -1.0})

	var raft := _add(AnimatableBody3D.new(), "Raft", _root) as AnimatableBody3D
	raft.set_script(load(HERE + "raft.gd"))
	raft.position = Vector3(100, 5, 40)
	raft.rotation.y = PI / 2
	raft.sync_to_physics = false
	raft.crew = load(HERE + "crew.tscn")
	_shape(raft, Vector3(8, 1, 8))
	var rider := _add(Node3D.new(), "Rider", _root)
	rider.set_script(load(HERE + "rider.gd"))
	rider.position = Vector3(98, 5.5, 38)
	rider.raft = raft
	_agent(rider, {"target_desired_distance": 0.2, "path_desired_distance": 0.2})
	# Two of each at each other, where only they are near enough to see each other
	for i in 2:
		var way := Vector3(12 - 24 * i, 0, 0)
		var aside := Vector3(0, 0, 0.1 * i)
		var wide := {"avoidance_enabled": true, "radius": 0.75, "neighbor_distance": 10.0, "max_neighbors": 3, "time_horizon_agents": 2.0}
		_passer("Meets%d" % i, Vector3(200, 0, 0) + aside, way, wide)
		_passer("Through%d" % i, Vector3(300, 0, 0), way, {})
		_passer("Yields" if i else "Keeps", Vector3(400, 0, 0) + aside, way, {"avoidance_enabled": true, "avoidance_priority": 1.0 - 0.5 * i})
		_passer("Unseen%d" % i, Vector3(500, 0, 0), way, {"avoidance_enabled": true, "avoidance_layers": 2, "avoidance_mask": 4})
		var flyer := _add(Node3D.new(), "Flyer%d" % i, _root) as Node3D
		flyer.set_script(load(HERE + "flyer.gd"))
		flyer.position = Vector3(600, 10 + 0.1 * i, 0) - way / 2
		flyer.to = Vector3(600, 10, 0) + way / 2
		_agent(flyer, {"avoidance_enabled": true, "use_3d_avoidance": true, "keep_y_velocity": false})
	var stroller := _add(CharacterBody3D.new(), "Stroller", _root) as CharacterBody3D
	stroller.set_script(load(HERE + "stroller.gd"))
	stroller.position = Vector3(700, 0, 0)
	_add(CollisionShape3D.new(), "Shape", stroller).set("shape", CapsuleShape3D.new())
	_agent(stroller, {"avoidance_enabled": true})
	var watch := Node.new()
	watch.name = "Watch"
	_root.add_child(watch)
	watch.owner = _root
	watch.set_script(load(HERE + "watch.gd"))
	watch.walker = _root.get_node("Fine")
	watch.meets = _root.get_node("Meets0")
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "rig.tscn")
	_root.free()
	quit()


# One more rider, which code makes: its agent is its root's
func _crew() -> void:
	_root = Node3D.new()
	_root.name = "Crew"
	_root.set_script(load(HERE + "rider.gd"))
	_agent(_root, {"target_desired_distance": 0.2, "path_desired_distance": 0.2, "navigation_layers": 0xffffffff})
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "crew.tscn")
	_root.free()


func _add(node: Node, name: String, under: Node) -> Node:
	node.name = name
	under.add_child(node)
	node.owner = _root
	return node


func _shape(body: Node, size: Vector3) -> void:
	var shape := _add(CollisionShape3D.new(), "Shape", body) as CollisionShape3D
	shape.shape = BoxShape3D.new()
	shape.shape.size = size


func _agent(under: Node, settings: Dictionary) -> void:
	var agent := _add(PurrNavigationAgent3D.new(), "PurrNavigationAgent3D", under)
	for setting: String in settings:
		agent.set(setting, settings[setting])


func _walker(name: String, at: Vector3, goals: Array, settings: Dictionary) -> Node3D:
	var walker := _add(Node3D.new(), name, _root) as Node3D
	walker.set_script(load(HERE + "walker.gd"))
	walker.position = at
	walker.goals = PackedVector3Array(goals)
	_agent(walker, settings)
	return walker


func _passer(name: String, about: Vector3, way: Vector3, settings: Dictionary) -> void:
	var passer := _add(Node3D.new(), name, _root) as Node3D
	passer.set_script(load(HERE + "passer.gd"))
	passer.position = about - way / 2
	passer.to = about + way / 2
	_agent(passer, settings)


func _box(into: NavigationMeshSourceGeometryData3D, at: Vector3, size: Vector3) -> void:
	var box := BoxMesh.new()
	box.size = size
	into.add_mesh_array(box.get_mesh_arrays(), Transform3D(Basis.IDENTITY, at))


func _region(name: String, mesh: NavigationMesh) -> NavigationRegion3D:
	var region := _add(NavigationRegion3D.new(), name, _root) as NavigationRegion3D
	region.navigation_mesh = mesh
	return region


# Baked as the editor's button does, over `within` alone: its edges are then where the next region's are
func _baked(from: NavigationMeshSourceGeometryData3D, within: AABB) -> NavigationMesh:
	var mesh := NavigationMesh.new()
	mesh.agent_height = 1.5
	mesh.border_size = 1.0
	mesh.filter_baking_aabb = within.grow(1.0)
	NavigationServer3D.bake_from_source_geometry_data(mesh, from)
	assert(mesh.get_polygon_count() > 0)
	return mesh
