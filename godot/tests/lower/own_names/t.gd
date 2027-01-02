class_name T
extends SimulatedArea3D

var hits := 0


#@on(body_entered)
func _hit(t: Node) -> void:
	hits += 1
	var body := t as E
	if body != null:
		body.hits += hits
		body.linear_velocity = Vector3.UP
