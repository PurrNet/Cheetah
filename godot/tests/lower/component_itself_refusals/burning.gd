class_name Burning
extends SimulatedComponent

var under := 0


#@simulate
func _burn(_delta: float) -> void:
	under = get_child_count()
	under += get_parent().get_child_count()
	if get_child(0) != null:
		under += 1
	reparent(get_parent().get_parent())
