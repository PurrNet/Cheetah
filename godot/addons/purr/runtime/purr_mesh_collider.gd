@icon("res://addons/purr/icons/PurrMeshCollider.svg")
## Sets a 3D triangle mesh collider from simulated code.
##   PurrMeshCollider.set_mesh(self, mesh)
##   PurrMeshCollider.set_triangles(self, vertices, indices)
##   PurrMeshCollider.clear(self)
class_name PurrMeshCollider
extends Object

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")


static func set_mesh(_target: Node, _mesh: Geometry.MeshData) -> void:
	_Only.say("PurrMeshCollider.set_mesh")


static func set_triangles(_target: Node, _vertices: Array[Vector3], _indices: Array[int]) -> void:
	_Only.say("PurrMeshCollider.set_triangles")


static func clear(_target: Node) -> void:
	_Only.say("PurrMeshCollider.clear")
