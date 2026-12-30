class_name Crate
extends SimulatedRigidBody3D

@export var wide := 1.0


#@on(spawned)
func _stand() -> void:
	Navigation.set_obstacle(self, outline(wide))


static func outline(size: float) -> Navigation.Obstacle:
	var shape := Navigation.Obstacle.new()
	shape.vertices = [Vector3(-size, 0, -size), Vector3(size, 0, -size), Vector3(size, 0, size), Vector3(-size, 0, size)]
	shape.avoidance_layers = 1 << 2
	shape.affect_navigation_mesh = true
	return shape


#@on(body_entered)
func _broken(_other: Node3D) -> void:
	Navigation.remove_obstacle(self)
