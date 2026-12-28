class_name ScaledClock
extends SimulatedRigidBody3D

var step := 0.0
var fixed_step := 0.0
var now := 0.0
var fixed_now := 0.0
var unscaled_step := 0.0
var unscaled_now := 0.0
var scale := 1.0
var raw_dt := 0.0
var raw_t := 0.0
var ticks := 0
var bump_step := 0.0
var bump_now := 0.0
var paced := 0.0
var bump_paced := 0.0
var blinks := 0


#@command @sender
func slow(_sender: int, value: float) -> void:
	Match.time_scale = value


#@command @sender
func halve(_sender: int) -> void:
	Match.time_scale *= 0.5


#@simulate
func _sample(_delta: float) -> void:
	step = Match.delta_time
	fixed_step = Match.fixed_delta_time
	now = Match.time
	fixed_now = Match.fixed_time
	unscaled_step = Match.unscaled_delta_time
	unscaled_now = Match.unscaled_time
	scale = Match.time_scale
	raw_dt = Match.dt
	raw_t = Match.t
	ticks = Match.tick
	paced += pace(2.0)
	if Match.tick == 1:
		blink()


# Called every tick and by a touch: each has its own delta
func pace(speed: float) -> float:
	return speed * Match.delta_time


# Waits of the match's own time, one of none, which is a tick, one that goes on through a pause, and the physics step's
func blink() -> void:
	while true:
		await get_tree().create_timer(0.5).timeout
		blinks += 1
		await get_tree().create_timer(0.0).timeout
		blinks += 1
		await get_tree().create_timer(0.5, true, false, true).timeout
		blinks += 1
		await get_tree().physics_frame
		blinks += 1


#@on(body_entered)
func _bumped(_other: Node3D) -> void:
	bump_step = Match.delta_time
	bump_now = Match.time
	bump_paced += pace(2.0)
