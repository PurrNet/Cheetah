class_name Barrel
extends SimulatedComponent

# A component's `owner` is the node it's part of where that is the root of a scene, or that node's


#@simulate
func _shoot(_delta: float) -> void:
	var one := Turret.FLARE.instantiate() as Turret
	owner.add_child(one)
