class_name Stick
extends SimulatedIdentity

# Input.get_vector as Godot's: the actions' raw strengths with one round deadzone, the four actions' average or the
# one given

var move := Vector2.ZERO
var careful := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	move = Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	careful = Input.get_vector("move_left", "move_right", "move_forward", "move_back", 0.35)
