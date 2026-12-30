class_name Ogre
extends SimulatedIdentity

@export var burning: Burning
var under := 0


#@simulate
func _look(_delta: float) -> void:
	under = burning.get_child_count()
	burning.reparent(self)
