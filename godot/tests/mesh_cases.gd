## A level's ground in 3D as the build reads it of a scene and the lowering writes it (PurrBuild, PurrLower
## physics.md): each case a scene made here of Godot's nodes, walked and lowered as the build does its main scene, and
## the lines the Purr must have. Run by purr_godot_lower.
extends SceneTree

var failed := 0
var cases := 0


func _initialize() -> void:
	_mesh()
	_big_mesh()
	_heights()
	_polygon()
	_csg()
	_grid()
	_materials()
	print("%d of %d scenes of ground as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _lower(shape: Shape3D, bodies := 1) -> PurrLower:
	var root := _level()
	for i in bodies:
		var ground := StaticBody3D.new()
		ground.name = "Ground%d" % i
		ground.position.x = i * 100.0
		root.add_child(ground)
		var collision := CollisionShape3D.new()
		collision.shape = shape.duplicate()
		ground.add_child(collision)
	return _lowered(root)


func _level(under: Node = null) -> Node3D:
	var root := Node3D.new()
	root.name = "Level"
	if under:
		root.add_child(under)
	return root


func _lowered(root: Node3D) -> PurrLower:
	var scene := []
	PurrBuild.new()._walk(root, root, {}, scene)
	var lower := PurrLower.new()
	lower.lower([], scene, {}, "Test")
	root.free()
	return lower


func _case(name: String, lower: PurrLower, want: Array) -> void:
	cases += 1
	var wrong := PackedStringArray()
	for e in lower.errors:
		wrong.append("%s %s" % [e.code, e.message])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr has no `%s`" % w)
	if wrong.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text])


# Two triangles of a square: Godot has six points of them, two of which are at -0.0
func _mesh() -> void:
	var square := ConcavePolygonShape3D.new()
	square.set_faces(PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 0, 1),
		Vector3(1, -0.0, 0), Vector3(1, 0, 1), Vector3(-0.0, 0, 1)]))
	_case("a ConcavePolygonShape3D: a MeshCollider whose triangles share the points they have in common", _lower(square),
		["vertices = [float3(0.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float3(1.0, 0.0, 0.0), float3(1.0, 0.0, 1.0)]",
			"indices = [0, 1, 2, 2, 1, 3]"])


# An L of a CollisionPolygon3D: its convex pieces, as deep as it is; one that's disabled is not there
func _polygon() -> void:
	var wall := StaticBody3D.new()
	wall.name = "Wall"
	for off: bool in [false, true]:
		var shape := CollisionPolygon3D.new()
		shape.polygon = PackedVector2Array([Vector2(0, 0), Vector2(2, 0), Vector2(2, 1), Vector2(1, 1), Vector2(1, 2), Vector2(0, 2)])
		shape.depth = 4.0
		shape.position.y = 3.0
		shape.disabled = off
		wall.add_child(shape)
	var lower := _lowered(_level(wall))
	_case("a CollisionPolygon3D: a hull for each convex piece, both its faces", lower, ["Box3D.HullCollider { vertices = [", ", 2.0)", ", -2.0)", "offset = float3(0.0, 3.0, 0.0)"])
	_same("an L is two pieces, written for the start and for a load", lower.text.count("Box3D.HullCollider { vertices"), 4)


# A CSG shape collides as the whole of what it is made of, where it's told to; one inside another has none of its own
func _csg() -> void:
	var made := func(collides: bool) -> PurrLower:
		var whole := CSGCombiner3D.new()
		whole.name = "Room"
		whole.use_collision = collides
		whole.collision_layer = 2
		whole.position = Vector3(5, 0, 0)
		var block := CSGBox3D.new()
		block.size = Vector3(4, 1, 4)
		block.use_collision = true
		whole.add_child(block)
		return _lowered(_level(whole))
	var lower: PurrLower = made.call(true)
	_case("a CSGCombiner3D that uses collision: one static mesh, on its layer", lower,
		["type = Box3D.BodyType.Static, position = float3(5.0, 0.0, 0.0)", "Box3D.MeshCollider { vertices = [", "float3(2.0, 0.5, 2.0)", "category = 0x2"])
	_same("one body of it", lower.text.count("Box3D.MeshCollider {"), 2)
	_same("one that doesn't use collision has none", (made.call(false) as PurrLower).text.count("Box3D.Body {"), 0)


# A GridMap's cells: boxes side by side are one, another shape is each cell's own, turned as the cell is
func _grid() -> void:
	var library := MeshLibrary.new()
	var slab := BoxShape3D.new()
	slab.size = Vector3(2, 0.5, 2)
	var ball := SphereShape3D.new()
	ball.radius = 0.75
	var wedge := ConcavePolygonShape3D.new()
	wedge.set_faces(PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(-1, 1, 1)]))
	for shape: Shape3D in [slab, ball, wedge]:
		var id := library.get_last_unused_item_id()
		library.create_item(id)
		library.set_item_shapes(id, [shape, Transform3D(Basis.IDENTITY, Vector3(0, -0.75, 0)) if shape == slab else Transform3D.IDENTITY])
	var grid := GridMap.new()
	grid.name = "Floor"
	grid.mesh_library = library
	grid.cell_size = Vector3(2, 2, 2)
	grid.collision_layer = 4
	for x in 6:
		for z in 3:
			grid.set_cell_item(Vector3i(x, 0, z), 0, 0 if x < 4 else 10)   # Turned half about, a slab is as it was
	grid.set_cell_item(Vector3i(0, 1, 0), 1)
	grid.set_cell_item(Vector3i(2, 1, 0), 2, grid.get_orthogonal_index_from_basis(Basis(Vector3.UP, PI)))
	grid.set_cell_item(Vector3i(3, 1, 0), 2)
	var lower := _lowered(_level(grid))
	_case("a GridMap: its 18 slabs one box, a ball where its cell is, and its meshes one mesh, each turned as its cell is", lower,
		["Box3D.Box { size = float3(12.0, 0.5, 6.0), offset = float3(6.0, 0.25, 3.0)", "Box3D.Sphere { radius = 0.75, offset = float3(1.0, 3.0, 1.0)",
			"category = 0x4", "Box3D.MeshCollider { vertices = ["])
	_same("one box, one ball, one mesh", [lower.text.count("Box3D.Box {"), lower.text.count("Box3D.Sphere {"), lower.text.count("Box3D.MeshCollider {")], [2, 2, 2])


# What a body rubs and bounces with, on each of its shapes: Godot's Friction of 1 where it has no PhysicsMaterial, and a
# material's Rough and Absorbent, which say whose Friction holds and that the Bounce is taken away
func _materials() -> void:
	var box := BoxShape3D.new()
	_case("no PhysicsMaterial: a friction of 1, as in Godot", _lower(box), ["Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 1.0 }", "physics.frictionMix = Box3D.Mix.Minimum;", "physics.bounceMix = Box3D.Mix.Added;"])
	var sticky := PhysicsMaterial.new()
	sticky.friction = 0.5
	sticky.bounce = 0.25
	sticky.rough = true
	sticky.absorbent = true
	var slab := StaticBody3D.new()
	slab.name = "Slab"
	slab.physics_material_override = sticky
	for shape: Shape3D in [box, box, SphereShape3D.new(), HeightMapShape3D.new()]:
		var collision := CollisionShape3D.new()
		collision.shape = shape
		slab.add_child(collision)
	var lower := _lowered(_level(slab))
	const SAYS := "Box3D.Mixing { friction = Box3D.Mix.Own, bounce = Box3D.Mix.Taken }"
	_case("a Rough and Absorbent one: beside a body's shapes, a second box's on its part, and a height field's", lower,
		["}, " + SAYS + ", Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 0.5, bounce = 0.25 }, Box3D.Sphere {",
			"Spawn(Box3D.Part { of = body_0 }, Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 0.5, bounce = 0.25 }, " + SAYS + ");",
			"maximumHeight = 1.0, friction = 0.5, bounce = 0.25 }, " + SAYS + ");"])
	_same("the body's, the part's and the height field's", lower.text.count(SAYS), 3)
	var room := CSGBox3D.new()
	room.name = "Room"
	room.use_collision = true
	_case("a CSG shape without one", _lowered(_level(room)), ["friction = 1.0"])


# A big one is a file, once however many bodies have it: as Unity's export writes one
func _big_mesh() -> void:
	var faces := PackedVector3Array()
	for z in 16:
		for x in 16:
			faces.append_array([Vector3(x, 0, z), Vector3(x + 1, 0, z), Vector3(x, 0, z + 1), Vector3(x + 1, 0, z), Vector3(x + 1, 0, z + 1), Vector3(x, 0, z + 1)])
	var floor_shape := ConcavePolygonShape3D.new()
	floor_shape.set_faces(faces)
	var lower := _lower(floor_shape, 3)
	_case("three bodies of a big ConcavePolygonShape3D: one file each MeshCollider names", lower,
		["asset List<byte> GodotMesh_", "MeshCollider { baked = GodotMesh_"])
	# The level is written for the start, and again for a scene loaded in the match
	_same("three bodies have one file between them", [lower.text.count("asset List<byte> "), lower.text.count("baked = GodotMesh_"), lower.mesh_files.size()], [1, 6, 1])
	if lower.mesh_files.size() != 1:
		return
	var name: String = lower.mesh_files.keys()[0]
	var bytes: PackedByteArray = lower.mesh_files[name]
	_same("its head, and nothing after its corners", [bytes.slice(0, 8).get_string_from_ascii(), bytes.slice(8, 24).to_int32_array(), bytes.size()],
		["PURRMESH", PackedInt32Array([1, 17 * 17, 16 * 16 * 6, 0]), 24 + 17 * 17 * 12 + 16 * 16 * 6 * 4])
	var points := bytes.slice(24, 24 + 17 * 17 * 12).to_float32_array()
	var corners := bytes.slice(24 + 17 * 17 * 12).to_int32_array()
	var wrong := 0
	for t in range(0, faces.size(), 3):
		for c: Array in [[t, t], [t + 1, t + 2], [t + 2, t + 1]]:   # Turned over
			var i := corners[c[0]] * 3
			wrong += int(Vector3(points[i], points[i + 1], points[i + 2]) != faces[c[1]])
	_same("its triangles are Godot's, turned over", wrong, 0)
	# In the build's folder: written, left alone while it's the same, mended when cut short, gone with the mesh
	var folder := "user://mesh_cases"
	var path := folder.path_join("meshes/" + name)
	_same("its file is written", [PurrBuild.write_meshes(lower.mesh_files, folder), FileAccess.get_file_as_bytes(path) == bytes], ["", true])
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(bytes.slice(0, 100))
	f.close()
	_same("one cut short is written again", [PurrBuild.write_meshes(lower.mesh_files, folder), FileAccess.get_file_as_bytes(path) == bytes], ["", true])
	_same("one no mesh has is removed", [PurrBuild.write_meshes({}, folder), FileAccess.file_exists(path)], ["", false])
	# The next build has one that's the same from the last build, and what isn't there any more is kept by neither
	var again := _lower(floor_shape, 3)
	_same("the next build has the same text and file", [again.text == lower.text, again.mesh_files == lower.mesh_files], [true, true])
	PurrLower.last_mesh_fields.values()[0][0] = "baked = AsTheLastBuildHadIt"
	_same("...from the last one, not worked out again", _lower(floor_shape).text.count("baked = AsTheLastBuildHadIt"), 2)
	faces[0].y = 1.0
	floor_shape.set_faces(faces)
	var changed := _lower(floor_shape)
	_same("one that changed is worked out, and what it was isn't kept", [changed.mesh_files.size(), changed.mesh_files.has(name), PurrLower.last_mesh_fields.size()], [1, false, 1])


func _same(name: String, is_now: Variant, want: Variant) -> void:
	cases += 1
	if is_now == want:
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s: %s, not %s" % [name, is_now, want])


# A height map is a file however small, as Unity's export writes a terrain but for the way its squares are cut
func _heights() -> void:
	var hills := HeightMapShape3D.new()
	hills.map_width = 3
	hills.map_depth = 2
	hills.map_data = PackedFloat32Array([0, 1, 2, 0.5, 0, -1])
	var lower := _lower(hills, 2)
	_case("a HeightMapShape3D: a HeightFieldCollider from the grid's corner", lower,
		["position = float3(-1.0, 0.0, -0.5)", "asset List<byte> GodotTerrain_", "HeightFieldCollider { baked = GodotTerrain_", "minimumHeight = -1.0, maximumHeight = 2.0"])
	_terrain("two bodies have one file between them, of its heights", lower, 0, [0, 1, 2, 0.5, 0, -1], [])
	# Godot's holes are heights that aren't numbers: the squares around each
	hills.map_width = 4
	hills.map_depth = 3
	hills.map_data = PackedFloat32Array([NAN, 1, 2, 3, 1, 1, 1, 1, 1, 1, 1, 5])
	_terrain("a height that isn't a number is a hole", _lower(hills), 6, [1, 1, 2, 3, 1, 1, 1, 1, 1, 1, 1, 5], [1, 0, 0, 0, 0, 0])


func _terrain(name: String, lower: PurrLower, holes: int, heights: Array, cut: Array) -> void:
	var bytes: PackedByteArray = lower.mesh_files.values()[0]
	var rows := 2 if heights.size() == 6 else 3
	_same(name, [lower.mesh_files.size(), bytes.slice(0, 8).get_string_from_ascii(), bytes.slice(8, 24).to_int32_array(), bytes.slice(24, 36).to_float32_array(),
			bytes.slice(36, 36 + 4 * heights.size()).to_float32_array(), bytes.slice(36 + 4 * heights.size())],
		[1, "PURRTERR", PackedInt32Array([2, heights.size() / rows, rows, holes]), PackedFloat32Array([1, 1, 1]), PackedFloat32Array(heights), PackedByteArray(cut)])
