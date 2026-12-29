class_name RigRaft
extends SimulatedAnimatableBody3D

# Test-only: a deck with no NavigationRegion3D, whose ground code makes, and which moves as it's walked

@export var made := 8.0
@export var crew: PackedScene

var ticks := 0


#@on(spawned)
func _start() -> void:
	var deck := Geometry.MeshData.new()
	deck.add_grid(Vector3(0, 0.5, 0), Vector2(made, made), Vector2i(2, 2), [])
	Navigation.set_ground(self, Navigation.NavMesh.from_mesh(deck))


#@simulate
func _drift(delta: float) -> void:
	ticks += 1
	if ticks == 20:
		var one := crew.instantiate() as RigRider
		one.position = position + Vector3(1, 0.5, -2)
		one.raft = self
		get_parent().add_child(one)
	if ticks > 60 and ticks <= 120:
		position.x += 2.0 * delta
