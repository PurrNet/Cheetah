class_name Terrain
extends SimulatedIdentity

var triangles: int = 0
var center: Vector3 = Vector3.ZERO


func _ready() -> void:
	Simulated.on(early_spawned, _build)


func _build() -> void:
	var mesh := Geometry.MeshData.new()
	mesh.add_box(Vector3.ZERO, Vector3(4.0, 1.0, 4.0))
	mesh.weld(0.001)
	mesh.recalculate_normals()
	triangles = mesh.triangle_count()
	var b: Geometry.Bounds = mesh.get_bounds()
	center = b.center()
	PurrMeshCollider.set_mesh(self, mesh)
