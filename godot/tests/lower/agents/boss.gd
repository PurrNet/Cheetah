class_name Boss
extends Enemy

var rests := 0


#@on(agent.target_reached)
func _rest() -> void:
	rests += 1
	agent.target_position = Vector3.ZERO
	flee(target.position)
