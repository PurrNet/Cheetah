class_name Shuttle
extends SimulatedIdentity

# Goes to and fro on what it's under, turning back once it's where it was to go, to the last digit

@export var way := Vector3(0.33, 0.77, 0.11)
@export var fast := 3.0
var home := Vector3.ZERO
var goal := Vector3.ZERO
var at := Vector3.ZERO
var turns := 0
var sized := 0
var started := false


#@simulate
func _step(delta: float) -> void:
	if not started:
		started = true
		home = position
		goal = home + way
		scale = Vector3(1.1, 0.7, 1.3)
	position = position.move_toward(goal, fast * delta)
	at = position
	if scale == Vector3(1.1, 0.7, 1.3):
		sized += 1
	if position == goal:
		turns += 1
		goal = home + way if goal == home else home
