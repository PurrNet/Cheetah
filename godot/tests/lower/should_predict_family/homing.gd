class_name Homing
extends Rocket

var lost := false


#@should_predict
func _is_theirs(player: int) -> bool:
	return super(player) or not lost


#@should_predict
func close(player: int) -> bool:
	return not lost and super.close(player)
