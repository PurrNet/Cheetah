class_name Seeker
extends SimulatedIdentity

# Another node's place, read: a typed field's, a find_all row's, its local place and its rotation

var target: Seeker
var gap := 0.0
var facing := Quaternion.IDENTITY
var nearest := Vector3.ZERO
static var heading := 0.0


func _ready() -> void:
	Simulated.rotation(facing)
	Simulated.position(nearest)
	Simulated.rotation(heading)
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if target != null:
		gap = global_position.distance_to(target.global_position)
		facing = target.quaternion
	for s: Seeker in Simulated.find_all(Seeker):
		nearest = s.position
