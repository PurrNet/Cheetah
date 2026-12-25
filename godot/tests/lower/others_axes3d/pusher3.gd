class_name Pusher3
extends SimulatedIdentity

# The same in 3D, and one axis of the node's own place in the world (Transform.position, worked out from its parents)

var o3: Walker3
var b3: Ball3


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var c := o3.scale
	o3.scale.z = 2.0
	o3.scale = Vector3.ONE
	o3.scale += Vector3.ONE * delta
	b3.velocity.y += 1.0
	b3.velocity = Vector3.ZERO
	global_position.z -= 1.0
	global_position.x = 2.0
	position.y += 1.0
	position += c + b3.velocity
