## How rig.tscn and island.tscn were made: regions baked over a level of walls, mud, a ramp and a deck, and the places the asker
## walks between. Run again in a project with the addon and this folder at res://tests/navigation, and commit what it writes:
##   godot --headless --path <project> --script res://tests/navigation/make_rig.gd
## (without the unique_id that a newer Godot gives each node)
extends SceneTree

const HERE := "res://tests/navigation/"
const WALKS := 100

var _root: Node3D


func _initialize() -> void:
	_island()
	await _rig()
	quit()


func _box(into: NavigationMeshSourceGeometryData3D, at: Vector3, size: Vector3, turned := Basis.IDENTITY) -> void:
	var box := BoxMesh.new()
	box.size = size
	into.add_mesh_array(box.get_mesh_arrays(), Transform3D(turned, at))


func _add(node: Node3D, name: String, under: Node) -> Node3D:
	node.name = name
	under.add_child(node)
	node.owner = _root
	return node


func _region(under: Node, name: String, mesh: NavigationMesh) -> NavigationRegion3D:
	var region := _add(NavigationRegion3D.new(), name, under) as NavigationRegion3D
	region.navigation_mesh = mesh
	return region


# Baked as the editor's button does, over `within` alone where it has a size: its edges are then where the next region's are
func _baked(from: NavigationMeshSourceGeometryData3D, within := AABB()) -> NavigationMesh:
	var mesh := NavigationMesh.new()
	mesh.agent_height = 1.5
	if within.has_volume():
		mesh.border_size = 1.0
		mesh.filter_baking_aabb = within.grow(1.0)
	NavigationServer3D.bake_from_source_geometry_data(mesh, from)
	assert(mesh.get_polygon_count() > 0)
	return mesh


# Drawn by hand: flat ground at `from`'s height
func _flat(from: Vector3, to: Vector3) -> NavigationMesh:
	var mesh := NavigationMesh.new()
	mesh.vertices = PackedVector3Array([from, Vector3(to.x, from.y, from.z), Vector3(to.x, from.y, to.z), Vector3(from.x, from.y, to.z)])
	mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
	return mesh


func _save(file: String) -> void:
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + file)
	_root.free()


func _island() -> void:
	_root = Node3D.new()
	_root.name = "Island"
	_root.set_script(load(HERE + "island.gd"))
	var ground := NavigationMeshSourceGeometryData3D.new()
	_box(ground, Vector3(0, -0.5, 0), Vector3(10, 1, 10))
	_box(ground, Vector3(0, 0.5, 0), Vector3(1, 3, 4))
	_region(_root, "Ground", _baked(ground))
	_save("island.tscn")


func _rig() -> void:
	_root = Node3D.new()
	_root.name = "Rig"
	# The level, neither at the origin nor square to it. Nine regions side by side, the middle one of mud
	var level := _add(Node3D.new(), "Level", _root)
	level.transform = Transform3D(Basis(Vector3.UP, deg_to_rad(25)), Vector3(6, 1, -4))
	var ground := NavigationMeshSourceGeometryData3D.new()
	_box(ground, Vector3(0, -0.5, 0), Vector3(40, 1, 40))
	_box(ground, Vector3(9, 1, -8), Vector3(4, 0.3, 9), Basis(Vector3.RIGHT, deg_to_rad(-15)))
	_box(ground, Vector3(9, 2.1, -0.7), Vector3(7, 0.3, 6))
	var random := RandomNumberGenerator.new()
	random.seed = 7
	for i in 40:
		_box(ground, Vector3(random.randf_range(-18, 18), 1, random.randf_range(-18, 18)), Vector3(random.randf_range(2, 6), 3, 0.6),
			Basis(Vector3.UP, random.randf_range(0, PI)))
	var across := [-20.0, -12.0, 0.0, 20.0]
	var down := [-20.0, -0.5, 8.5, 20.0]
	for x in 3:
		for z in 3:
			var region := _region(level, "Ground%d%d" % [x, z], _baked(ground,
				AABB(Vector3(across[x], -1, down[z]), Vector3(across[x + 1] - across[x], 8, down[z + 1] - down[z]))))
			if x == 1 and z == 1:
				region.name = "Mud"
				region.navigation_layers = 1 << 3
				region.travel_cost = 5
	# A little apart from the level's ground: one that connects, under a simulated node nothing moves, and one that doesn't
	var harbor := _add(Node3D.new(), "Harbor", level)
	harbor.set_script(load(HERE + "island.gd"))
	harbor.position = Vector3(19.65, 0, 0)
	_region(harbor, "Dock", _flat(Vector3(0, 0.5, -19), Vector3(6, 0, 19)))
	_region(level, "Shut", _flat(Vector3(-26, 0.5, -19), Vector3(-19.65, 0, 19))).use_edge_connections = false
	# A straight way whose middle costs 20 to go into, and one round it 8 m longer
	var toll := _add(Node3D.new(), "Toll", _root)
	toll.position = Vector3(-60, 0, 0)
	var way := {"Near": [0, 0, 2, 2], "Gate": [2, 0, 4, 2], "Far": [4, 0, 6, 2], "Left": [0, 2, 2, 6], "Round": [2, 4, 4, 6], "Right": [4, 2, 6, 6]}
	for name: String in way:
		var at: Array = way[name]
		_region(toll, name, _flat(Vector3(at[0], 0, at[1]), Vector3(at[2], 0, at[3]))).enter_cost = 20 if name == "Gate" else 0
	# ...and a shorter one past it, under a simulated node that the asker frees
	var pier := _add(Node3D.new(), "Pier", toll)
	pier.set_script(load(HERE + "island.gd"))
	pier.position = Vector3(0, 0, -2)
	_region(pier, "Planks", _flat(Vector3(0, 0, 0), Vector3(6, 0, 2)))
	# Ground on a body that moves, off its middle and turned
	var ferry := _add(AnimatableBody3D.new(), "Ferry", _root) as AnimatableBody3D
	ferry.set_script(load(HERE + "ferry.gd"))
	ferry.position = Vector3(0, 0, 100)
	ferry.sync_to_physics = false
	var shape := _add(CollisionShape3D.new(), "Shape", ferry) as CollisionShape3D
	shape.shape = BoxShape3D.new()
	var deck := _region(ferry, "Deck", _flat(Vector3(-4, 0, -2), Vector3(4, 0, 2)))
	deck.position = Vector3(0, 1, 5)
	deck.rotation.y = PI / 2

	var asker := _add(Node3D.new(), "Asker", _root)
	asker.set_script(load(HERE + "asker.gd"))
	asker.ferry = ferry
	asker.island = load(HERE + "island.tscn")
	asker.door = _add(Node3D.new(), "Door", _root)
	asker.pier = pier
	# Places on the ground, by Godot's own server
	var map := NavigationServer3D.map_create()
	NavigationServer3D.map_set_active(map, true)
	var walked: Array[RID] = [map]
	for region: NavigationRegion3D in level.find_children("Ground*", "NavigationRegion3D", true, false) + [level.get_node("Mud")]:
		var made := NavigationServer3D.region_create()
		NavigationServer3D.region_set_map(made, map)
		NavigationServer3D.region_set_transform(made, level.transform)
		NavigationServer3D.region_set_navigation_mesh(made, region.navigation_mesh)
		walked.append(made)
	await create_timer(1).timeout
	random.seed = 3
	var place := func() -> Vector3:
		return NavigationServer3D.map_get_closest_point(map, level.transform * Vector3(random.randf_range(-19, 19), random.randf_range(0, 2.5), random.randf_range(-19, 19)))
	var from := PackedVector3Array()
	var to := PackedVector3Array()
	for i in WALKS:
		from.append(place.call())
		to.append(place.call())
	for i in 10:   # onto the dock, and onto what's shut
		from.append(place.call())
		to.append(level.transform * Vector3(22, 0.5, i * 3 - 15))
		from.append(place.call())
		to.append(level.transform * Vector3(-23, 0.5, i * 3 - 15))
	for made in walked:
		NavigationServer3D.free_rid(made)
	asker.from = from
	asker.to = to
	_save("rig.tscn")
