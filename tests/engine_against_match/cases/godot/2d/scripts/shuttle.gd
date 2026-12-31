class_name Shuttle
extends SimulatedIdentity2D

# Goes to and fro on what it's under, turning back once it's where it was to go, to the last digit

@export var way := Vector2(33.3, 7.7)
@export var fast := 300.0
var home := Vector2.ZERO
var goal := Vector2.ZERO
var at := Vector2.ZERO
var turns := 0
var sized := 0
var started := false


#@simulate
func _step(delta: float) -> void:
	if not started:
		started = true
		home = position
		goal = home + way
		scale = Vector2(1.1, 0.7)
	position = position.move_toward(goal, fast * delta)
	at = position
	if scale == Vector2(1.1, 0.7):
		sized += 1
	if position == goal:
		turns += 1
		goal = home + way if goal == home else home
