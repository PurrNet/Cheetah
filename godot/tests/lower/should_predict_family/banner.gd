class_name Banner
extends Seen

var team := 0


func _is_theirs(_player: int) -> bool:
	return team == 1


#@simulate
func _wave(_delta: float) -> void:
	for one: Seen in Simulated.find_all(Seen):
		if one.close(target):
			team += 1
