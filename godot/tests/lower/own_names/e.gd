# An event's own name is `e` in the match, as this class's fields are
class_name E
extends SimulatedRigidBody3D

var hits := 0


#@on(body_entered)
func _hit(body: Node) -> void:
	hits += 1
	linear_velocity = Vector3.UP
	var e := body as E
	if e != null:
		e.hits += hits


#@on(Simulated.player_joined)
func _joined(sender: int) -> void:
	if sender != owner_id:
		hits += 1
