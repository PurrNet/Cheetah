class_name Seeker
extends SimulatedIdentity

# Another node's place, read: a typed field's, a find_all row's, its local place and its rotation

var target: Seeker
var gap := 0.0
#@rotation
var facing := Quaternion.IDENTITY
#@position
var nearest := Vector3.ZERO
#@rotation
static var heading := 0.0


#@simulate
func _step(_delta: float) -> void:
	if target != null:
		gap = global_position.distance_to(target.global_position)
		facing = target.quaternion
	for s: Seeker in Simulated.find_all(Seeker):
		nearest = s.position
