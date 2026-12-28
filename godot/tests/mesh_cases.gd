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
	print("%d of %d scenes of ground as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _lower(shape: Shape3D, bodies := 1) -> PurrLower:
	var root := Node3D.new()
	root.name = "Level"
	for i in bodies:
		var ground := StaticBody3D.new()
		ground.name = "Ground%d" % i
		ground.position.x = i * 100.0
		root.add_child(ground)
		var collision := CollisionShape3D.new()
		collision.shape = shape.duplicate()
		ground.add_child(collision)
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
