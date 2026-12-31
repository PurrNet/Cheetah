class_name Ogre
extends SimulatedIdentity

@export var burning: Burning
@export var blaze: Blaze
var health := 100
var lit := 0


#@simulate
func _look(_delta: float) -> void:
	if burning != null:
		lit = burning.ticks
	if burning and burning.get_parent() == self:
		lit += 1
	if is_instance_valid(burning) and health < 50:
		burning.queue_free()
	if blaze == null:
		return
	blaze.queue_free()
