## Meshes built in simulated code.
##   var mesh := Geometry.MeshData.new()
##   mesh.add_box(Vector3.ZERO, Vector3(2, 1, 2))
##   mesh.weld(0.001)
##   mesh.recalculate_normals()
##   var bounds := mesh.get_bounds()
class_name Geometry
extends Object

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")


## The smallest box around a mesh, with sides along the axes.
const Bounds = _Bounds
# (the class itself is _Bounds: Godot refuses an inner class named like a game's own class_name)
class _Bounds:
	extends RefCounted
	## Its lowest corner.
	var min: Vector3 = Vector3.ZERO
	## Its highest corner.
	var max: Vector3 = Vector3.ZERO
	## Whether there was nothing to put a box around.
	var empty: bool = true

	## The middle of the box, or zero if it's empty.
	func center() -> Vector3:
		return Vector3.ZERO if empty else (min + max) * 0.5

	## Half of the box's size, or zero if it's empty.
	func extents() -> Vector3:
		return Vector3.ZERO if empty else (max - min) * 0.5


## A mesh made in code: add shapes to it, then give it to a [PurrMeshCollider], or to [method
## Navigation.NavMesh.from_mesh] for AI to walk on.
const MeshData = _MeshData
# (the class itself is _MeshData: Godot refuses an inner class named like a game's own class_name)
class _MeshData:
	extends RefCounted
	## The points of the mesh.
	var vertices: Array[Vector3] = []
	## The way each vertex faces: one for each vertex, or empty.
	var normals: Array[Vector3] = []
	## What a normal map needs at each vertex: one for each vertex, or empty. [method recalculate_tangents] fills it.
	var tangents: Array[Vector4] = []
	## Where each vertex is in the texture: one for each vertex, or empty.
	var uvs: Array[Vector2] = []
	## The triangles, as three indices into [member vertices] each.
	var indices: Array[int] = []

	## Removes everything from the mesh.
	func clear() -> void:
		vertices.clear()
		normals.clear()
		tangents.clear()
		uvs.clear()
		indices.clear()

	## Adds a box around a point, with hard edges.
	func add_box(_center: Vector3, _size: Vector3) -> void:
		_Only.say("Geometry.MeshData.add_box")

	## Adds flat ground around a point, in squares. [param heights] has one height for each corner: row by row along x,
	## then the next z.
	func add_grid(_center: Vector3, _size: Vector2, _cells: Vector2i, _heights: Array[float] = []) -> void:
		_Only.say("Geometry.MeshData.add_grid")

	## Adds a sphere, with [param segments] around it (3 or more) and [param rings] from top to bottom (2 or more).
	func add_sphere(_center: Vector3, _radius: float, _segments: int, _rings: int) -> void:
		_Only.say("Geometry.MeshData.add_sphere")

	## Adds an upright cylinder with both ends closed, with [param segments] around it (3 or more).
	func add_cylinder(_center: Vector3, _radius: float, _height: float, _segments: int) -> void:
		_Only.say("Geometry.MeshData.add_cylinder")

	## Adds another mesh's vertices and triangles to this one.
	func append(_other: _MeshData) -> void:
		_Only.say("Geometry.MeshData.append")

	## Makes vertices that are closer than [param tolerance] into one, if their normals and UVs are the same too.
	func weld(_tolerance: float = 0.0) -> void:
		_Only.say("Geometry.MeshData.weld")

	## Works out each vertex's normal from its triangles. Vertices that weren't welded keep a hard edge.
	func recalculate_normals() -> void:
		_Only.say("Geometry.MeshData.recalculate_normals")

	## Works out each vertex's tangent from its UV and normal.
	func recalculate_tangents() -> void:
		_Only.say("Geometry.MeshData.recalculate_tangents")

	## Scales every vertex, then turns it, then moves it.
	func transform(_offset: Vector3, _rotation: Quaternion, _scale: Vector3) -> void:
		_Only.say("Geometry.MeshData.transform")

	## Turns every triangle and normal over, so the front becomes the back.
	func flip_winding() -> void:
		_Only.say("Geometry.MeshData.flip_winding")

	## How many triangles the mesh has.
	func triangle_count() -> int:
		return indices.size() / 3

	## The smallest box around every vertex.
	func get_bounds() -> _Bounds:
		_Only.say("Geometry.MeshData.get_bounds")
		return _Bounds.new()

	## Whether the mesh is whole: every index is a vertex's, every point is a real number, and each list has one value
	## for each vertex or is empty.
	func valid() -> bool:
		_Only.say("Geometry.MeshData.valid")
		return false
