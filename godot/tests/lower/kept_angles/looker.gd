class_name Looker
extends SimulatedIdentity

# A first person camera: how it's turned says the same as its angles, so nothing is kept

const MOST := 1.5
var head: Head
var speed := 0.0


#@simulate
func _look(delta: float) -> void:
	rotation.y -= speed * delta
	head.rotation.x = clampf(head.rotation.x - speed * delta, -MOST, MOST)
	position += Vector3.FORWARD.rotated(Vector3.UP, rotation.y) * delta


#@on(spawned)
func _begin() -> void:
	for one: Head in Simulated.find_all(Head):
		head = one
