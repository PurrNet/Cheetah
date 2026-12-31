## How rig.tscn, crew.tscn and span.tscn were made: ground baked round walls, a pool of mud, a ledge no one can get to, who walks it, and a
## raft whose ground code makes, with a rider in the scene and one that code makes. And who meets whom off the ground, and what's
## in the way of others: a door, a crate, a gate, a post and a truck. And gaps that links lead over, those of a scene that code makes too. Run again in a project with the addon and this folder at res://tests/agents, and commit what it writes:
##   godot --headless --path <project> --script res://tests/agents/make_rig.gd
## (without the unique_id that a newer Godot gives each node)
extends SceneTree

const HERE := "res://tests/agents/"

var _root: Node3D


func _initialize() -> void:
	_crew()
	_span()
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
	# One with nobody about, and one with obstacles on nodes under its own, for others to go around
	for name: String in ["Bare", "Carries"]:
		_passer(name, Vector3(800 if name == "Bare" else 900, 0, 0), Vector3(12, 0, 0), {"avoidance_enabled": true, "time_horizon_obstacles": 1.0})
	var carries := _root.get_node("Carries")
	_obstacle(carries, "Obstacle", {"radius": 1.0})
	var arm := _add(Node3D.new(), "Arm", carries) as Node3D
	arm.position = Vector3(1, 0, 0)
	_obstacle(arm, "Obstacle", {"radius": 0.5, "vertices": _square(0.5, 0.5)})
	var stroller := _add(CharacterBody3D.new(), "Stroller", _root) as CharacterBody3D
	stroller.set_script(load(HERE + "stroller.gd"))
	stroller.position = Vector3(700, 0, 0)
	_add(CollisionShape3D.new(), "Shape", stroller).set("shape", CapsuleShape3D.new())
	_agent(stroller, {"avoidance_enabled": true})
	_halls()
	_posts()
	_gaps()
	var watch := Node.new()
	watch.name = "Watch"
	_root.add_child(watch)
	watch.owner = _root
	watch.set_script(load(HERE + "watch.gd"))
	watch.walker = _root.get_node("Fine")
	watch.meets = _root.get_node("Meets0")
	watch.crosser = _root.get_node("Crosser")
	watch.turner = _root.get_node("Turner")
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "rig.tscn")
	_root.free()
	quit()


# A hall that a wall parts, with a door in it, the long way round at the wall's end, and a crate on the other side. And one whose
# halves only a gate joins, which is a region of its own
func _halls() -> void:
	var hall := NavigationMeshSourceGeometryData3D.new()
	_box(hall, Vector3(0, -0.5, 0), Vector3(24, 1, 12))
	_box(hall, Vector3(0, 1, -3.5), Vector3(1, 3, 5))
	_box(hall, Vector3(0, 1, 2.5), Vector3(1, 3, 3))
	_region("Hall", _baked(hall, AABB(Vector3(-12, -1, -6), Vector3(24, 8, 12)))).position = Vector3(1000, 0, 0)
	var door := _add(Node3D.new(), "Door", _root) as Node3D
	door.set_script(load(HERE + "door.gd"))
	door.position = Vector3(1000, 0, 0)
	_obstacle(door, "Block", {"vertices": _square(0.5, 1.0)})
	var crate := _add(Node3D.new(), "Crate", _root) as Node3D
	crate.position = Vector3(1005, 0, 0)
	_obstacle(crate, "Obstacle", {"vertices": _square(1.0, 1.0), "affect_navigation_mesh": true})
	var there := Vector3(1008, 0, 0)
	var home := Vector3(992, 0, 0)
	_walker("Caller", home, [there, home, there, home], {"path_desired_distance": 0.1})   # (it cuts corners by that much)

	var floor_ := NavigationMeshSourceGeometryData3D.new()
	_box(floor_, Vector3(0, -0.5, 0), Vector3(24, 1, 6))
	_region("West", _baked(floor_, AABB(Vector3(-12, -1, -3), Vector3(10, 8, 6)))).position = Vector3(1000, 0, 40)
	_region("East", _baked(floor_, AABB(Vector3(2, -1, -3), Vector3(10, 8, 6)))).position = Vector3(1000, 0, 40)
	var gate := _region("Gate", _baked(floor_, AABB(Vector3(-2, -1, -3), Vector3(4, 8, 6))))
	gate.position = Vector3(1000, 0, 40)
	gate.enabled = false
	var visitor := _add(Node3D.new(), "Visitor", _root) as Node3D
	visitor.set_script(load(HERE + "visitor.gd"))
	visitor.position = Vector3(992, 0, 40)
	visitor.gate = gate
	visitor.to = Vector3(1008, 0, 40)
	_agent(visitor, {})


# What's gone around off the ground: a square, a round one, and one that drives across
func _posts() -> void:
	var minds := {"avoidance_enabled": true, "time_horizon_obstacles": 1.0}
	for name: String in ["Square", "Round", "Truck"]:
		var at := Vector3(1100 + 100 * ["Square", "Round", "Truck"].find(name), 0, 0)
		var post := _add(Node3D.new(), name, _root) as Node3D
		post.position = at + Vector3(0, 0, -4.5 if name == "Truck" else -0.1)
		if name == "Truck":
			post.set_script(load(HERE + "truck.gd"))
			post.speed = Vector3(0, 0, 2)
		_obstacle(post, "KeepOut", {"vertices": _square(1.0, 1.0)} if name == "Square" else {"radius": 1.0})
		_passer("By" + name, at, Vector3(12, 0, 0), minds)


# Two floors each with 5 m between where they can be walked, and a link over that: up a step, for one who just goes on along it;
# for one who leaps; one that's shut as somebody is on their way to it, beside a longer way that code makes; and those of a scene
# that code makes
func _gaps() -> void:
	for name: String in ["Step", "Pit", "Bridge", "Span"]:
		var at := Vector3(1500 + 100 * ["Step", "Pit", "Bridge", "Span"].find(name), 0, 0)
		var wide := 24 if name in ["Bridge", "Span"] else 8
		var up := Vector3(0, 2, 0) if name == "Step" else Vector3.ZERO
		for side: int in [-1, 1]:
			var floor_ := NavigationMeshSourceGeometryData3D.new()
			_box(floor_, Vector3(0, -0.5, 0), Vector3(8, 1, wide))
			var middle := at + Vector3(6 * side, 0, 0) + (up if side == 1 else Vector3.ZERO)
			_region(name + ("Near" if side == -1 else "Far"), _baked(floor_, AABB(Vector3(-4, -1, -wide / 2.0), Vector3(8, 8, wide)))).position = middle - Vector3(0, 0.5, 0)   # (a bake lies that much above its floor)
			if name == "Pit":
				var body := _add(StaticBody3D.new(), "Pit%d" % maxi(side, 0), _root) as StaticBody3D
				body.position = middle - Vector3(0, 0.5, 0)
				_shape(body, Vector3(8, 1, wide))
		if name == "Span":
			var walker := _walker("Strider", at + Vector3(-8, 0, 0), [at + Vector3(8, 0, 0), at + Vector3(-8, 0, 0), at + Vector3(8, 0, 0), at + Vector3(-8, 0, 0)],
				{"path_desired_distance": 0.1, "target_desired_distance": 0.5})
			var maker := _add(Node3D.new(), "Maker", _root) as Node3D
			maker.set_script(load(HERE + "maker.gd"))
			maker.position = at
			maker.rotation.y = PI / 2
			maker.span = load(HERE + "span.tscn")
			maker.walker = walker
			continue
		var from := at + Vector3(-2.5, 0, 0)
		if name == "Bridge":
			var bridge := _add(Node3D.new(), name, _root) as Node3D
			bridge.set_script(load(HERE + "bridge.gd"))
			bridge.position = from
			bridge.detour = Vector3(0, 0, 10)
			_link(bridge, "Way", Vector3(0, 0, -4), Vector3(5, 0, -4))
		else:
			_link(_root, name, Vector3.ZERO, Vector3(5, 0, 0) + up).position = from
		var home := at + Vector3(-8, 0, -4 if name == "Bridge" else 0)
		var there := at + Vector3(8, 0, -4 if name == "Bridge" else 0) + up
		if name != "Pit":
			_walker("Crosser" if name == "Step" else "Turner", home, [there, home], {})
			continue
		var leaper := _add(CharacterBody3D.new(), "Leaper", _root) as CharacterBody3D
		leaper.set_script(load(HERE + "leaper.gd"))
		leaper.position = home
		leaper.goals = PackedVector3Array([there, home])
		var capsule := _add(CollisionShape3D.new(), "Shape", leaper) as CollisionShape3D
		capsule.shape = CapsuleShape3D.new()
		capsule.position.y = 1
		_agent(leaper, {})


# Corners that keep out: the other way round they keep in
func _square(x: float, z: float) -> PackedVector3Array:
	return PackedVector3Array([Vector3(-x, 0, -z), Vector3(x, 0, -z), Vector3(x, 0, z), Vector3(-x, 0, z)])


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


# Three ways of 5 m over a gap, and what's in the way behind it, in a scene whose root has a scale: 5 m along z are 4 of its own
func _span() -> void:
	_root = Node3D.new()
	_root.name = "Span"
	_root.scale = Vector3(2, 1, 1.25)
	_link(_root, "Way", Vector3(0, 0, -2), Vector3(0, 0, 2)).position = Vector3(2, 0, 0)
	var arm := _add(Node3D.new(), "Arm", _root) as Node3D
	arm.position = Vector3(-2, 0, 0)
	arm.rotation.y = -PI / 2
	var over := _link(arm, "Over", Vector3(-2.5, 0, 0), Vector3(1.5, 0, 0))
	over.position = Vector3(0.5, 0, 0)
	_obstacle(arm, "Block", {"position": Vector3(4.4, 0, -2.4), "vertices": _square(0.6, 0.7), "affect_navigation_mesh": true})
	var ferry := _add(AnimatableBody3D.new(), "Ferry", _root) as AnimatableBody3D
	ferry.set_script(load(HERE + "ferry.gd"))
	ferry.sync_to_physics = false
	_shape(ferry, Vector3(1, 0.5, 1))
	var plank := _link(ferry, "Plank", Vector3(0, 0, -2), Vector3(0, 0, 2))
	for link: NavigationLink3D in [over, plank]:
		link.enabled = false
	_root.set_script(load(HERE + "span.gd"))
	_root.plank = plank
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "span.tscn")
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


func _obstacle(under: Node, name: String, settings: Dictionary) -> void:
	var obstacle := _add(NavigationObstacle3D.new(), name, under)
	for setting: String in settings:
		obstacle.set(setting, settings[setting])


func _link(under: Node, name: String, start: Vector3, end: Vector3) -> NavigationLink3D:
	var link := _add(NavigationLink3D.new(), name, under) as NavigationLink3D
	link.start_position = start
	link.end_position = end
	return link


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
