class_name Fighter
extends SimulatedRigidBody3D

@onready var anim: PurrAnimator = $PurrAnimator

var punch := false
var velocity := 0.0
var attacking := false


func _ready() -> void:
	Simulated.on(tick, _land).after(Stages.PHYSICS)
	Simulated.on(tick, _clamp).after(Stages.TICK)
	Simulated.on(tick, _drive)
	Simulated.on(tick, _watch)
	Simulated.on(tick, _lean).after(_drive)        # sets it, ordered after a setter: still before the step
	Simulated.on(tick, _glance).before(_watch)     # reads it, ordered before a reader: still after the step
	Simulated.on(tick, _late).after(_watch)        # sets it after a reader, which is after the step: left there
	Simulated.on(tick, _peek).before(_drive)       # reads it before a setter, which is before the step: left there
	Simulated.on(tick, _settle).after(Stages.ANIMATION)    # says its side of the step by its name
	Simulated.on(tick, _prepare).before(Stages.ANIMATION)
	Simulated.on(tick, _finish).after(Stages.TICK)  # sets it after every tick: before the step, after all but those after it


func _settle(_delta: float) -> void:
	attacking = false


func _prepare(_delta: float) -> void:
	punch = true


func _drive(_delta: float) -> void:
	if punch:
		anim.set_trigger("Punch")
		punch = false
	anim.set_float("Speed", velocity)
	anim.set_bool("Blocking", false)
	anim.set_integer("Combo", 2)


func _watch(_delta: float) -> void:
	var s := anim.get_current_state_info(0)
	attacking = s.is_name("Jab") and s.normalized_time > 0.3
	if anim.is_in_transition(0):
		var tr := anim.get_transition_info(0)
		if tr.is_user_name("Dodge") or tr.duration > 0.5:
			attacking = false


func _lean(_delta: float) -> void:
	set_speed()


func set_speed() -> void:
	anim.set_float("Speed", velocity * 0.5)


func _glance(_delta: float) -> void:
	read_transition()


func read_transition() -> void:
	attacking = anim.is_in_transition(0)


func _late(_delta: float) -> void:
	anim.set_bool("Blocking", attacking)


func _peek(_delta: float) -> void:
	velocity = anim.get_float("Speed")


func _finish(_delta: float) -> void:
	anim.set_bool("Blocking", velocity > 1.0)


func _land(_delta: float) -> void:
	punch = false


func _clamp(_delta: float) -> void:
	velocity = maxf(velocity, 0.0)
