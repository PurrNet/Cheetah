class_name Fighter
extends SimulatedRigidBody3D

@onready var anim: PurrAnimator = $PurrAnimator

var punch := false
var velocity := 0.0
var attacking := false


#@simulate @after(Stages.ANIMATION)    # says its side of the step by its name
func _settle(_delta: float) -> void:
	attacking = false


#@simulate @before(Stages.ANIMATION) @after(_peek)
func _prepare(_delta: float) -> void:
	punch = true


#@simulate
func _drive(_delta: float) -> void:
	if punch:
		anim.set_trigger("Punch")
		punch = false
	anim.set_float("Speed", velocity)
	anim.set_bool("Blocking", false)
	anim.set_integer("Combo", 2)


#@simulate
func _watch(_delta: float) -> void:
	var s := anim.get_current_state_info(0)
	attacking = s.is_name("Jab") and s.normalized_time > 0.3
	if anim.is_in_transition(0):
		var tr := anim.get_transition_info(0)
		if tr.is_user_name("Dodge") or tr.duration > 0.5:
			attacking = false


#@simulate @after(_drive)        # sets it, ordered after a setter: still before the step
func _lean(_delta: float) -> void:
	set_speed()


func set_speed() -> void:
	anim.set_float("Speed", velocity * 0.5)


#@simulate @before(_watch)     # reads it, ordered before a reader: still after the step
func _glance(_delta: float) -> void:
	read_transition()


func read_transition() -> void:
	attacking = anim.is_in_transition(0)


#@simulate @after(_watch)        # sets it after a reader, which is after the step: left there
func _late(_delta: float) -> void:
	anim.set_bool("Blocking", attacking)


#@simulate @before(_drive)       # reads it before a setter, which is before the step: left there
func _peek(_delta: float) -> void:
	velocity = anim.get_float("Speed")


#@simulate @after(Stages.TICK) @after(_clamp)  # sets it after every tick: before the step, after all but those after it
func _finish(_delta: float) -> void:
	anim.set_bool("Blocking", velocity > 1.0)


#@simulate @after(Stages.PHYSICS)
func _land(_delta: float) -> void:
	punch = false


#@simulate @after(Stages.TICK)
func _clamp(_delta: float) -> void:
	velocity = maxf(velocity, 0.0)


# What a call is handed is worked out once, in lines of its own too
class Move:
	var hits: Array[int] = [1, 2]


var moves: Array[Move] = [Move.new()]


static func drawn(from: Array[int]) -> int:
	return from.pop_back()


#@simulate @before(Stages.ANIMATION)
func _tire(_delta: float) -> void:
	anim.set_integer("Combo", drawn(moves[0].hits))
