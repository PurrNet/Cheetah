class_name Burning
extends SimulatedComponent

# A SimulatedComponent is a node of its own, as in Godot: its parent is the node it's on, and freeing it takes it off
# that one, with what its class extends and what extends it.

var ticks := 0
var high := false


#@simulate
func _burn(_delta: float) -> void:
	ticks += 1
	var ogre := get_parent() as Ogre
	if ogre:
		ogre.health -= 1
	high = get_parent().get_parent() != null
	if ticks == 10:
		queue_free()
	if ticks == 20:
		get_parent().queue_free()


#@command @sender
func spread(_sender: int) -> void:
	for one: Burning in Simulated.find_all(Burning):
		if one != self and one.get_parent() != get_parent():
			one.queue_free()
